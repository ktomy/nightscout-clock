#include "Firmware.h"
#include "managers/BGDisplayManager.h"

using namespace Firmware;

namespace {
std::string entry(int sgv, const char* more) {
    return "[{\"dateString\": \"now\", \"sgv\": " + std::to_string(sgv) +
           ", \"date\": " + std::to_string((now() - 10) * 1000) + more + "}]";
}
}  // namespace

TEST(apiSourceTakesReadings) {
    start(R"({"data_source": "api"})");
    run(1000);
    CHECK_EQUAL(
        Host::post("/api/v1/entries", entry(140, ", \"direction\": \"SingleDown\"")).status, 200);
    run(1000);
    CHECK_EQUAL(newest(), "140 SINGLE_DOWN");
    CHECK_CONTAINS(Host::get("/api/status").body, "\"sgv\": 140, \"hasRecentData\": true");
    CHECK(Host::internet.calls.empty());
    run(20000);
    CHECK_EQUAL(Host::post("/api/v1/entries", entry(141, ", \"trend\": 4")).status, 200);
    run(1000);
    CHECK_EQUAL(newest(), "141 FLAT");
    CHECK_EQUAL(Host::web(HttpMethod::DELETE, "/api/v1/entries").status, 200);
    run(1000);
    CHECK_EQUAL(newest(), "none");
}

TEST(apiSourceRefusesWhatIsNoReading) {
    start(R"({"data_source": "api"})");
    CHECK_EQUAL(Host::post("/api/v1/entries", "{}").status, 400);
    CHECK_EQUAL(Host::post("/api/v1/entries", "[1]").status, 400);
    CHECK_EQUAL(Host::post("/api/v1/entries", "[{\"sgv\": 100}]").status, 400);
    CHECK_EQUAL(Host::post("/api/v1/entries", "[{").status, 400);
    CHECK_EQUAL(readingsCount(), 0u);
}

TEST(apiSourceNeedsThePasswordWhenThereIsOne) {
    start(R"({"data_source": "api", "web_auth_enable": true, "web_auth_password": "open"})");
    CHECK_EQUAL(Host::post("/api/v1/entries", entry(140, "")).status, 401);
    CHECK_EQUAL(Host::web(HttpMethod::DELETE, "/api/v1/entries").status, 401);
}

TEST(withoutADataSourceTheClockAsksForOne) {
    start(R"({"data_source": ""})");
    run(5000);
    CHECK_CONTAINS(Host::get("/api/status").body, "\"bgSource\": \"NO_SOURCE\"");
    CHECK_CONTAINS(
        Host::consoleOutput, "Nightscout clock is not configured, please go to http://192.168.1.50/");
}

TEST(apiSourceTakesReadingsInTheMainLoop) {
    start(R"({"data_source": "api"})");
    run(1000);
    CHECK(bgDisplayManager.getLastDisplayedGlucoseReading() == nullptr);
    Host::post("/api/v1/entries", entry(140, ""));
    Host::web(HttpMethod::DELETE, "/api/v1/entries");
    Host::post("/api/v1/entries", entry(150, ""));
    // The web server has a task of its own, so nothing has changed under the main loop's hands yet.
    CHECK_EQUAL(readingsCount(), 0u);
    run(100);
    CHECK_EQUAL(readingsCount(), 1u);
    CHECK_EQUAL(bgDisplayManager.getLastDisplayedGlucoseReading()->sgv, 150);
}
