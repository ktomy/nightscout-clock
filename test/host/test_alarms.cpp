// When the alarms sound, and what snoozes them.
#include "Firmware.h"
#include "managers/BGDisplayManager.h"

using namespace Firmware;

namespace {
const char* LOW = R"({"data_source": "api", "alarm_low_enabled": true, "alarm_low_value": 70,
    "alarm_low_snooze_interval": 30, "alarm_low_repeat_interval_seconds": 300)";

std::string settings(const std::string& more) { return LOW + more + "}"; }

void send(int sgv) {
    const std::string body = "[{\"dateString\": \"now\", \"sgv\": " + std::to_string(sgv) +
                             ", \"direction\": \"Flat\", \"date\": " + std::to_string(now() * 1000) +
                             "}]";
    CHECK_EQUAL(Host::post("/api/v1/entries", body).status, 200);
}

size_t sounds() { return Host::speaker.played.size(); }

// Sends the same reading every minute, so that it stays current.
void keepSending(int sgv, int minutes) {
    for (int i = 0; i < minutes; i++) {
        send(sgv);
        run(60000, 100);
    }
}
}  // namespace

TEST(alarmSoundsAndRepeats) {
    start(settings(""));
    run(1000);
    keepSending(120, 2);
    CHECK_EQUAL(sounds(), 0u);
    send(65);
    run(1000);
    CHECK_EQUAL(sounds(), 1u);
    CHECK_EQUAL(Host::speaker.played[0].size(), 5u);  // the low alarm's melody
    keepSending(65, 11);
    CHECK_EQUAL(sounds(), 3u);
}

TEST(alarmIsSnoozedByTheMiddleButton) {
    start(settings(""));
    send(65);
    run(1000);
    press(Button::SELECT);
    CHECK_CONTAINS(Host::consoleOutput, "Snoozing alarm");
    // The press went to the alarm, not to the brightness.
    CHECK(Host::get("/api/brightness").body == R"({"value": "auto_linear"})");
    keepSending(65, 29);
    CHECK_EQUAL(sounds(), 1u);
    keepSending(65, 3);
    CHECK_EQUAL(sounds(), 2u);
}

TEST(alarmStartsAfreshAfterANormalReading) {
    start(settings(""));
    send(65);
    run(1000);
    press(Button::SELECT);
    keepSending(120, 1);
    send(64);
    run(1000);
    CHECK_EQUAL(sounds(), 2u);
}

TEST(alarmsHaveTheirOwnRanges) {
    start(settings(
        R"(, "alarm_urgent_low_enabled": true, "alarm_urgent_low_value": 55,
            "alarm_high_enabled": true, "alarm_high_value": 280)"));
    run(1000);
    const std::pair<int, size_t> NOTES[] = {{55, 7}, {56, 5}, {69, 5}, {280, 3}, {400, 3}};
    for (const auto& [sgv, notes] : NOTES) {
        keepSending(120, 1);
        Host::speaker.played.clear();
        send(sgv);
        run(1000);
        CHECK_EQUAL(sounds(), 1u);
        CHECK_EQUAL(Host::speaker.played.at(0).size(), notes);
    }
    Host::speaker.played.clear();
    keepSending(70, 1);
    keepSending(279, 1);
    CHECK_EQUAL(sounds(), 0u);
}

TEST(alarmKeepsToItsAlertWindows) {
    // The test's day is a Thursday, day 4, and starts at 10:42 UTC.
    start(settings(
        R"(, "tz_libc": "UTC0", "alarm_low_alert_windows": [
            {"days": "4", "from": "11:00", "to": "12:00"}])"));
    keepSending(65, 10);
    CHECK_EQUAL(sounds(), 0u);
    keepSending(65, 10);
    CHECK(sounds() >= 1);
}

TEST(alarmIgnoresAnOldReading) {
    start(settings(""));
    send(120);
    run(1000);
    const std::string old =
        "[{\"dateString\": \"old\", \"sgv\": 65, \"direction\": \"Flat\", \"date\": " +
        std::to_string((now() - 25 * 60) * 1000) + "}]";
    CHECK_EQUAL(Host::web(HttpMethod::DELETE, "/api/v1/entries").status, 200);
    run(1000);
    CHECK_EQUAL(Host::post("/api/v1/entries", old).status, 200);
    run(1000);
    CHECK_EQUAL(sounds(), 0u);
}

TEST(alarmWithoutData) {
    start(
        R"({"data_source": "api", "alarm_no_data_enabled": true, "alarm_no_data_minutes": 20,
            "alarm_no_data_snooze_interval": 0, "alarm_no_data_repeat_interval_seconds": 600})");
    run(30 * 60000, 200);
    CHECK_EQUAL(sounds(), 0u);  // no reading yet since the start
    send(120);
    run(19 * 60000, 200);
    CHECK_EQUAL(sounds(), 0u);
    run(2 * 60000, 200);
    CHECK_EQUAL(sounds(), 1u);
    run(11 * 60000, 200);
    CHECK_EQUAL(sounds(), 2u);
    press(Button::SELECT);
    run(60 * 60000, 200);
    CHECK_EQUAL(sounds(), 2u);  // snoozed until a reading arrives
    send(120);
    run(21 * 60000, 200);
    CHECK_EQUAL(sounds(), 3u);
}

// The big-text faces leave their large font selected, which is too wide for the message.
TEST(snoozingIsConfirmedInTheSmallFont) {
    start(settings(R"(, "default_face": "big_text")"));
    send(65);
    run(1000);
    static std::string shown;
    Host::later(1000, [] { shown = Host::panel.toText(); });
    press(Button::SELECT);
    const char* const narrow =
        "................................\n"
        ".ccc.c..c..c...c..ccc.ccc.cc....\n"
        ".c...cc.c.c.c.c.c...c.c...c.c...\n"
        ".ccc.c.cc.c.c.c.c..c..ccc.c.c...\n"
        "...c.c..c.c.c.c.c.c...c...c.c...\n"
        ".ccc.c..c..c...c..ccc.ccc.cc....\n"
        "................................\n"
        "................................\n";
    const char* const wide =
        "....................................................\n"
        "....................................................\n"
        "....................................................\n"
        "....................................................\n"
        "......cccc.c...c..ccc...ccc..ccccc.cccc.cccc........\n"
        ".....c.....cc..c.c...c.c...c.....c.c....c...c.......\n"
        ".....c.....c.c.c.c...c.c...c....c..c....c...c.......\n"
        "......ccc..c.c.c.c...c.c...c...c...ccc..c...c.......\n"
        ".........c.c..cc.c...c.c...c..c....c....c...c.......\n"
        ".........c.c...c.c...c.c...c.c.....c....c...c.......\n"
        ".....cccc..c...c..ccc...ccc..ccccc.cccc.cccc........\n"
        "....................................................\n"
        "....................................................\n"
        "....................................................\n"
        "....................................................\n"
        "....................................................\n";
    CHECK_EQUAL(shown, MATRIX_WIDTH == 32 ? narrow : wide);
}

TEST(alarmInIntensiveModeSoundsAllTheTime) {
    start(settings(R"(, "alarm_intensive_mode": true)"));
    send(65);
    run(30000);
    CHECK(sounds() >= 9);
    CHECK(sounds() <= 16);
}

TEST(alarmInMmolFollowsTheShownValue) {
    start(settings(R"(, "units": "mmol", "alarm_high_enabled": true, "alarm_high_value": 180)"));
    // Both show 10.0.
    send(181);
    run(1000);
    CHECK_EQUAL(sounds(), 1u);
    keepSending(120, 1);
    send(180);
    run(1000);
    CHECK_EQUAL(sounds(), 2u);
    keepSending(178, 1);
    CHECK_EQUAL(sounds(), 2u);
}
