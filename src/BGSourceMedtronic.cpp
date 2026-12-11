#include "BGSourceMedtronic.h"

#include <AsyncJson.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>

#include "CareLinkReadingsTail.h"
#include "CareLinkText.h"
#include "ConfigStore.h"
#include "SettingsManager.h"
#include "TlsMemory.h"

namespace {
// The CareLink Connect app's own Auth0 clients, from its SSO configuration
// (https://carelink.minimed.eu/configs/v1/carepartner_auth0_ous_sso_config_v1.json and the US
// one). They are public clients: no secret, and the sign-in ends at the app's address.
const char* REDIRECT_URI = "com.medtronic.carepartner:/sso";
const char* SCOPE = "profile openid offline_access";
const char* USER_AGENT_APP = "Dalvik/2.1.0 (Linux; U; Android 14; Pixel 8 Build/AP2A.240805.005)";
// Paths of the requests the clock makes.
const char* TOKEN_PATH = "/oauth/token";
const char* REVOKE_PATH = "/oauth/revoke";
const char* USER_PATH = "/users/me";
const char* PATIENTS_PATH = "/links/patients";
const char* DATA_PATH = "/display/message";
const char* SECRET_REFRESH_TOKEN = "carelink_rt";
const char* SECRET_REGION = "carelink_reg";
// A sign-in started on the settings page must come back within this time.
const unsigned long long SIGN_IN_WINDOW_SECONDS = 20 * 60;
// CareLink has a reading every 5 minutes, uploaded a minute or two after it.
const unsigned long long READING_INTERVAL_SECONDS = 5 * 60;
const unsigned long long UPLOAD_DELAY_SECONDS = 30;
// Readings read from the data: 4 hours, the 3 the clock keeps and some to spare.
const size_t READINGS_KEPT = 4 * 60 * 60 / READING_INTERVAL_SECONDS;

// Passes a stream on through CareLinkReadingsTail, one character at a time as the parser asks.
class ReadingsTailStream : public Stream {
public:
    ReadingsTailStream(Stream& source, size_t keep) : source(source), tail(keep) {}
    int available() override { return fill() ? static_cast<int>(pending.size() - position) : 0; }
    int read() override { return fill() ? static_cast<unsigned char>(pending[position++]) : -1; }
    int peek() override { return fill() ? static_cast<unsigned char>(pending[position]) : -1; }
    size_t write(uint8_t) override { return 0; }
#ifdef DEBUG_MEMORY
    // The least free heap seen while reading: sampled every 64 characters and at each reading kept,
    // with what mbedTLS held then and the characters read until then.
    size_t lowestFreeHeap = SIZE_MAX;
    size_t tlsAtLowest = 0;
    size_t readAtLowest = 0;
#endif

private:
    Stream& source;
    CareLinkReadingsTail tail;
    std::string pending;
    size_t position = 0;
    bool ended = false;
#ifdef DEBUG_MEMORY
    size_t steps = 0;
#endif

    bool fill() {
        while (position >= pending.size()) {
            pending.clear();
            position = 0;
            if (!tail.takeKept(pending)) {
                if (ended) {
                    return false;
                }
                char c;
                if (source.readBytes(&c, 1) == 1) {
                    tail.put(c, pending);
                } else {
                    ended = true;
                    tail.finish();
                }
            }
#ifdef DEBUG_MEMORY
            if (++steps % 64 == 0 || pending.size() > 1) {
                size_t free = heap_caps_get_free_size(MALLOC_CAP_8BIT);
                if (free < lowestFreeHeap) {
                    lowestFreeHeap = free;
                    tlsAtLowest = TlsMemory::bytesNow();
                    readAtLowest = steps;
                }
            }
#endif
        }
        return true;
    }
};

void addRoute(const char* uri, WebRequestMethodComposite method, ArRequestHandlerFunction onRequest) {
    auto handler = new AsyncCallbackWebHandler();
    handler->setUri(uri);
    handler->setMethod(method);
    handler->onRequest(onRequest);
    ServerManager.addHandler(handler);
}

String jsonString(const String& value) {
    JsonDocument doc;
    doc.set(value);
    String out;
    serializeJson(doc, out);
    return out;
}
}  // namespace

const BGSourceMedtronic::Region BGSourceMedtronic::regions[] = {
    {"EU", "carelink-login.minimed.eu", "PeAhkbhQWlQRxJiQxWfcFBiGus1lxfe9", "carepartner.patient.ous",
     "https://carelink.minimed.eu/api/carepartner/v2",
     "https://clcloud.minimed.eu/connect/carepartner/v13"},
    {"US", "carelink-login.minimed.com", "0FGoNwY0SP8ZmESYSfEOgMw03c58c1hk", "carepartner.patient.us",
     "https://carelink.minimed.com/api/carepartner/v2",
     "https://clcloud.minimed.com/connect/carepartner/v13"},
};

const BGSourceMedtronic::Region& BGSourceMedtronic::region() const {
    return SettingsManager.settings.carelink_region == "US" ? regions[1] : regions[0];
}

void BGSourceMedtronic::setup() {
    BGSource::setup();
    // A request every 5 minutes, to three hosts: a connection kept open would hold about 40 KB of
    // TLS memory between them for little gain.
    client->setReuse(false);
    refreshToken = ConfigStore::readSecret(SECRET_REFRESH_TOKEN);
    // A sign-in belongs to the region it was made in.
    if (refreshToken.length() > 0 && ConfigStore::readSecret(SECRET_REGION) != region().name) {
        DEBUG_PRINTLN("CareLink: the region changed since the sign-in, it is needed again");
        forgetSignIn("The region changed. Sign in to CareLink again.");
    }
    status = refreshToken.length() > 0 ? "initialized" : "signin_required";
    registerHandlers();
}

void BGSourceMedtronic::registerHandlers() {
    // Starts a sign-in: the address to open, with the PKCE challenge of a verifier only the clock has.
    ServerManager.addHandler(new AsyncCallbackJsonWebHandler(
        "/api/carelink/signin", [this](AsyncWebServerRequest* request, JsonVariant&) {
            if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
                return;
            }
            request->send(200, "application/json", "{\"url\":" + jsonString(startSignIn()) + "}");
        }));

    // Where the sign-in helper sends the browser with the code. The state proves that the sign-in
    // was started here, by someone allowed to change the settings.
    addRoute("/api/carelink/callback", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (rejectIfStopped(request)) {
            return;
        }
        String code = request->hasParam("code") ? request->getParam("code")->value() : "";
        String state = request->hasParam("state") ? request->getParam("state")->value() : "";
        String error;
        bool ok = acceptRedirect(code, state, error);
        String page =
            "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" "
            "content=\"width=device-width,initial-scale=1\">";
        if (ok) {
            // The settings page loads a few hundred KB, which would compete for memory with the
            // clock's first CareLink requests, right after this.
            page += "<meta http-equiv=\"refresh\" content=\"10;url=/#glucose\">";
        }
        page += "<title>CareLink</title></head><body style=\"font-family:sans-serif;margin:2em\">";
        page += ok ? "<p>Signed in. The clock is finishing the sign-in; returning to its settings...</p>"
                   : "<p>" + error + "</p><p><a href=\"/#glucose\">Back to the clock's settings</a></p>";
        page += "</body></html>";
        request->send(ok ? 200 : 400, "text/html", page);
    });

    // The same, with the address pasted on the settings page: for a sign-in in a browser of the
    // user's own, whose developer tools show where it ended.
    ServerManager.addHandler(new AsyncCallbackJsonWebHandler(
        "/api/carelink/code", [this](AsyncWebServerRequest* request, JsonVariant& json) {
            if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
                return;
            }
            std::string address = json["url"].is<const char*>() ? json["url"].as<const char*>() : "";
            String code = CareLinkText::queryParameter(address, "code").c_str();
            String state = CareLinkText::queryParameter(address, "state").c_str();
            String error;
            if (acceptRedirect(code, state, error)) {
                request->send(200, "application/json", "{\"status\":\"ok\"}");
            } else {
                request->send(
                    400, "application/json",
                    "{\"status\":\"error\",\"error\":" + jsonString(error) + "}");
            }
        }));

    addRoute("/api/carelink/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
            return;
        }
        std::lock_guard<std::mutex> lock(signInMutex);
        String response = "{\"signedIn\":";
        response += refreshToken.length() > 0 ? "true" : "false";
        response += ",\"signingIn\":";
        response += pendingCode.length() > 0 ? "true" : "false";
        response +=
            ",\"error\":" + (signInError.length() > 0 ? jsonString(signInError) : String("null"));
        response += ",\"account\":" + accountJson + "}";
        request->send(200, "application/json", response);
    });

    addRoute("/api/carelink/signout", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
            return;
        }
        std::lock_guard<std::mutex> lock(signInMutex);
        signOutRequested = true;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
}

String BGSourceMedtronic::startSignIn() {
    uint8_t random[48];
    esp_fill_random(random, sizeof(random));
    std::string verifier = CareLinkText::base64Url(random, 32);
    std::string state = CareLinkText::base64Url(random + 32, 16);
    uint8_t digest[32];
    mbedtls_sha256((const unsigned char*)verifier.data(), verifier.size(), digest, 0);
    std::string challenge = CareLinkText::base64Url(digest, sizeof(digest));

    const Region& r = region();
    String url =
        String("https://") + r.loginHost + "/authorize?client_id=" + r.clientId +
        "&response_type=code&scope=" + CareLinkText::urlEncode(SCOPE).c_str() +
        "&audience=" + r.audience + "&redirect_uri=" + CareLinkText::urlEncode(REDIRECT_URI).c_str() +
        "&code_challenge=" + challenge.c_str() + "&code_challenge_method=S256&state=" + state.c_str();

    std::lock_guard<std::mutex> lock(signInMutex);
    pendingVerifier = verifier.c_str();
    pendingState = state.c_str();
    pendingSince = time(NULL);
    pendingCode = "";
    signInError = "";
    return url;
}

bool BGSourceMedtronic::acceptRedirect(const String& code, const String& state, String& error) {
    std::lock_guard<std::mutex> lock(signInMutex);
    if (code.length() == 0 || code.length() > 512) {
        error = "That is not the address a CareLink sign-in ends at: it has no code.";
        return false;
    }
    if (pendingState.length() == 0 || state != pendingState) {
        error =
            "This sign-in was not started on this clock, or a newer one was. Start it again from the "
            "clock's settings.";
        return false;
    }
    if ((unsigned long long)time(NULL) > pendingSince + SIGN_IN_WINDOW_SECONDS) {
        error = "This sign-in took too long. Start it again from the clock's settings.";
        return false;
    }
    pendingCode = code;
    pendingState = "";
    return true;
}

void BGSourceMedtronic::setSignInError(const String& error) {
    std::lock_guard<std::mutex> lock(signInMutex);
    signInError = error;
}

void BGSourceMedtronic::forgetSignIn(const String& reason) {
    refreshToken = "";
    accessToken = "";
    accessTokenExpires = 0;
    username = "";
    role = "";
    patients.clear();
    patientUsername = "";
    ConfigStore::writeSecret(SECRET_REFRESH_TOKEN, "");
    ConfigStore::writeSecret(SECRET_REGION, "");
    status = "signin_required";
    std::lock_guard<std::mutex> lock(signInMutex);
    signInError = reason;
    accountJson = "null";
}

void BGSourceMedtronic::handleSignInRequests() {
    String code, verifier;
    bool signOut;
    {
        std::lock_guard<std::mutex> lock(signInMutex);
        signOut = signOutRequested;
        signOutRequested = false;
        code = pendingCode;
        verifier = pendingVerifier;
        if (code.length() > 0) {
            pendingVerifier = "";
        }
    }
    if (signOut) {
        if (refreshToken.length() > 0) {
            // So the token stops working, not only on the clock. A failure changes nothing here.
            client->begin(*wifiSecureClient, String("https://") + region().loginHost + REVOKE_PATH);
            client->addHeader("Content-Type", "application/x-www-form-urlencoded");
            client->POST(
                String("client_id=") + region().clientId +
                "&token=" + CareLinkText::urlEncode(refreshToken.c_str()).c_str());
            client->end();
        }
        forgetSignIn("");
        // The next sign-in may be another account's; it chooses its patient again. A sign-in that
        // only expired keeps the choice.
        if (SettingsManager.settings.carelink_patient_id.length() > 0) {
            SettingsManager.settings.carelink_patient_id = "";
            SettingsManager.saveSettingsToFile();
        }
        DEBUG_PRINTLN("CareLink: signed out");
    }
    if (code.length() > 0) {
        bool ok = exchangeCode(code, verifier);
        std::lock_guard<std::mutex> lock(signInMutex);
        pendingCode = "";
        if (ok) {
            signInError = "";
        }
    }
}

void BGSourceMedtronic::tick() {
    handleSignInRequests();
    // Until the person signs in, or chooses whom to follow, the message scrolls pass after pass like
    // an error, but without restarting: sign-in requests are handled between passes, and each start
    // would renew the sign-in.
    if (refreshToken.length() == 0) {
        status = "signin_required";
        DisplayManager.showFatalError(
            "Sign in to CareLink at http://" + ServerManager.myIP.toString() + "/", false);
        return;
    }
    if (waitingForPatient()) {
        // As LibreLinkUp says it.
        status = "multiple_patients_no_match";
        DisplayManager.showFatalError(
            "Multiple patients detected, go to http://" + ServerManager.myIP.toString() +
                "/ to select a patient",
            false);
        return;
    }
    BGSource::tick();
}

bool BGSourceMedtronic::waitingForPatient() const {
    return username.length() > 0 && role.startsWith("CARE_PARTNER") && patientUsername.length() == 0;
}

bool BGSourceMedtronic::exchangeCode(const String& code, const String& verifier) {
    DEBUG_PRINTLN("CareLink: exchanging the sign-in code");
    String body = String("grant_type=authorization_code&client_id=") + region().clientId +
                  "&code=" + CareLinkText::urlEncode(code.c_str()).c_str() +
                  "&redirect_uri=" + CareLinkText::urlEncode(REDIRECT_URI).c_str() +
                  "&code_verifier=" + verifier;
    if (!requestToken(body, false)) {
        return false;
    }
    ConfigStore::writeSecret(SECRET_REGION, region().name);
    // The account may be another one than before.
    username = "";
    role = "";
    patients.clear();
    patientUsername = "";
    status = "initialized";
    // Read the data now rather than at the next poll.
    lastCallAttemptEpoch = 0;
    return true;
}

bool BGSourceMedtronic::refreshAccessToken() {
    String body = String("grant_type=refresh_token&client_id=") + region().clientId +
                  "&refresh_token=" + CareLinkText::urlEncode(refreshToken.c_str()).c_str();
    return requestToken(body, true);
}

bool BGSourceMedtronic::requestToken(const String& body, bool isRefresh) {
    client->begin(*wifiSecureClient, String("https://") + region().loginHost + TOKEN_PATH);
    client->setTimeout(15000);
    client->addHeader("Content-Type", "application/x-www-form-urlencoded");
    client->addHeader("User-Agent", USER_AGENT_APP);
    logNetworkAndMemoryStats("before", "CareLink token");
    int responseCode = client->POST(body);
    logNetworkAndMemoryStats("after", "CareLink token");

    if (responseCode == HTTP_CODE_OK) {
        // The answer also has an ID token of about 1.3 KB, not needed.
        JsonDocument filter;
        filter["access_token"] = true;
        filter["refresh_token"] = true;
        filter["expires_in"] = true;
        JsonDocument doc;
        DeserializationError error =
            deserializeJson(doc, client->getStream(), DeserializationOption::Filter(filter));
        client->end();
        if (error || !doc["access_token"].is<const char*>()) {
            DEBUG_PRINTF("CareLink: unreadable token answer: %s", error.c_str());
            status = "token_failed";
            return false;
        }
        accessToken = doc["access_token"].as<String>();
        unsigned long long expiresIn = doc["expires_in"] | 3600;
        // Renewed 5 minutes early, so a request never goes out with a token about to expire.
        accessTokenExpires = time(NULL) + (expiresIn > 600 ? expiresIn - 300 : expiresIn / 2);
        if (doc["refresh_token"].is<const char*>()) {
            // Every refresh brings a new refresh token and ends the old one: keep it before anything
            // else can go wrong.
            refreshToken = doc["refresh_token"].as<String>();
            if (!ConfigStore::writeSecret(SECRET_REFRESH_TOKEN, refreshToken)) {
                DEBUG_PRINTLN("CareLink: the new refresh token could not be saved");
            }
        }
        DEBUG_PRINTF(
            "CareLink: %s, valid for %llu s", isRefresh ? "token refreshed" : "signed in", expiresIn);
        return true;
    }

    String answer = responseCode > 0 && client->getSize() < 2048 ? client->getString() : "";
    client->end();
    DEBUG_PRINTF("CareLink: token request failed with %d: %.200s", responseCode, answer.c_str());
    if (responseCode == 400 || responseCode == 401 || responseCode == 403) {
        // CareLink refused it: a refresh token that ended, most often because the same account
        // signed in somewhere else, or a code that was used or is too old. Only a new sign-in helps.
        JsonDocument doc;
        deserializeJson(doc, answer);
        String detail = doc["error_description"] | doc["error"] | "";
        if (isRefresh) {
            forgetSignIn(
                "CareLink ended the clock's sign-in" +
                (detail.length() ? " (" + detail + ")" : String("")) +
                ". This happens when the same account signs in somewhere else. Sign in again.");
        } else {
            status = refreshToken.length() > 0 ? status : "signin_required";
            setSignInError(
                "CareLink did not accept the sign-in" +
                (detail.length() ? " (" + detail + ")" : String("")) + ". Try again.");
        }
        return false;
    }
    // The network, or CareLink being down: the refresh token still works, try again later.
    status = "token_failed";
    if (!isRefresh) {
        setSignInError(
            "Could not reach CareLink to finish the sign-in (" + String(responseCode) + "). Try again.");
    }
    handleFailedAttempt();
    return false;
}

bool BGSourceMedtronic::getJson(const String& url, JsonDocument& doc, const char* what) {
    client->begin(*wifiSecureClient, url);
    client->setTimeout(15000);
    client->addHeader("Accept", "application/json");
    client->addHeader("User-Agent", USER_AGENT_APP);
    client->addHeader("Authorization", "Bearer " + accessToken);
    logNetworkAndMemoryStats("before", what);
    int responseCode = client->GET();
    logNetworkAndMemoryStats("after", what);
    if (responseCode != HTTP_CODE_OK) {
        DEBUG_PRINTF("CareLink: %s failed with %d", what, responseCode);
        client->end();
        if (responseCode == 401) {
            accessToken = "";
        }
        return false;
    }
    DeserializationError error = deserializeJson(doc, client->getStream());
    client->end();
    if (error) {
        DEBUG_PRINTF("CareLink: unreadable %s: %s", what, error.c_str());
        return false;
    }
    return true;
}

bool BGSourceMedtronic::loadAccount() {
    {
        JsonDocument me;
        if (!getJson(String(region().carelinkBase) + USER_PATH, me, "CareLink user")) {
            status = "account_failed";
            return false;
        }
        username = me["username"] | "";
        role = me["role"] | "";
    }
    patients.clear();
    patientUsername = "";
    if (role.startsWith("CARE_PARTNER")) {
        JsonDocument links;
        if (!getJson(String(region().carelinkBase) + PATIENTS_PATH, links, "CareLink patients")) {
            status = "account_failed";
            username = "";
            return false;
        }
        for (JsonObject link : links.as<JsonArray>()) {
            if (link["isDeleted"] | false) {
                continue;
            }
            Patient patient;
            patient.username = link["username"] | "";
            patient.name = String(link["firstName"] | "") + " " + String(link["lastName"] | "");
            patient.name.trim();
            if (patient.username.length() > 0) {
                patients.push_back(patient);
            }
        }
        for (const auto& patient : patients) {
            if (patient.username == SettingsManager.settings.carelink_patient_id) {
                patientUsername = patient.username;
            }
        }
        // An account that follows several patients waits for one to be chosen (tick).
        if (patientUsername.length() == 0 && patients.size() == 1) {
            patientUsername = patients.front().username;
        }
        if (patients.empty()) {
            status = "no_patients";
            setSignInError(
                "This CareLink account follows no one. The patient invites it as a care partner "
                "in their CareLink app.");
            username = "";
            updateAccountJson();
            return false;
        }
    }
    DEBUG_PRINTF("CareLink: account role %s, %u patients", role.c_str(), patients.size());
    updateAccountJson();
    return true;
}

void BGSourceMedtronic::updateAccountJson() {
    JsonDocument doc;
    doc["username"] = username;
    doc["role"] = role;
    doc["patientId"] = patientUsername;
    JsonArray list = doc["patients"].to<JsonArray>();
    for (const auto& patient : patients) {
        JsonObject entry = list.add<JsonObject>();
        entry["patientId"] = patient.username;
        entry["name"] = patient.name;
    }
    String json;
    serializeJson(doc, json);
    std::lock_guard<std::mutex> lock(signInMutex);
    accountJson = json;
}

bool BGSourceMedtronic::getDisplayMessage(JsonDocument& doc) {
    JsonDocument request;
    request["username"] = username;
    if (role.startsWith("CARE_PARTNER")) {
        request["role"] = "carepartner";
        request["patientId"] = patientUsername;
    } else {
        request["role"] = "patient";
    }
    String body;
    serializeJson(request, body);

    // About 45 KB, a day of readings and the pump's state, read as it arrives with only the fields
    // and readings used kept. HTTP/1.0, so the body is never chunked.
    client->useHTTP10(true);
    client->begin(*wifiSecureClient, String(region().cloudBase) + DATA_PATH);
    client->setTimeout(15000);
    client->addHeader("Accept", "application/json");
    client->addHeader("Content-Type", "application/json");
    client->addHeader("User-Agent", USER_AGENT_APP);
    client->addHeader("Authorization", "Bearer " + accessToken);
    logNetworkAndMemoryStats("before", "CareLink data");
    int responseCode = client->POST(body);
    logNetworkAndMemoryStats("after", "CareLink data");
    DeserializationError error = DeserializationError::Ok;
    if (responseCode == HTTP_CODE_OK) {
        JsonDocument filter;
        JsonObject data = filter["patientData"].to<JsonObject>();
        data["sgs"][0]["sg"] = true;
        data["sgs"][0]["timestamp"] = true;
        data["lastSGTrend"] = true;
        data["lastConduitDateTime"] = true;
        data["lastConduitUpdateServerDateTime"] = true;
        data["medicalDeviceTime"] = true;
        data["currentServerTime"] = true;
        // Only the last readings: a whole day of them took 30 KB.
        ReadingsTailStream readings(client->getStream(), READINGS_KEPT);
        error = deserializeJson(doc, readings, DeserializationOption::Filter(filter));
#ifdef DEBUG_MEMORY
        DEBUG_PRINTF(
            "[net] read CareLink data: lowest free heap while reading %u (TLS memory %u, after %u "
            "steps), free heap now %u",
            readings.lowestFreeHeap, readings.tlsAtLowest, readings.readAtLowest,
            heap_caps_get_free_size(MALLOC_CAP_8BIT));
#endif
    }
    client->end();
    client->useHTTP10(false);

    if (responseCode != HTTP_CODE_OK) {
        DEBUG_PRINTF("CareLink: data request failed with %d", responseCode);
        if (responseCode == 401) {
            accessToken = "";
        }
        status = "get_glucose_failed";
        handleFailedAttempt();
        return false;
    }
    if (error) {
        DEBUG_PRINTF("CareLink: unreadable data: %s", error.c_str());
        status = "get_glucose_failed";
        return false;
    }
    ServerManager.failedAttempts = 0;
    return true;
}

BG_TREND BGSourceMedtronic::parseTrend(const char* trend) const {
    // CareLink's arrows count by rate: one arrow from 1 mg/dl a minute, two from 2, three from 3, and
    // none below 1. The same rates as the 45-degree, single and double arrows of the other sources.
    if (trend == nullptr) {
        return BG_TREND::NONE;
    }
    String t = trend;
    if (t == "NONE") {
        return BG_TREND::FLAT;
    }
    if (t == "UP") {
        return BG_TREND::FORTY_FIVE_UP;
    }
    if (t == "UP_DOUBLE") {
        return BG_TREND::SINGLE_UP;
    }
    if (t == "UP_TRIPLE") {
        return BG_TREND::DOUBLE_UP;
    }
    if (t == "DOWN") {
        return BG_TREND::FORTY_FIVE_DOWN;
    }
    if (t == "DOWN_DOUBLE") {
        return BG_TREND::SINGLE_DOWN;
    }
    if (t == "DOWN_TRIPLE") {
        return BG_TREND::DOUBLE_DOWN;
    }
    return BG_TREND::NONE;
}

void BGSourceMedtronic::updateReadings(GlucoseReadings& readings) {
    unsigned long long now = time(NULL);
    if (readings.size() > 0 &&
        readings.back().epoch + READING_INTERVAL_SECONDS + UPLOAD_DELAY_SECONDS > now) {
        // The next reading is not due yet.
        return;
    }

    if (accessToken.length() == 0 || now >= accessTokenExpires) {
        if (!refreshAccessToken()) {
            return;
        }
    }
    if (username.length() == 0 && !loadAccount()) {
        return;
    }
    if (waitingForPatient()) {
        // tick() asks for one.
        return;
    }

    JsonDocument doc;
    if (!getDisplayMessage(doc)) {
        return;
    }
    JsonObject data = doc["patientData"];

    long long offset = 0;
    if (!CareLinkText::utcOffsetSeconds(
            data["lastConduitDateTime"] | "", data["lastConduitUpdateServerDateTime"] | 0LL, offset) &&
        !CareLinkText::roundedUtcOffset(
            ((data["medicalDeviceTime"] | 0LL) - (data["currentServerTime"] | 0LL)) / 1000, offset)) {
        DEBUG_PRINTLN("CareLink: the data has no time zone, no readings taken");
        status = "connected";
        firstConnectionSuccess = true;
        return;
    }

    std::list<GlucoseReading> newReadings;
    unsigned long long oldestKept = now > BG_BACKFILL_SECONDS ? now - BG_BACKFILL_SECONDS : 0;
    for (JsonObject sg : data["sgs"].as<JsonArray>()) {
        int value = sg["sg"] | 0;
        long long wallClock = CareLinkText::wallClockToEpoch(sg["timestamp"] | "");
        // A reading of 0, without a time, is a gap: no sensor, warm-up, or a calibration due.
        if (value <= 0 || wallClock == 0) {
            continue;
        }
        unsigned long long epoch = wallClock - offset;
        if (epoch < oldestKept || epoch > now + 60) {
            continue;
        }
        newReadings.push_back({value, BG_TREND::NONE, epoch});
    }
    // The trend is that of the newest reading.
    if (!newReadings.empty()) {
        newReadings.back().trend = parseTrend(data["lastSGTrend"] | "");
    }
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF(
        "CareLink: %u readings in the last 3 hours, zone offset %lld s, newest %s", newReadings.size(),
        offset, newReadings.empty() ? "none" : newReadings.back().toString().c_str());
#endif
    readings.addAll(newReadings);
    status = "connected";
    firstConnectionSuccess = true;
}
