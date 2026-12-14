// Starts the whole firmware and runs its main loop.

#include "App.h"
#include "Host.h"
#include "Test.h"

namespace {
const char* HOME_SETTINGS =
    R"({"ssid": "home", "password": "secret", "data_source": "nightscout",
        "nightscout_url": "https://ns.example/", "units": "mgdl"})";

// One reading, as old as the request.
Host::HttpAnswer nightscout(const Host::HttpCall&) {
    return {
        200,
        R"([{"sgv": 123, "trend": 4, "date": )" + std::to_string(Host::hostClock.utcMs - 1000) + "}]",
        {},
        false};
}

void runFor(uint32_t ms) {
    for (uint32_t passed = 0; passed < ms; passed += 20) {
        App::loop();
        Host::advance(20);
    }
}
}  // namespace

TEST(showsTheReadingsOfTheDataSource) {
    Host::wifi.around = {{"home", "secret"}};
    Host::storage.saved = HOME_SETTINGS;
    Host::internet.answer = nightscout;
    App::setup();
    runFor(5000);

    const Host::WebAnswer status = Host::get("/api/status");
    CHECK_EQUAL(status.status, 200);
    CHECK_CONTAINS(status.body, "\"bgSource\": \"NIGHTSCOUT\", \"bgSourceStatus\": \"connected\"");
    CHECK_CONTAINS(status.body, "\"sgv\": 123, \"hasRecentData\": true");
    CHECK(Host::panel.litPixels() > 0);
}

TEST(opensTheSetupNetworkWhenItCannotJoinOne) {
    App::setup();
    runFor(1000);
    CHECK(Host::wifi.setupNetwork);
    CHECK_CONTAINS(Host::get("/api/status").body, "\"isInAPMode\": true");
    CHECK_EQUAL(Host::get("/generate_204").status, 302);
}

TEST(aShortPressAtTheStartKeepsTheSettings) {
    Host::storage.saved = HOME_SETTINGS;
    bool& select = Host::buttonDown[static_cast<int>(Button::SELECT)];
    select = true;
    Host::later(500, [&select] { select = false; });
    App::setup();
    CHECK_CONTAINS(Host::storage.saved, "ns.example");
}

TEST(holdingTheMiddleButtonAtTheStartResetsTheSettings) {
    Host::storage.saved = HOME_SETTINGS;
    Host::storage.secrets["token"] = "kept";
    Host::buttonDown[static_cast<int>(Button::SELECT)] = true;
    CHECK_RESTARTS(App::setup());
    CHECK(Host::storage.saved.find("ns.example") == std::string::npos);
    CHECK(Host::storage.secrets.empty());
}
