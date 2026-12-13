// The buttons, the light sensor and the battery.
#include "Firmware.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"

using namespace Firmware;

namespace {
const char* MANUAL = R"({"data_source": "api", "brightness_mode": "manual", "brightness_level": 5,
    "alarm_low_enabled": false})";
std::string brightness() {
    const std::string body = Host::get("/api/brightness").body;
    return body.substr(11, body.size() - 13);
}
}  // namespace

TEST(sideButtonsChangeTheFace) {
    start(MANUAL);
    run(500);
    press(Button::RIGHT);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "value_and_diff");
    press(Button::LEFT);
    press(Button::LEFT);
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "unicorn");
    // Several presses in a row each count.
    for (int i = 0; i < 4; i++) {
        press(Button::RIGHT, 60);
    }
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "unicorn");
}

TEST(sideButtonsHeldChangeTheBrightness) {
    start(MANUAL);
    run(500);
    press(Button::RIGHT, 1100);
    CHECK_EQUAL(brightness(), "60");
    press(Button::LEFT, 10000);
    CHECK_EQUAL(brightness(), "min");
    press(Button::RIGHT, 10000);
    CHECK_EQUAL(brightness(), "100");
    CHECK_EQUAL(bgDisplayManager.getCurrentFaceId(), "big_text");
}

TEST(middleButtonGoesThroughTheBrightness) {
    start(MANUAL);
    run(500);
    for (const char* next :
         {"50", "60", "70", "80", "90", "100", "auto_linear", "auto_dimmed", "off", "red", "min",
          "10"}) {
        press(Button::SELECT);
        CHECK_EQUAL(brightness(), next);
        run(3000);
    }
    press(Button::SELECT, 1500);
    CHECK_EQUAL(brightness(), "40");  // as in the settings
    CHECK_EQUAL(Host::storage.writes, 0);
}

TEST(lightSetsTheBrightness) {
    start(R"({"data_source": "api", "brightness_mode": "auto_linear"})");
    Host::sensors.light = 0;
    run(110000);
    const int dark = Host::panel.brightness;
    Host::sensors.light = 1023;
    run(5000);
    const int soon = Host::panel.brightness;
    run(110000);
    const int bright = Host::panel.brightness;
    CHECK_EQUAL(dark, static_cast<int>(MIN_BRIGHTNESS));
    CHECK(soon > dark && soon < bright);  // it follows the average
    CHECK(bright >= MAX_BRIGHTNESS - 2);
}

TEST(dimmedBrightnessFollowsTheLight) {
    start(R"({"data_source": "api", "brightness_mode": "auto_dimmed"})");
    int last = 0;
    for (const uint16_t light : {10, 300, 700, 900, 1000}) {
        Host::sensors.light = light;
        run(10000);
        CHECK(Host::panel.brightness >= last);
        last = Host::panel.brightness;
    }
    CHECK(last > MAX_BRIGHTNESS / 2);
}

TEST(clockWorksWithoutItsSensors) {
    Host::sensors.works = false;
    start(R"({"data_source": "api"})");
    run(20000);
    CHECK(Host::panel.litPixels() > 0);
}

TEST(lowBatteryBeeps) {
    start(R"({"data_source": "api", "low_battery_alert_enable": true})");
    run(20000);
    CHECK_EQUAL(Host::speaker.played.size(), 0u);
    Host::sensors.batteryPercent = 5;
    run(30000);
    CHECK(Host::speaker.played.size() >= 1);
    CHECK_EQUAL(Host::speaker.played.at(0).size(), 1u);
}
