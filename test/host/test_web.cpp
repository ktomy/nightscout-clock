// The web server's routes that belong to no data source.
#include "Firmware.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/DisplayManager.h"
#include "managers/SettingsManager.h"

using namespace Firmware;

namespace {
const char* OPEN = R"({"data_source": "api", "brightness_mode": "manual", "brightness_level": 5})";
const char* LOCKED = R"({"data_source": "api", "web_auth_enable": true, "web_auth_password": "open"})";
}  // namespace

TEST(webServesTheSettingsPage) {
    start(OPEN);
    const Host::WebAnswer page = Host::get("/");
    CHECK_EQUAL(page.status, 200);
    CHECK_EQUAL(page.type, "text/html");
    CHECK_EQUAL(page.body, "the settings page");
    CHECK_EQUAL(page.headers.at("Content-Encoding"), "gzip");
    CHECK_EQUAL(page.headers.at("Cache-Control"), "no-cache");
    CHECK_EQUAL(page.headers.at("Access-Control-Allow-Origin"), "*");
    const Host::WebAnswer again = Host::get("/", {{"If-None-Match", page.headers.at("ETag")}});
    CHECK_EQUAL(again.status, 304);
    CHECK(again.body.empty());
    CHECK_EQUAL(Host::get("/tzdata.json").type, "application/json");
    CHECK_EQUAL(Host::get("/hotspot-detect.html").headers.count("Content-Encoding"), 0u);
    CHECK_EQUAL(Host::get("/version.txt").body, VERSION);
}

TEST(webAnswersOtherPaths) {
    start(OPEN);
    CHECK_EQUAL(Host::get("/nothing").status, 404);
    CHECK_EQUAL(Host::web(HttpMethod::OPTIONS, "/api/status").status, 200);
    CHECK_EQUAL(Host::get("/generate_204").headers.at("Location"), "/");
}

TEST(webPasswordProtectsTheRoutes) {
    start(LOCKED);
    CHECK_EQUAL(
        Host::get("/api/auth/status").body,
        R"({"enabled": true, "authenticated": false, "hasPassword": true})");
    for (const char* path :
         {"/config.json", "/api/faces", "/api/brightness", "/api/wifi/scan", "/api/logs",
          "/api/update/status", "/api/update/previous"}) {
        CHECK_EQUAL(Host::get(path).status, 401);
    }
    for (const char* path :
         {"/api/save", "/api/alarm", "/api/displaypower", "/api/face", "/api/brightness"}) {
        CHECK_EQUAL(Host::post(path, "{}").status, 401);
    }
    for (const char* path :
         {"/api/reset", "/api/factory-reset", "/api/auth/logout", "/api/face/next", "/api/face/prev",
          "/api/brightness/next", "/api/brightness/prev", "/api/update/start", "/api/update/previous"}) {
        CHECK_EQUAL(Host::post(path, "").status, 401);
    }
    CHECK_EQUAL(Host::get("/api/status").status, 200);
    CHECK_EQUAL(Host::get("/").status, 200);
}

TEST(webLoginLastsTenMinutes) {
    start(LOCKED);
    CHECK_EQUAL(Host::post("/api/auth/login", R"({"password": "wrong"})").status, 401);
    CHECK_EQUAL(Host::post("/api/auth/login", "[]").status, 400);
    const Host::WebAnswer login = Host::post("/api/auth/login", R"({"password": "open"})");
    CHECK_EQUAL(login.status, 200);
    const std::string setCookie = login.headers.at("Set-Cookie");
    CHECK_CONTAINS(setCookie, "; Max-Age=600; Path=/; SameSite=Strict; HttpOnly");
    const std::string cookie = "other=1; " + setCookie.substr(0, setCookie.find(';'));
    CHECK_EQUAL(cookie.size(), std::string("other=1; auth_token=").size() + 32);

    CHECK_EQUAL(Host::get("/config.json", {{"Cookie", cookie}}).status, 200);
    CHECK_EQUAL(Host::get("/config.json", {{"Cookie", "auth_token="}}).status, 401);
    Host::advance(11 * 60000);
    CHECK_EQUAL(Host::get("/config.json", {{"Cookie", cookie}}).status, 401);
}

TEST(webLogoutEndsTheLogin) {
    start(LOCKED);
    const std::string setCookie =
        Host::post("/api/auth/login", R"({"password": "open"})").headers.at("Set-Cookie");
    const std::string cookie = setCookie.substr(0, setCookie.find(';'));
    CHECK_EQUAL(Host::post("/api/auth/logout", "", {{"Cookie", cookie}}).status, 200);
    CHECK_EQUAL(Host::get("/config.json", {{"Cookie", cookie}}).status, 401);
}

TEST(webWithoutPasswordNeedsNoLogin) {
    start(OPEN);
    CHECK_EQUAL(Host::post("/api/auth/login", R"({"password": "x"})").body, R"({"status": "disabled"})");
    CHECK_EQUAL(Host::post("/api/auth/logout", "").body, R"({"status": "disabled"})");
}

TEST(webSavesTheSettings) {
    start(OPEN);
    JsonDocument doc;
    deserializeJson(doc, Host::get("/config.json").body);
    CHECK_EQUAL(doc["ssid"].as<std::string>(), "home");
    CHECK_EQUAL(doc["high_mgdl"].as<int>(), 180);  // from the factory settings
    doc["high_mgdl"] = 170;
    std::string body;
    serializeJson(doc, body);
    CHECK_EQUAL(Host::post("/api/save", body).body, R"({"status": "ok"})");
    CHECK_CONTAINS(Host::storage.saved, "\"high_mgdl\":170");

    Host::storage.writeFails = true;
    CHECK_CONTAINS(Host::post("/api/save", body).body, "Settings save error");
    Host::storage.readFails = true;
    CHECK_EQUAL(Host::get("/config.json").status, 500);
}

TEST(webRestartsTheClock) {
    start(OPEN);
    CHECK_RESTARTS(Host::post("/api/reset", ""));
}

TEST(webResetsToTheFactorySettings) {
    start(LOCKED);
    const std::string setCookie =
        Host::post("/api/auth/login", R"({"password": "open"})").headers.at("Set-Cookie");
    Host::storage.secrets["key"] = "value";
    CHECK_RESTARTS(
        Host::post("/api/factory-reset", "", {{"Cookie", setCookie.substr(0, setCookie.find(';'))}}));
    CHECK(Host::storage.saved.find("home") == std::string::npos);
    CHECK(Host::storage.secrets.empty());
}

TEST(webSwitchesTheDisplay) {
    start(OPEN);
    run(1000);
    CHECK_EQUAL(Host::post("/api/displaypower", R"({"power": "off"})").status, 200);
    CHECK_EQUAL(Host::panel.brightness, 0);
    CHECK_EQUAL(Host::get("/api/brightness").body, R"({"value": "off"})");
    CHECK_EQUAL(Host::post("/api/displaypower", R"({"power": "on"})").status, 200);
    run(200);
    CHECK(Host::panel.brightness > 0);
    CHECK_EQUAL(Host::post("/api/displaypower", R"({"power": "dim"})").status, 400);
    CHECK_EQUAL(Host::post("/api/displaypower", R"({"power": 1})").status, 400);
    CHECK_EQUAL(Host::post("/api/displaypower", "[]").status, 400);
}

TEST(webChangesTheFace) {
    start(OPEN);
    run(500);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "big_text");
    Host::post("/api/face/next", "");
    run(100);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "value_and_diff");
    // Also with a JSON body, which must not end up at /api/face.
    CHECK_EQUAL(Host::post("/api/face/prev", "{}").status, 200);
    run(100);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "big_text");
    CHECK_EQUAL(
        Host::post("/api/face", R"({"face": "dragon"})").body, R"({"status": "ok", "face": "dragon"})");
    run(100);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "dragon");
    CHECK_EQUAL(Host::post("/api/face", R"({"face": "none"})").status, 400);
    CHECK_EQUAL(Host::post("/api/face", R"({"face": 3})").status, 400);
    CHECK_CONTAINS(Host::get("/api/faces").body, R"({"id":"big_text","name":"Big text","active":true})");
}

TEST(webChangesTheBrightness) {
    start(OPEN);
    run(500);
    for (const char* value : {"red", "min", "50", "auto_linear", "auto_dimmed", "off"}) {
        CHECK_EQUAL(
            Host::post("/api/brightness", std::string("{\"value\": \"") + value + "\"}").status, 200);
        run(3000);
        CHECK_EQUAL(Host::get("/api/brightness").body, std::string("{\"value\": \"") + value + "\"}");
    }
    CHECK_EQUAL(Host::post("/api/brightness", R"({"value": "55"})").status, 400);
    Host::post("/api/brightness", R"({"value": "50"})");
    run(3000);
    Host::post("/api/brightness/next", "");
    run(3000);
    CHECK_EQUAL(Host::get("/api/brightness").body, R"({"value": "60"})");
    Host::post("/api/brightness/prev", "");
    Host::post("/api/brightness/prev", "");
    run(3000);
    CHECK_EQUAL(Host::get("/api/brightness").body, R"({"value": "40"})");
}

TEST(webPlaysAnAlarmSound) {
    start(OPEN);
    CHECK_EQUAL(Host::post("/api/alarm", R"({"rtttl": " x:d=4,o=5,b=120:c,p "})").status, 200);
    CHECK_EQUAL(Host::speaker.played.size(), 1u);
    CHECK_EQUAL(Host::speaker.played[0].size(), 2u);
    CHECK_EQUAL(Host::post("/api/alarm", R"({"rtttl": "no melody"})").status, 400);
    CHECK_EQUAL(Host::post("/api/alarm", R"({"sound": "x"})").status, 400);
    CHECK_EQUAL(Host::post("/api/alarm", "[]").status, 400);
}

TEST(webScansForNetworks) {
    start(OPEN);
    Host::wifi.around.push_back({"cafe", "", -80, 2});
    Host::wifi.around.push_back({"", "", -60, 3});
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 202);
    Host::advance(1000);
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 202);
    Host::advance(2000);
    CHECK_EQUAL(
        Host::get("/api/wifi/scan").body,
        R"([{"ssid":"home","rssi":-55,"open":false},{"ssid":"cafe","rssi":-80,"open":true}])");
    // Sent once; the next question scans again.
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 202);
    Host::advance(60000);
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 202);
    Host::advance(3000);
    Host::wifi.scanFails = true;
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 200);
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 503);
}

TEST(webShowsTheLog) {
    start(OPEN);
    CHECK_CONTAINS(Host::get("/api/logs").body, "Nightscout clock " VERSION "\n");
    CHECK_CONTAINS(Host::get("/api/logs").body, "restarted by the tests");
}
