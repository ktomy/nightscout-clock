// The functions the settings page calls. They drive the firmware's own managers the way App::setup() and
// App::loop() do on a connected clock.
#include <ArduinoJson.h>
#include <emscripten.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "managers/BGAlarmManager.h"
#include "managers/BGDisplayManager.h"
#include "managers/DisplayManager.h"
#include "managers/PeripheryManager.h"
#include "managers/SettingsManager.h"
#include "globals.h"
#include "platform.h"
#include "platform/ConfigStore.h"
#include "readings.h"

static const double CLICK_MS = 60;

// The room at `lux` for the light sensor: a GL5516 photocell on the supply side of a 10 kOhm resistor.
// The firmware averages the sensor, so it reads for 130 s.
static void setRoomLight(double lux) {
    double photocellOhms = std::pow(29634400.0 / std::max(lux, 0.001), 1.0 / 1.6689);
    Preview::setLightFraction(1.0 / (photocellOhms / 10000.0 + 1.0));
    for (int i = 0; i < 1300; i++) {
        Preview::advanceMillis(100);
        PeripheryManager.tick();
    }
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void emu_set_clock(double epoch, int tzOffsetSeconds) {
    Preview::setClock(epoch, tzOffsetSeconds);
}

// setup() without the splash, WiFi and data source. Returns 0 when the config can't be loaded.
EMSCRIPTEN_KEEPALIVE int emu_boot(const char* configJson, double lux) {
    ConfigStore::write(configJson);
    DisplayManager.setup();
    SettingsManager.setup();
    if (!SettingsManager.loadSettingsFromFile()) {
        return 0;
    }
    DisplayManager.applySettings();
    PeripheryManager.setup();
    bgDisplayManager.setup();
    bgAlarmManager.setup();
    setRoomLight(lux);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void emu_set_lux(double lux) { setRoomLight(lux); }

// Readings as JSON [[sgv, trend, epoch], ...], oldest first, shown as a data source's new data.
EMSCRIPTEN_KEEPALIVE void emu_show_readings(const char* json) {
    JsonDocument doc;
    deserializeJson(doc, json);
    previewReadings.clear();
    for (JsonArray row : doc.as<JsonArray>()) {
        GlucoseReading reading;
        reading.sgv = row[0].as<int>();
        reading.trend = static_cast<BG_TREND>(row[1].as<int>());
        reading.epoch = row[2].as<unsigned long long>();
        previewReadings.add(reading);
    }
    bgDisplayManager.showData(previewReadings);
}

// One pass of loop() after `elapsedMs`.
EMSCRIPTEN_KEEPALIVE void emu_loop(double elapsedMs) {
    Preview::advanceMillis(elapsedMs);
    bgDisplayManager.tick();
    bgAlarmManager.tick();
    DisplayManager.tick();
    PeripheryManager.tick();
    Preview::moveMelodyOn();
}

// A click that ends now: 0 left, 1 select, 2 right.
EMSCRIPTEN_KEEPALIVE void emu_button(int id) {
    const Button button = static_cast<Button>(id);
    Preview::advanceMillis(-CLICK_MS);
    Preview::setButton(button, true);
    PeripheryManager.tick();
    Preview::advanceMillis(CLICK_MS);
    Preview::setButton(button, false);
    PeripheryManager.tick();
}

EMSCRIPTEN_KEEPALIVE const char* emu_get_face() {
    static std::string id;
    id = bgDisplayManager.getCurrentFaceId();
    return id.c_str();
}
EMSCRIPTEN_KEEPALIVE void emu_set_face(const char* id) { bgDisplayManager.setFace(id); }
// The IDs of the faces this firmware has, as a JSON array in registration order.
EMSCRIPTEN_KEEPALIVE const char* emu_face_ids() {
    static std::string json;
    JsonDocument doc;
    for (const auto& face : bgDisplayManager.getFaces()) {
        doc.add(face.id);
    }
    json.clear();
    serializeJson(doc, json);
    return json.c_str();
}

// Index of panel pixel (x, y) in the frames below.
EMSCRIPTEN_KEEPALIVE int emu_xy(int x, int y) { return y * MATRIX_WIDTH + x; }

// The frame after the gamma tables and before brightness, RGB bytes.
EMSCRIPTEN_KEEPALIVE const uint8_t* emu_frame() {
    return reinterpret_cast<const uint8_t*>(DisplayManager.getFrame());
}

// The last frame sent to the LEDs, RGB bytes.
EMSCRIPTEN_KEEPALIVE const uint8_t* emu_wire() { return Preview::shownFrame(); }

EMSCRIPTEN_KEEPALIVE int emu_brightness() { return DisplayManager.getLedBrightness(); }
EMSCRIPTEN_KEEPALIVE int emu_display_on() { return MATRIX_OFF ? 0 : 1; }

// Buzzer changes since the last call: JSON [[millis, hz], ...], 0 hz is silence.
EMSCRIPTEN_KEEPALIVE const char* emu_drain_tones() {
    static std::string json;
    json = Preview::drainTones();
    return json.c_str();
}
}
