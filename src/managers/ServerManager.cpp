#include "managers/ServerManager.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/FirmwareUpdateManager.h"
#include "managers/PeripheryManager.h"
#include "managers/SettingsManager.h"
#include "platform/EmbeddedFiles.h"
#include "platform/System.h"
#include "platform/Wifi.h"
#include "utilities/Crc32.h"
#include "utilities/Text.h"

#ifdef DEBUG
#include "utilities/LogBuffer.h"
#endif

// The getter for the instantiated singleton instance
ServerManager_& ServerManager_::getInstance() {
    static ServerManager_ instance;
    return instance;
}

// Initialize the global shared instance
ServerManager_& ServerManager = ServerManager.getInstance();

namespace {
// Web authentication constants, cookie set for 10 minutes
constexpr uint32_t WEB_AUTH_TOKEN_TTL_MS = 10 * 60 * 1000;
constexpr int WEB_AUTH_COOKIE_MAX_AGE_SEC = 10 * 60;
const char* WEB_AUTH_COOKIE_NAME = "auth_token";

// Scan results older than this are discarded instead of being returned to the page
constexpr uint32_t WIFI_SCAN_RESULTS_TTL_MS = 30 * 1000;
// How long a question about the time waits for a clock that does not know it yet.
constexpr uint32_t TIME_WAIT_MS = 5000;

const char* JSON = "application/json";
const char* STATUS_OK = "{\"status\": \"ok\"}";
const char* JSON_PARSING_ERROR = "{\"status\": \"json parsing error\"}";

std::string getCookieValue(const std::string& cookieHeader, const std::string& name) {
    size_t pos = 0;
    while (pos < cookieHeader.length()) {
        const size_t end = std::min(cookieHeader.find(';', pos), cookieHeader.length());
        const std::string pair = Text::trim(cookieHeader.substr(pos, end - pos));
        const size_t eq = pair.find('=');
        if (eq != std::string::npos && eq > 0 && Text::trim(pair.substr(0, eq)) == name) {
            return pair.substr(eq + 1);
        }
        pos = end + 1;
    }
    return "";
}

std::string buildAuthCookie(const std::string& token, int maxAgeSeconds) {
    return std::string(WEB_AUTH_COOKIE_NAME) + "=" + token +
           "; Max-Age=" + std::to_string(maxAgeSeconds) + "; Path=/; SameSite=Strict; HttpOnly";
}

void sendWithCookie(WebRequest& request, const std::string& cookie) {
    WebResponse response;
    response.contentType = JSON;
    response.body = STATUS_OK;
    response.addHeader("Set-Cookie", cookie);
    request.send(std::move(response));
}

const char* boolText(bool value) { return value ? "true" : "false"; }
}  // namespace

std::string ServerManager_::getHostname() {
    if (SettingsManager.settings.hostname != "") {
        return SettingsManager.settings.hostname;
    }

    std::string hostname = HOSTNAME_PREFIX;

    if (SettingsManager.settings.custom_hostname_enable) {
        hostname = SettingsManager.settings.custom_hostname;
    }

    SettingsManager.settings.hostname = hostname;

    DEBUG_PRINTF("Hostname: %s\n", hostname.c_str());

    return hostname;
}

bool ServerManager_::isAuthorized(const WebRequest& request) const {
    return !isWebAuthEnabled() || isRequestAuthenticated(request);
}

bool ServerManager_::isWebAuthEnabled() const {
    return SettingsManager.settings.web_auth_enable &&
           SettingsManager.settings.web_auth_password.length() > 0;
}

bool ServerManager_::isRequestAuthenticated(const WebRequest& request) const {
    if (!isWebAuthEnabled() || webAuthToken.empty() ||
        System::millis() - webAuthTokenIssuedMs > WEB_AUTH_TOKEN_TTL_MS) {
        return false;
    }
    return getCookieValue(request.header("Cookie"), WEB_AUTH_COOKIE_NAME) == webAuthToken;
}

std::string ServerManager_::generateAuthToken() {
    uint8_t random[16];
    System::fillRandom(random, sizeof(random));
    return Text::toHex(random, sizeof(random));
}

bool ServerManager_::enforceAuthentication(WebRequest& request) {
    if (isAuthorized(request)) {
        return true;
    }
    request.send(401, JSON, "{\"status\": \"unauthorized\"}");
    return false;
}

std::string ServerManager_::setAPmode(const std::string& ssid, const std::string& psk) {
    Wifi::startSetupNetwork(ssid, psk, AP_IP, AP_NETMASK);
    return AP_IP;
}

static bool tryConnectToWiFi(
    const std::string& wifi_type, const std::string& ssid, const std::string& username,
    const std::string& password) {
    if (ssid == "") {
        DEBUG_PRINTLN("SSID is empty, cannot connect to WiFi");
        return false;
    }

    Wifi::startStation();

    // Apply a custom MAC address if one is configured (stored like any other setting).
    const std::string& customMac = SettingsManager.settings.custom_mac;
    uint8_t mac[6];
    if (customMac.length() > 0 && SettingsManager.parseCustomMac(customMac, mac)) {
        if (Wifi::setMacAddress(mac)) {
            DEBUG_PRINTF("Successfully spoofed MAC: %s\n", customMac.c_str());
        } else {
            DEBUG_PRINTLN("Failed to set MAC");
        }
    }

    DEBUG_PRINTF("Connecting to %s (%s)\n", ssid.c_str(), wifi_type.c_str());

    if (wifi_type == "wpa_eap") {
        Wifi::joinEnterprise(ssid, username, password);
    } else {
        Wifi::join(ssid, password);
    }

    const uint32_t startTime = System::millis();
    while (!Wifi::isConnected()) {
        System::delay(300);
        // If no connection after a while go in Access Point mode
        if (System::millis() - startTime > WIFI_CONNECT_TIMEOUT) {
            return Wifi::isConnected();
        }
    }
    return true;
}

std::string ServerManager_::startWifi(bool allowAPMode) {
    this->isInAPMode = false;

    const auto& settings = SettingsManager.settings;
    bool connected = tryConnectToWiFi("wpa_psk", settings.ssid, "", settings.wifi_password);
    if (!connected && settings.additional_wifi_enable) {
        connected = tryConnectToWiFi(
            settings.additional_wifi_type, settings.additional_wifi_ssid,
            settings.additional_wifi_username, settings.additional_wifi_password);
    }

    if (connected) {
        Wifi::keepConnected();
        DEBUG_PRINTLN("Connected");
        failedAttempts = 0;  // Reset failed API call attempts counter
        return Wifi::localAddress();
    }

    if (!allowAPMode) {
        // The clock was connected before: stay a station and keep retrying instead of opening the
        // setup access point, which would stay up after the network comes back.
        DEBUG_PRINTLN("Failed to reconnect to WiFi, will keep retrying");
        Wifi::joinLast();
        return myIP;
    }

    DEBUG_PRINTLN("Failed to connect to WiFi, starting AP mode");

    const std::string address = setAPmode(getHostname(), AP_MODE_PASSWORD);
    this->isInAPMode = true;
    Wifi::joinLast();
    return address;
}

// When we cannot get BG for some time, we want to reconnect to wifi. This only runs once the clock has
// connected since start-up, so it never falls back to the setup access point.
void ServerManager_::reconnectWifi() {
    DEBUG_PRINTLN("Reconnecting to WiFi...");
    Wifi::disconnect();
    System::delay(1000);
    myIP = startWifi(false);
    failedAttempts = 0;
}

void ServerManager_::handleFacesGet(WebRequest& request) {
    if (!enforceAuthentication(request)) {
        return;
    }

    JsonDocument doc;
    JsonArray faces = doc.to<JsonArray>();
    const std::vector<RegisteredClockFace>& allFaces = bgDisplayManager.getFaces();
    for (size_t index = 0; index < allFaces.size(); index++) {
        JsonObject item = faces.add<JsonObject>();
        item["id"] = allFaces[index].id;
        item["name"] = allFaces[index].name;
        item["active"] = bgDisplayManager.isFaceActive(static_cast<int>(index));
    }
    std::string body;
    serializeJson(doc, body);
    request.send(200, JSON, body);
}

bool ServerManager_::mayControlDisplay(WebRequest& request) {
    if (!enforceAuthentication(request)) {
        return false;
    }
    if (isInAPMode) {
        request.send(
            503, JSON, "{\"status\": \"error\", \"error\": \"display control unavailable in AP mode\"}");
        return false;
    }
    return true;
}

void ServerManager_::handleFacePost(WebRequest& request, JsonVariant json) {
    if (!mayControlDisplay(request)) {
        return;
    }
    if (!json.is<JsonObject>() || !json["face"].is<const char*>()) {
        request.send(400, JSON, "{\"status\": \"error\", \"error\": \"face must be a face id\"}");
        return;
    }

    const std::string id = json["face"].as<std::string>();
    if (!bgDisplayManager.requestFace(id)) {
        request.send(400, JSON, "{\"status\": \"error\", \"error\": \"unknown face id\"}");
        return;
    }
    request.send(200, JSON, "{\"status\": \"ok\", \"face\": \"" + id + "\"}");
}

void ServerManager_::handleBrightnessGet(WebRequest& request) {
    if (!enforceAuthentication(request)) {
        return;
    }
    request.send(
        200, JSON, "{\"value\": \"" + brightnessValueName(DisplayManager.getBrightnessValue()) + "\"}");
}

void ServerManager_::handleBrightnessPost(WebRequest& request, JsonVariant json) {
    if (!mayControlDisplay(request)) {
        return;
    }
    BrightnessValue value;
    if (!json.is<JsonObject>() || !json["value"].is<const char*>() ||
        !parseBrightnessValue(json["value"].as<const char*>(), value)) {
        request.send(
            400, JSON,
            "{\"status\": \"error\", \"error\": \"value must be off, red, min, 10 to 100 in steps "
            "of 10, auto_linear or auto_dimmed\"}");
        return;
    }
    DisplayManager.requestBrightnessValue(value);
    request.send(200, JSON, STATUS_OK);
}

void ServerManager_::handleLogin(WebRequest& request, JsonVariant json) {
    if (!json.is<JsonObject>()) {
        request.send(400, JSON, JSON_PARSING_ERROR);
        return;
    }
    if (!isWebAuthEnabled()) {
        request.send(200, JSON, "{\"status\": \"disabled\"}");
        return;
    }
    if (json["password"].as<std::string>() != SettingsManager.settings.web_auth_password) {
        request.send(401, JSON, "{\"status\": \"invalid\"}");
        return;
    }

    webAuthToken = generateAuthToken();
    webAuthTokenIssuedMs = System::millis();
    sendWithCookie(request, buildAuthCookie(webAuthToken, WEB_AUTH_COOKIE_MAX_AGE_SEC));
}

void ServerManager_::handleLogout(WebRequest& request) {
    if (!isWebAuthEnabled()) {
        request.send(200, JSON, "{\"status\": \"disabled\"}");
        return;
    }
    if (!enforceAuthentication(request)) {
        return;
    }
    webAuthToken = "";
    sendWithCookie(request, buildAuthCookie("", 0));
}

void ServerManager_::addAuthRoutes() {
    web->on(
        "/api/auth/status", HttpMethod::GET,
        [this](WebRequest& request) {
            request.send(
                200, JSON,
                std::string("{\"enabled\": ") + boolText(isWebAuthEnabled()) + ", \"authenticated\": " +
                    boolText(isRequestAuthenticated(request)) + ", \"hasPassword\": " +
                    boolText(SettingsManager.settings.web_auth_password.length() > 0) + "}");
        },
        RouteMatch::WITH_SUBPATHS);
    web->onJson(
        "/api/auth/login", [this](WebRequest& request, JsonVariant json) { handleLogin(request, json); },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/api/auth/logout", HttpMethod::POST, [this](WebRequest& request) { handleLogout(request); },
        RouteMatch::WITH_SUBPATHS);
}

void ServerManager_::handleAlarmPost(WebRequest& request, JsonVariant json) {
    if (!enforceAuthentication(request)) {
        return;
    }
    if (!json.is<JsonObject>()) {
        request.send(400, JSON, JSON_PARSING_ERROR);
        return;
    }
    if (!json["rtttl"].is<const char*>()) {
        request.send(400, JSON, "{\"status\": \"rtttl key not found\"}");
        return;
    }

    const std::string melody = Text::trim(json["rtttl"].as<std::string>());
    if (melody.find(':') == std::string::npos) {
        request.send(400, JSON, "{\"status\": \"invalid melody\"}");
        return;
    }

    PeripheryManager.playRTTTLString(melody);
    request.send(200, JSON, STATUS_OK);
}

void ServerManager_::addSettingsRoutes() {
    web->onJson(
        "/api/save",
        [this](WebRequest& request, JsonVariant json) {
            if (!enforceAuthentication(request)) {
                return;
            }
            if (!json.is<JsonObject>()) {
                request.send(200, JSON, JSON_PARSING_ERROR);
                return;
            }
            const bool saved = SettingsManager.trySaveJsonAsSettings(json);
            request.send(200, JSON, saved ? STATUS_OK : "{\"status\": \"Settings save error\"}");
        },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/config.json", HttpMethod::GET,
        [this](WebRequest& request) {
            if (!enforceAuthentication(request)) {
                return;
            }
            std::string json;
            if (!SettingsManager.readConfigJson(json)) {
                request.send(500, JSON, "{\"status\": \"error\", \"error\": \"settings unreadable\"}");
                return;
            }
            request.send(200, JSON, std::move(json));
        },
        RouteMatch::WITH_SUBPATHS);
    web->onJson(
        "/api/alarm", [this](WebRequest& request, JsonVariant json) { handleAlarmPost(request, json); },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/api/reset", HttpMethod::POST,
        [this](WebRequest& request) {
            if (!enforceAuthentication(request)) {
                return;
            }
            request.send(200, JSON, STATUS_OK);
            System::delay(1000);
            System::restart();
        },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/api/factory-reset", HttpMethod::POST,
        [this](WebRequest& request) {
            if (!enforceAuthentication(request)) {
                return;
            }
            request.send(200, JSON, STATUS_OK);
            System::delay(1000);
            SettingsManager.factoryReset();
        },
        RouteMatch::WITH_SUBPATHS);
}

void ServerManager_::handleDisplayPowerPost(WebRequest& request, JsonVariant json) {
    if (!enforceAuthentication(request)) {
        return;
    }
    if (!json.is<JsonObject>()) {
        request.send(400, JSON, JSON_PARSING_ERROR);
        return;
    }
    if (!json["power"].is<const char*>()) {
        request.send(400, JSON, "{\"status\": \"power key not found\"}");
        return;
    }
    const std::string power = json["power"].as<std::string>();
    if (power != "on" && power != "off") {
        request.send(400, JSON, "{\"status\": \"Invalid power state\"}");
        return;
    }
    DisplayManager.setPower(power == "on");
    request.send(200, JSON, STATUS_OK);
}

// Like the buttons, the face and brightness routes change only what the clock shows now: not the
// default face, schedule, cycling, or the brightness configured in the settings.
void ServerManager_::addDisplayRoutes() {
    const auto onControl = [this](const char* path, void (*change)()) {
        web->on(
            path, HttpMethod::POST,
            [this, change](WebRequest& request) {
                if (mayControlDisplay(request)) {
                    change();
                    request.send(200, JSON, STATUS_OK);
                }
            },
            RouteMatch::WITH_SUBPATHS);
    };

    web->onJson(
        "/api/displaypower",
        [this](WebRequest& request, JsonVariant json) { handleDisplayPowerPost(request, json); },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/api/faces", HttpMethod::GET, [this](WebRequest& request) { handleFacesGet(request); },
        RouteMatch::WITH_SUBPATHS);
    // These two match their path exactly; otherwise they would also take the /next and /prev requests
    // below that are sent with a JSON content type.
    web->onJson(
        "/api/face", [this](WebRequest& request, JsonVariant json) { handleFacePost(request, json); },
        RouteMatch::EXACT);
    onControl("/api/face/next", [] { bgDisplayManager.requestNextFace(); });
    onControl("/api/face/prev", [] { bgDisplayManager.requestPreviousFace(); });
    onControl("/api/brightness/next", [] { DisplayManager.requestBrightnessStep(); });
    onControl("/api/brightness/prev", [] { DisplayManager.requestPreviousBrightnessStep(); });
    web->on(
        "/api/brightness", HttpMethod::GET,
        [this](WebRequest& request) { handleBrightnessGet(request); }, RouteMatch::WITH_SUBPATHS);
    web->onJson(
        "/api/brightness",
        [this](WebRequest& request, JsonVariant json) { handleBrightnessPost(request, json); },
        RouteMatch::EXACT);
}

// Whether the clock is connected, the internet is reachable, the setup network is open, and the state
// of the data source.
void ServerManager_::handleStatusGet(WebRequest& request) {
    std::string status = std::string("{\"isConnected\": ") + boolText(isConnected);
    status += std::string(", \"hasInternet\": ") + boolText(Wifi::hasInternet());
    status += std::string(", \"isInAPMode\": ") + boolText(isInAPMode);
    // Signal strength of the home network in dBm; 0 when the clock is not connected to one.
    status += ", \"rssi\": " + std::to_string(isConnected && !isInAPMode ? Wifi::rssi() : 0);
    status += ", \"bgSource\": \"" + toString(bgSourceManager.getCurrentSourceType());
    status += "\", \"bgSourceStatus\": \"" + bgSourceManager.getSourceStatus();
    // This runs in the web server task, so it reads the main loop's snapshot, not the list.
    const GlucoseReading latest = bgSourceManager.getLatestReading();
    status += "\", \"sgv\": " + std::to_string(latest.sgv);
    status +=
        std::string(", \"hasRecentData\": ") +
        boolText(
            !latest.isEmpty() &&
            latest.getSecondsAgo() <= 60 * SettingsManager.settings.bg_data_too_old_threshold_minutes);
    status += ", \"faceId\": \"" + bgDisplayManager.getCurrentFaceId();
    // Which kind of firmware runs, so the settings page offers the matching update.
#ifdef DEBUG
    status += "\", \"debug\": true}";
#else
    status += "\", \"debug\": false}";
#endif
    request.send(200, JSON, std::move(status));
}

// Nearby WiFi networks for the settings page. A blocking scan would stall the web server for seconds,
// so the first call starts a background scan and answers 202, and the page polls until the list arrives
// with 200. Results are dropped once sent, so every scan starts fresh.
void ServerManager_::handleWifiScanGet(WebRequest& request) {
    if (!enforceAuthentication(request)) {
        return;
    }
    const Wifi::ScanState state = Wifi::scanState();
    if (state == Wifi::ScanState::RUNNING) {
        request.send(202, JSON, "{\"status\": \"scanning\"}");
        return;
    }
    // Old results belong to a scan whose page never collected them.
    if (state == Wifi::ScanState::NONE ||
        System::millis() - wifiScanStartedMs > WIFI_SCAN_RESULTS_TTL_MS) {
        // In setup mode the station keeps retrying the saved network, and the radio refuses to
        // scan while it is connecting. The station is not needed until the restart after saving.
        if (isInAPMode) {
            Wifi::disconnect();
        }
        if (!Wifi::startScan()) {
            request.send(503, JSON, "{\"status\": \"error\", \"error\": \"scan failed\"}");
            return;
        }
        wifiScanStartedMs = System::millis();
        request.send(202, JSON, "{\"status\": \"scanning\"}");
        return;
    }

    JsonDocument doc;
    JsonArray networks = doc.to<JsonArray>();
    for (const Wifi::Network& found : Wifi::scanResults()) {
        if (found.ssid.empty()) {
            continue;  // hidden network
        }
        JsonObject network = networks.add<JsonObject>();
        network["ssid"] = found.ssid;
        network["rssi"] = found.rssi;
        network["open"] = found.open;
    }
    Wifi::clearScanResults();
    std::string body;
    serializeJson(doc, body);
    request.send(200, JSON, std::move(body));
}

void ServerManager_::addStatusRoutes() {
    web->on(
        "/api/status", HttpMethod::GET, [this](WebRequest& request) { handleStatusGet(request); },
        RouteMatch::WITH_SUBPATHS);
    web->on(
        "/api/wifi/scan", HttpMethod::GET, [this](WebRequest& request) { handleWifiScanGet(request); },
        RouteMatch::WITH_SUBPATHS);
#ifdef DEBUG
    // Download the in-memory debug log buffer (see LogBuffer). Requires
    // authentication, same as /api/save, since logs may contain network
    // details. Release builds keep no log, so the route answers 404 there.
    // The buffer wraps and loses the boot lines, so the version heads every download.
    web->on(
        "/api/logs", HttpMethod::GET,
        [this](WebRequest& request) {
            if (enforceAuthentication(request)) {
                request.send(200, "text/plain", LogBuffer::get("Nightscout clock " VERSION "\n"));
            }
        },
        RouteMatch::WITH_SUBPATHS);
#endif
}

void ServerManager_::setupWebServer() {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("ServerManager::setupWebServer");
#endif
    web = WebServer::create(80);

    web->addDefaultHeader("Access-Control-Allow-Origin", "*");
    web->addDefaultHeader("Access-Control-Allow-Methods", "GET, POST, PUT");
    web->addDefaultHeader("Access-Control-Allow-Headers", "Content-Type");

    addAuthRoutes();
    addSettingsRoutes();
    addDisplayRoutes();
    addStatusRoutes();
    FirmwareUpdateManager.addRoutes(*web);
    // Not at the first start, when the data source is set up later and App adds them.
    bgSourceManager.addRoutes(*web);
    addEmbeddedFileRoutes();

    // Captive portal detection endpoints
    const auto redirect = [](WebRequest& request) { request.redirect("/"); };
    // Android: responds with HTTP 204 so the device opens the portal
    web->on("/generate_204", HttpMethod::GET, redirect, RouteMatch::WITH_SUBPATHS);
    // Windows: redirect NCSI probe to the settings page
    web->on("/connecttest.txt", HttpMethod::GET, redirect, RouteMatch::WITH_SUBPATHS);

    web->onNotFound(
        [](WebRequest& request) { request.send(request.method() == HttpMethod::OPTIONS ? 200 : 404); });

    web->begin();
}

// Answers with a file built into the firmware. The ETag is the file's CRC, so a browser checks each
// time (no-cache) but downloads the file again only after a firmware update changed it.
static void addEmbeddedFileRoute(
    WebServer& web, const char* path, EmbeddedFile file, const char* contentType, bool gzipped) {
    char etag[16];
    snprintf(etag, sizeof(etag), "\"%lx\"", static_cast<unsigned long>(crc32(0, file.data, file.size)));
    web.on(
        path, HttpMethod::GET,
        [file, contentType, gzipped, etag = std::string(etag)](WebRequest& request) {
            WebResponse response;
            if (request.header("If-None-Match") == etag) {
                response.status = 304;
            } else {
                response.contentType = contentType;
                response.file = file;
                if (gzipped) {
                    response.addHeader("Content-Encoding", "gzip");
                }
            }
            response.addHeader("Cache-Control", "no-cache");
            response.addHeader("ETag", etag);
            request.send(std::move(response));
        },
        RouteMatch::EXACT);
}

void ServerManager_::addEmbeddedFileRoutes() {
    const EmbeddedFile page = EmbeddedFiles::settingsPage();
    addEmbeddedFileRoute(*web, "/", page, "text/html", true);
    addEmbeddedFileRoute(*web, "/index.html", page, "text/html", true);
    addEmbeddedFileRoute(
        *web, "/clockemu.js", EmbeddedFiles::clockPreview(), "application/javascript", true);
    addEmbeddedFileRoute(*web, "/favicon.ico", EmbeddedFiles::icon(), "image/x-icon", true);
    addEmbeddedFileRoute(*web, "/tzdata.json", EmbeddedFiles::timezones(), JSON, true);
    // iOS opens the setup page from this captive portal check.
    addEmbeddedFileRoute(
        *web, "/hotspot-detect.html", EmbeddedFiles::captivePortalPage(), "text/html", false);
    web->on(
        "/version.txt", HttpMethod::GET,
        [](WebRequest& request) {
            WebResponse response;
            response.contentType = "text/plain";
            response.body = VERSION;
            response.addHeader("Cache-Control", "no-store");
            request.send(std::move(response));
        },
        RouteMatch::EXACT);
}

bool ServerManager_::waitForTime(tm& timeinfo) {
    const uint32_t start = System::millis();
    while (!tryGetTimezonedTime(timeinfo)) {
        if (System::millis() - start > TIME_WAIT_MS) {
            return false;
        }
        System::delay(10);
    }
    return true;
}

bool ServerManager_::initTimeIfNeeded() {
    tm timeinfo;

    if (!waitForTime(timeinfo) || getUtcEpoch() - lastTimeSync > TIME_SYNC_INTERVAL) {
        System::startTimeSync("pool.ntp.org");
        if (!waitForTime(timeinfo)) {
            DEBUG_PRINTLN("Failed to obtain time");
            return false;
        }

        lastTimeSync = getUtcEpoch();

        setTimezone();

        timeinfo = getTimezonedTime();

        DEBUG_PRINTF(
            "Timezone is: %s, local time is: %02d.%02d.%d %02d:%02d:%02d\n",
            SettingsManager.settings.tz_libc_value.c_str(), timeinfo.tm_mday, timeinfo.tm_mon + 1,
            timeinfo.tm_year + 1900, timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    }

    return true;
}

void ServerManager_::setTimezone() {
    System::setTimezone(SettingsManager.settings.tz_libc_value.c_str());
}

unsigned long ServerManager_::getUtcEpoch() {
    tm timeinfo;
    if (!waitForTime(timeinfo)) {
        DEBUG_PRINTLN("Failed to obtain time");
        return 0;
    }
    return static_cast<unsigned long>(System::now());
}

tm ServerManager_::getTimezonedTime() {
    tm timeinfo;
    if (!waitForTime(timeinfo)) {
        DEBUG_PRINTLN("Failed to obtain time");
    }
    return timeinfo;
}

// Like getTimezonedTime(), but reports whether the clock actually knows the time, without waiting
// until it does.
bool ServerManager_::tryGetTimezonedTime(tm& timeinfo) {
    timeinfo = System::localTime(System::now());
    return timeinfo.tm_year > (2016 - 1900);
}

void ServerManager_::stop() {
    web->end();
    web.reset();
    if (isInAPMode) {
        Wifi::stopSetupNetwork();
    }
    Wifi::disconnect();
}

void ServerManager_::setup() {
    Wifi::setHostname(getHostname());

    myIP = startWifi(true);
    DEBUG_PRINTF("My IP: %s", myIP.c_str());

    setupWebServer();
    setTimezone();

    isConnected = !isInAPMode;
    if (isConnected) {
        Wifi::startInternetCheck();
    }
}

void ServerManager_::tick() {
    if (isInAPMode) {
        Wifi::serveSetupNetwork();
    } else {
        initTimeIfNeeded();
        keepWifiConnected();
    }
}

// The WiFi library reconnects by itself only after some disconnect reasons. When the access points
// were switched off and on, a connection attempt ended in a timeout (reason 39), and the clock stayed
// off the network for 9 minutes, until 10 failed data requests made it reconnect. So while it is not
// connected, this asks again every 30 seconds.
void ServerManager_::keepWifiConnected() {
    if (Wifi::isConnected()) {
        wifiLostMs = 0;
        roamIfWeak();
        return;
    }
    const uint32_t now = System::millis();
    if (wifiLostMs == 0) {
        wifiLostMs = now;
        wifiRetryMs = now;
        return;
    }
    if (now - wifiRetryMs < 30000 || Wifi::scanState() == Wifi::ScanState::RUNNING) {
        return;
    }
    wifiRetryMs = now;
    DEBUG_PRINTF(
        "WiFi lost %lu s ago, reconnecting", static_cast<unsigned long>((now - wifiLostMs) / 1000));
    Wifi::reconnect();
}

// The WiFi library does not roam: when the nearest access point was off for a while, the clock moved
// to a far one (-77 dBm instead of -59) and stayed there after the near one came back. So while the
// signal is weak, every 5 minutes this scans for the network's other access points in the background,
// and reconnects when one is 10 dB stronger; a connection joins the strongest.
void ServerManager_::roamIfWeak() {
    if (roamScanning) {
        const Wifi::ScanState state = Wifi::scanState();
        if (state == Wifi::ScanState::RUNNING) {
            return;
        }
        roamScanning = false;
        if (state == Wifi::ScanState::NONE || !Wifi::isConnected()) {
            return;
        }
        const std::string ssid = Wifi::ssid();
        uint8_t current[6];
        Wifi::bssid(current);
        const int rssi = Wifi::rssi();
        int best = -127;
        for (const Wifi::Network& network : Wifi::scanResults()) {
            if (network.ssid == ssid && memcmp(network.bssid, current, sizeof(current)) != 0) {
                best = std::max(best, network.rssi);
            }
        }
        // The settings page starts a new scan when it finds no results.
        Wifi::clearScanResults();
        if (best >= rssi + 10) {
            DEBUG_PRINTF(
                "WiFi signal %d dBm, another access point has %d dBm, reconnecting", rssi, best);
            Wifi::reconnect();
        }
        return;
    }
    const uint32_t now = System::millis();
    if (now - roamCheckMs < 5 * 60 * 1000) {
        return;
    }
    roamCheckMs = now;
    if (Wifi::rssi() >= -70 || Wifi::scanState() == Wifi::ScanState::RUNNING) {
        return;
    }
    roamScanning = Wifi::startScan();
}
