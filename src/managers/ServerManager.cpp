#include "managers/ServerManager.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <utility>

#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/FirmwareUpdateManager.h"
#include "managers/PeripheryManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "platform/EmbeddedFiles.h"
#include "platform/Sensors.h"
#include "platform/System.h"
#include "platform/Wifi.h"
#include "utilities/Common.h"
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

// Web authentication constants, cookie set for 10 minutes
static const uint32_t WEB_AUTH_TOKEN_TTL_MS = 10 * 60 * 1000;
static const int WEB_AUTH_COOKIE_MAX_AGE_SEC = 10 * 60;
static const char* WEB_AUTH_COOKIE_NAME = "auth_token";

// How long a question about the time waits for a clock that does not know it yet.
static const uint32_t TIME_WAIT_MS = 5000;

static const char* JSON = "application/json";
static const char* STATUS_OK = "{\"status\": \"ok\"}";
static const char* JSON_PARSING_ERROR = "{\"status\": \"json parsing error\"}";

// The login of the settings page: one at a time, for ten minutes.
static string webAuthToken;
static uint32_t webAuthTokenIssuedMs = 0;

static string getCookieValue(string cookieHeader, string name) {
    size_t pos = 0;
    while (pos < cookieHeader.length()) {
        size_t end = min(cookieHeader.find(';', pos), cookieHeader.length());
        string pair = Text::trim(cookieHeader.substr(pos, end - pos));
        size_t eq = pair.find('=');
        if (eq != string::npos && eq > 0 && Text::trim(pair.substr(0, eq)) == name) {
            return pair.substr(eq + 1);
        }
        pos = end + 1;
    }
    return "";
}

static string buildAuthCookie(string token, int maxAgeSeconds) {
    return string(WEB_AUTH_COOKIE_NAME) + "=" + token + "; Max-Age=" + to_string(maxAgeSeconds) +
           "; Path=/; SameSite=Strict; HttpOnly";
}

static void sendWithCookie(WebRequest& request, string cookie) {
    WebResponse response;
    response.contentType = JSON;
    response.body = STATUS_OK;
    response.addHeader("Set-Cookie", cookie);
    request.send(response);
}

static const char* boolText(bool value) { return value ? "true" : "false"; }

static bool isWebAuthEnabled() {
    return SettingsManager.settings.web_auth_enable &&
           SettingsManager.settings.web_auth_password.length() > 0;
}

static bool isRequestAuthenticated(WebRequest& request) {
    if (!isWebAuthEnabled() || webAuthToken.empty() ||
        System::millis() - webAuthTokenIssuedMs > WEB_AUTH_TOKEN_TTL_MS) {
        return false;
    }
    return getCookieValue(request.header("Cookie"), WEB_AUTH_COOKIE_NAME) == webAuthToken;
}

static string generateAuthToken() {
    uint8_t random[16];
    System::fillRandom(random, sizeof(random));
    return Text::toHex(random, sizeof(random));
}

bool ServerManager_::isAuthorized(WebRequest& request) {
    return !isWebAuthEnabled() || isRequestAuthenticated(request);
}

bool ServerManager_::enforceAuthentication(WebRequest& request) {
    if (isAuthorized(request)) {
        return true;
    }
    request.send(401, JSON, "{\"status\": \"unauthorized\"}");
    return false;
}

static void handleAuthStatus(WebRequest& request) {
    request.send(
        200, JSON,
        string("{\"enabled\": ") + boolText(isWebAuthEnabled()) +
            ", \"authenticated\": " + boolText(isRequestAuthenticated(request)) + ", \"hasPassword\": " +
            boolText(SettingsManager.settings.web_auth_password.length() > 0) + "}");
}

static void handleLogin(WebRequest& request, JsonVariant json) {
    if (!json.is<JsonObject>()) {
        request.send(400, JSON, JSON_PARSING_ERROR);
        return;
    }
    if (!isWebAuthEnabled()) {
        request.send(200, JSON, "{\"status\": \"disabled\"}");
        return;
    }
    if (json["password"].as<string>() != SettingsManager.settings.web_auth_password) {
        request.send(401, JSON, "{\"status\": \"invalid\"}");
        return;
    }

    webAuthToken = generateAuthToken();
    webAuthTokenIssuedMs = System::millis();
    sendWithCookie(request, buildAuthCookie(webAuthToken, WEB_AUTH_COOKIE_MAX_AGE_SEC));
}

static void handleLogout(WebRequest& request) {
    if (!isWebAuthEnabled()) {
        request.send(200, JSON, "{\"status\": \"disabled\"}");
        return;
    }
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    webAuthToken = "";
    sendWithCookie(request, buildAuthCookie("", 0));
}

static void addAuthRoutes(WebServer& web) {
    web.on("/api/auth/status", HttpMethod::GET, handleAuthStatus, RouteMatch::WITH_SUBPATHS);
    web.onJson("/api/auth/login", handleLogin, RouteMatch::WITH_SUBPATHS);
    web.on("/api/auth/logout", HttpMethod::POST, handleLogout, RouteMatch::WITH_SUBPATHS);
}

static void handleSave(WebRequest& request, JsonVariant json) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    if (!json.is<JsonObject>()) {
        request.send(200, JSON, JSON_PARSING_ERROR);
        return;
    }
    bool saved = SettingsManager.trySaveJsonAsSettings(json);
    request.send(200, JSON, saved ? STATUS_OK : "{\"status\": \"Settings save error\"}");
}

static void handleConfigGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    string json;
    if (!SettingsManager.readConfigJson(json)) {
        request.send(500, JSON, "{\"status\": \"error\", \"error\": \"settings unreadable\"}");
        return;
    }
    // The settings can be large, so they are moved into the answer instead of copied.
    request.send(200, JSON, std::move(json));
}

static void handleAlarmPost(WebRequest& request, JsonVariant json) {
    if (!ServerManager.enforceAuthentication(request)) {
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

    string melody = Text::trim(json["rtttl"].as<string>());
    if (melody.find(':') == string::npos) {
        request.send(400, JSON, "{\"status\": \"invalid melody\"}");
        return;
    }

    PeripheryManager.playRTTTLString(melody);
    request.send(200, JSON, STATUS_OK);
}

static void handleReset(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    request.send(200, JSON, STATUS_OK);
    System::delay(1000);
    System::restart();
}

static void handleFactoryReset(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    request.send(200, JSON, STATUS_OK);
    System::delay(1000);
    SettingsManager.factoryReset();
}

static void addSettingsRoutes(WebServer& web) {
    web.onJson("/api/save", handleSave, RouteMatch::WITH_SUBPATHS);
    web.on("/config.json", HttpMethod::GET, handleConfigGet, RouteMatch::WITH_SUBPATHS);
    web.onJson("/api/alarm", handleAlarmPost, RouteMatch::WITH_SUBPATHS);
    web.on("/api/reset", HttpMethod::POST, handleReset, RouteMatch::WITH_SUBPATHS);
    web.on("/api/factory-reset", HttpMethod::POST, handleFactoryReset, RouteMatch::WITH_SUBPATHS);
}

static void handleDisplayPowerPost(WebRequest& request, JsonVariant json) {
    if (!ServerManager.enforceAuthentication(request)) {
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
    string power = json["power"].as<string>();
    if (power != "on" && power != "off") {
        request.send(400, JSON, "{\"status\": \"Invalid power state\"}");
        return;
    }
    DisplayManager.setPower(power == "on");
    request.send(200, JSON, STATUS_OK);
}

static void handleFacesGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }

    JsonDocument doc;
    JsonArray faces = doc.to<JsonArray>();
    vector<RegisteredClockFace> allFaces = bgDisplayManager.getFaces();
    for (size_t index = 0; index < allFaces.size(); index++) {
        JsonObject item = faces.add<JsonObject>();
        item["id"] = allFaces[index].id;
        item["name"] = allFaces[index].name;
        item["active"] = bgDisplayManager.isFaceActive(index);
    }
    string body;
    serializeJson(doc, body);
    request.send(200, JSON, body);
}

// For the routes that change what the display shows: whether the request may. Answers it if not.
static bool mayControlDisplay(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return false;
    }
    if (WifiManager.isInAPMode) {
        request.send(
            503, JSON, "{\"status\": \"error\", \"error\": \"display control unavailable in AP mode\"}");
        return false;
    }
    return true;
}

static void handleFacePost(WebRequest& request, JsonVariant json) {
    if (!mayControlDisplay(request)) {
        return;
    }
    if (!json.is<JsonObject>() || !json["face"].is<const char*>()) {
        request.send(400, JSON, "{\"status\": \"error\", \"error\": \"face must be a face id\"}");
        return;
    }

    string id = json["face"].as<string>();
    if (!bgDisplayManager.requestFace(id)) {
        request.send(400, JSON, "{\"status\": \"error\", \"error\": \"unknown face id\"}");
        return;
    }
    request.send(200, JSON, "{\"status\": \"ok\", \"face\": \"" + id + "\"}");
}

static void handleNextFace(WebRequest& request) {
    if (mayControlDisplay(request)) {
        bgDisplayManager.requestNextFace();
        request.send(200, JSON, STATUS_OK);
    }
}

static void handlePreviousFace(WebRequest& request) {
    if (mayControlDisplay(request)) {
        bgDisplayManager.requestPreviousFace();
        request.send(200, JSON, STATUS_OK);
    }
}

static void handleNextBrightness(WebRequest& request) {
    if (mayControlDisplay(request)) {
        DisplayManager.requestBrightnessStep();
        request.send(200, JSON, STATUS_OK);
    }
}

static void handlePreviousBrightness(WebRequest& request) {
    if (mayControlDisplay(request)) {
        DisplayManager.requestPreviousBrightnessStep();
        request.send(200, JSON, STATUS_OK);
    }
}

static void handleBrightnessGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    request.send(
        200, JSON, "{\"value\": \"" + brightnessValueName(DisplayManager.getBrightnessValue()) + "\"}");
}

static void handleBrightnessPost(WebRequest& request, JsonVariant json) {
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
    if ((value.kind == BrightnessValue::AUTO_LINEAR || value.kind == BrightnessValue::AUTO_DIMMED) &&
        !Sensors::hasLightSensor()) {
        request.send(
            400, JSON, "{\"status\": \"error\", \"error\": \"this clock has no light sensor\"}");
        return;
    }
    DisplayManager.requestBrightnessValue(value);
    request.send(200, JSON, STATUS_OK);
}

// Like the buttons, the face and brightness routes change only what the clock shows now: not the
// default face, schedule, cycling, or the brightness configured in the settings.
static void addDisplayRoutes(WebServer& web) {
    web.onJson("/api/displaypower", handleDisplayPowerPost, RouteMatch::WITH_SUBPATHS);
    web.on("/api/faces", HttpMethod::GET, handleFacesGet, RouteMatch::WITH_SUBPATHS);
    // These two match their path exactly; otherwise they would also take the /next and /prev requests
    // below that are sent with a JSON content type.
    web.onJson("/api/face", handleFacePost, RouteMatch::EXACT);
    web.on("/api/face/next", HttpMethod::POST, handleNextFace, RouteMatch::WITH_SUBPATHS);
    web.on("/api/face/prev", HttpMethod::POST, handlePreviousFace, RouteMatch::WITH_SUBPATHS);
    web.on("/api/brightness/next", HttpMethod::POST, handleNextBrightness, RouteMatch::WITH_SUBPATHS);
    web.on(
        "/api/brightness/prev", HttpMethod::POST, handlePreviousBrightness, RouteMatch::WITH_SUBPATHS);
    web.on("/api/brightness", HttpMethod::GET, handleBrightnessGet, RouteMatch::WITH_SUBPATHS);
    web.onJson("/api/brightness", handleBrightnessPost, RouteMatch::EXACT);
}

// Whether the clock is connected, the internet is reachable, the setup network is open, and the state
// of the data source.
static void handleStatusGet(WebRequest& request) {
    string status = string("{\"isConnected\": ") + boolText(WifiManager.isConnected);
    status += string(", \"hasInternet\": ") + boolText(Wifi::hasInternet());
    status += string(", \"isInAPMode\": ") + boolText(WifiManager.isInAPMode);
    // Signal strength of the home network in dBm; 0 when the clock is not connected to one.
    int rssi = 0;
    if (WifiManager.isConnected && !WifiManager.isInAPMode) {
        rssi = Wifi::rssi();
    }
    status += ", \"rssi\": " + to_string(rssi);
    status += ", \"bgSource\": \"" + toString(bgSourceManager.getCurrentSourceType());
    status += "\", \"bgSourceStatus\": \"" + bgSourceManager.getSourceStatus();
    // This runs in the web server task, so it reads the main loop's snapshot, not the list.
    GlucoseReading latest = bgSourceManager.getLatestReading();
    status += "\", \"sgv\": " + to_string(latest.sgv);
    bool hasRecentData =
        !latest.isEmpty() &&
        latest.getSecondsAgo() <= 60 * SettingsManager.settings.bg_data_too_old_threshold_minutes;
    status += string(", \"hasRecentData\": ") + boolText(hasRecentData);
    status += ", \"faceId\": \"" + bgDisplayManager.getCurrentFaceId();
    // Which kind of firmware runs, so the settings page offers the matching update.
#ifdef DEBUG
    status += "\", \"debug\": true}";
#else
    status += "\", \"debug\": false}";
#endif
    request.send(200, JSON, status);
}

// Nearby WiFi networks for the settings page. A blocking scan would stall the web server for seconds,
// so the first call starts a background scan and answers 202, and the page polls until the list arrives
// with 200. Results are dropped once sent, so every scan starts fresh.
static void handleWifiScanGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    vector<Wifi::Network> around;
    WifiManager_::ScanAnswer answer = WifiManager.scanForNetworks(around);
    if (answer == WifiManager_::ScanAnswer::FAILED) {
        request.send(503, JSON, "{\"status\": \"error\", \"error\": \"scan failed\"}");
        return;
    }
    if (answer != WifiManager_::ScanAnswer::DONE) {
        request.send(202, JSON, "{\"status\": \"scanning\"}");
        return;
    }

    JsonDocument doc;
    JsonArray networks = doc.to<JsonArray>();
    for (Wifi::Network found : around) {
        if (found.ssid.empty()) {
            continue;  // hidden network
        }
        JsonObject network = networks.add<JsonObject>();
        network["ssid"] = found.ssid;
        network["rssi"] = found.rssi;
        network["open"] = found.open;
    }
    string body;
    serializeJson(doc, body);
    request.send(200, JSON, body);
}

#ifdef DEBUG
// The in-memory debug log (see LogBuffer). It needs a login, as /api/save does, since the log may
// contain network details. The buffer wraps and loses the boot lines, so the version heads every
// download.
static void handleLogsGet(WebRequest& request) {
    if (ServerManager.enforceAuthentication(request)) {
        request.send(200, "text/plain", LogBuffer::get("Nightscout clock " VERSION "\n"));
    }
}
#endif

static void addStatusRoutes(WebServer& web) {
    web.on("/api/status", HttpMethod::GET, handleStatusGet, RouteMatch::WITH_SUBPATHS);
    web.on("/api/wifi/scan", HttpMethod::GET, handleWifiScanGet, RouteMatch::WITH_SUBPATHS);
#ifdef DEBUG
    // Release builds keep no log, so the route answers 404 there.
    web.on("/api/logs", HttpMethod::GET, handleLogsGet, RouteMatch::WITH_SUBPATHS);
#endif
}

// Answers with a file built into the firmware. The ETag is the file's CRC, so a browser checks each
// time (no-cache) but downloads the file again only after a firmware update changed it.
static void addEmbeddedFileRoute(
    WebServer& web, const char* path, EmbeddedFile file, const char* contentType, bool gzipped) {
    char etagText[16];
    snprintf(
        etagText, sizeof(etagText), "\"%lx\"",
        static_cast<unsigned long>(crc32(0, file.data, file.size)));
    string etag = etagText;
    // Each route keeps its own file, so this handler is a lambda that holds it.
    web.on(
        path, HttpMethod::GET,
        [file, contentType, gzipped, etag](WebRequest& request) {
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
            request.send(response);
        },
        RouteMatch::EXACT);
}

static void handleVersionGet(WebRequest& request) {
    WebResponse response;
    response.contentType = "text/plain";
    response.body = VERSION;
    response.addHeader("Cache-Control", "no-store");
    request.send(response);
}

static void addEmbeddedFileRoutes(WebServer& web) {
    EmbeddedFile page = EmbeddedFiles::settingsPage();
    addEmbeddedFileRoute(web, "/", page, "text/html", true);
    addEmbeddedFileRoute(web, "/index.html", page, "text/html", true);
    addEmbeddedFileRoute(
        web, "/clockemu.js", EmbeddedFiles::clockPreview(), "application/javascript", true);
    addEmbeddedFileRoute(web, "/favicon.ico", EmbeddedFiles::icon(), "image/x-icon", true);
    addEmbeddedFileRoute(web, "/tzdata.json", EmbeddedFiles::timezones(), JSON, true);
    // iOS opens the setup page from this captive portal check.
    addEmbeddedFileRoute(
        web, "/hotspot-detect.html", EmbeddedFiles::captivePortalPage(), "text/html", false);
    web.on("/version.txt", HttpMethod::GET, handleVersionGet, RouteMatch::EXACT);
}

// For the captive portal checks of phones and computers.
static void redirectToSettings(WebRequest& request) { request.redirect("/"); }

static void handleNotFound(WebRequest& request) {
    if (request.method() == HttpMethod::OPTIONS) {
        request.send(200);
    } else {
        request.send(404);
    }
}

void ServerManager_::setupWebServer() {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("ServerManager::setupWebServer");
#endif
    web = WebServer::create(80);

    web->addDefaultHeader("Access-Control-Allow-Origin", "*");
    web->addDefaultHeader("Access-Control-Allow-Methods", "GET, POST, PUT");
    web->addDefaultHeader("Access-Control-Allow-Headers", "Content-Type");

    addAuthRoutes(*web);
    addSettingsRoutes(*web);
    addDisplayRoutes(*web);
    addStatusRoutes(*web);
    FirmwareUpdateManager.addRoutes(*web);
    // Not at the first start, when the data source is set up later and App adds them.
    bgSourceManager.addRoutes(*web);
    addEmbeddedFileRoutes(*web);

    // Android: responds with HTTP 204 so the device opens the portal
    web->on("/generate_204", HttpMethod::GET, redirectToSettings, RouteMatch::WITH_SUBPATHS);
    // Windows: redirect NCSI probe to the settings page
    web->on("/connecttest.txt", HttpMethod::GET, redirectToSettings, RouteMatch::WITH_SUBPATHS);

    web->onNotFound(handleNotFound);

    web->begin();
}

bool ServerManager_::waitForTime(tm& timeinfo) {
    uint32_t start = System::millis();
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
}

void ServerManager_::setup() {
    setupWebServer();
    setTimezone();
}

void ServerManager_::tick() {
    // The setup network does not lead to a time server.
    if (!WifiManager.isInAPMode) {
        initTimeIfNeeded();
    }
}
