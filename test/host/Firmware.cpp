#include "Firmware.h"

#include "App.h"
#include "managers/BGSourceManager.h"
#include "settings/SettingsOverlay.h"

void Firmware::save(const std::string& settings) {
    Host::wifi.around = {{"home", "secret"}};
    JsonDocument doc;
    deserializeJson(
        doc, R"({"config_version": 99, "ssid": "home", "password": "secret", "units": "mgdl"})");
    JsonDocument changes;
    if (deserializeJson(changes, settings) != DeserializationError::Ok) {
        throw std::runtime_error("the test's settings are not JSON: " + settings);
    }
    for (JsonPair pair : changes.as<JsonObject>()) {
        doc[pair.key()] = pair.value();
    }
    serializeJson(doc, Host::storage.saved);
}

void Firmware::start(const std::string& settings) {
    save(settings);
    App::setup();
}

void Firmware::run(uint32_t ms, uint32_t stepMs) {
    const uint64_t end = Host::hostClock.ms + ms;
    while (Host::hostClock.ms < end) {
        App::loop();
        Host::advance(stepMs);
    }
}

bool Firmware::runUntil(uint32_t ms, bool (*condition)()) {
    const uint64_t end = Host::hostClock.ms + ms;
    while (!condition()) {
        if (Host::hostClock.ms >= end) {
            return false;
        }
        App::loop();
        Host::advance(50);
    }
    return true;
}

void Firmware::press(Button button, uint32_t ms) {
    Host::buttonDown[static_cast<int>(button)] = true;
    run(ms, 10);
    Host::buttonDown[static_cast<int>(button)] = false;
    run(20, 10);
}

long long Firmware::now() { return static_cast<long long>(Host::hostClock.utcMs / 1000); }

std::string Firmware::status() { return bgSourceManager.getSourceStatus(); }

std::string Firmware::newest() {
    const GlucoseReadings& readings = bgSourceManager.getGlucoseData();
    return readings.empty()
               ? "none"
               : std::to_string(readings.back().sgv) + " " + toString(readings.back().trend);
}

size_t Firmware::readingsCount() { return bgSourceManager.getGlucoseData().size(); }

std::string Firmware::nightscoutEntry(int sgv, const char* direction, long long age) {
    return "{\"sgv\":" + std::to_string(sgv) + ",\"direction\":\"" + direction +
           "\",\"date\":" + std::to_string((now() - age) * 1000) + "}";
}

Host::HttpAnswer Firmware::json(const std::string& body, int status) {
    Host::HttpAnswer answer;
    answer.status = status;
    answer.body = body;
    return answer;
}
