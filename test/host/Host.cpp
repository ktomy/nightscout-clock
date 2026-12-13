#include "Host.h"

#include <stdlib.h>
#include <time.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "platform/ConfigStore.h"
#include "platform/Console.h"
#include "platform/EmbeddedFiles.h"
#include "platform/LedPanel.h"
#include "platform/Memory.h"
#include "platform/Sensors.h"
#include "platform/Speaker.h"
#include "platform/System.h"
#include "settings/SettingsOverlay.h"

namespace Host {
Clock hostClock;
std::string consoleOutput;
std::deque<uint8_t> consoleInput;
Panel panel;
bool buttonDown[3] = {};
int knobSteps = 0;
SensorValues sensors;
SpeakerState speaker;
Storage storage;
Slots slots;
}  // namespace Host

using namespace Host;

static void (*beforeRestartCallback)() = nullptr;
static std::multimap<uint64_t, std::function<void()>> planned;

void Host::advance(uint32_t ms) {
    hostClock.ms += ms;
    if (!hostClock.frozen) {
        hostClock.utcMs += ms;
    }
    while (!planned.empty() && planned.begin()->first <= hostClock.ms) {
        const std::function<void()> action = planned.begin()->second;
        planned.erase(planned.begin());
        action();
    }
    if (slots.restartAt != 0 && hostClock.ms >= slots.restartAt) {
        System::restart();
    }
}

void Host::later(uint32_t ms, std::function<void()> action) {
    planned.emplace(hostClock.ms + ms, std::move(action));
}

void Host::setTime(time_t utc) {
    hostClock.utcMs = utc * 1000ULL;
    hostClock.known = true;
}

uint32_t System::millis() { return static_cast<uint32_t>(hostClock.ms); }
uint64_t System::uptimeSeconds() { return hostClock.ms / 1000; }
void System::delay(uint32_t ms) { advance(ms); }
time_t System::now() {
    return static_cast<time_t>(hostClock.known ? hostClock.utcMs / 1000 : hostClock.ms / 1000);
}
tm System::localTime(time_t time) {
    tm result;
    localtime_r(&time, &result);
    return result;
}
void System::setTimezone(const char* posixTimezone) {
    setenv("TZ", posixTimezone, 1);
    tzset();
}
void System::startTimeSync(const char*) {
    hostClock.timeSyncs++;
    setTimezone("UTC0");
    hostClock.known = hostClock.known || hostClock.timeServerAnswers;
}
void System::restart() {
    slots.restartAt = 0;
    if (beforeRestartCallback != nullptr) {
        beforeRestartCallback();
    }
    throw Restarted{};
}
const char* System::startReason() { return "the tests"; }
void System::fillRandom(uint8_t* data, size_t size) {
    static std::mt19937 random(1);
    for (size_t i = 0; i < size; i++) {
        data[i] = static_cast<uint8_t>(random());
    }
}

void Console::write(const char* text, size_t length) { consoleOutput.append(text, length); }
int Console::read() {
    if (consoleInput.empty()) {
        return -1;
    }
    const uint8_t next = consoleInput.front();
    consoleInput.pop_front();
    return next;
}

void LedPanel::setup() {}
void LedPanel::show(const Rgb (&frame)[MATRIX_WIDTH * MATRIX_HEIGHT], uint8_t brightness) {
    std::copy(std::begin(frame), std::end(frame), panel.frame);
    panel.brightness = brightness;
    panel.shows++;
    advance(panel.showMs);
}

int Panel::litPixels() const {
    return static_cast<int>(std::count_if(std::begin(frame), std::end(frame), [](const Rgb& pixel) {
        return pixel.r != 0 || pixel.g != 0 || pixel.b != 0;
    }));
}

// Each byte reaches the LEDs scaled by the brightness, as FastLED does it on the clock.
std::vector<uint8_t> Panel::light() const {
    std::vector<uint8_t> bytes;
    for (const Rgb& pixel : frame) {
        for (const uint8_t value : {pixel.r, pixel.g, pixel.b}) {
            bytes.push_back(brightness == 0 ? 0 : static_cast<uint8_t>((value * (1 + brightness)) >> 8));
        }
    }
    return bytes;
}

std::string Panel::toText() const {
    std::string text;
    for (int y = 0; y < MATRIX_HEIGHT; y++) {
        for (int x = 0; x < MATRIX_WIDTH; x++) {
            const Rgb pixel = at(x, y);
            const int half = std::max({pixel.r, pixel.g, pixel.b}) / 2;
            const int color =
                (pixel.r > half ? 1 : 0) | (pixel.g > half ? 2 : 0) | (pixel.b > half ? 4 : 0);
            text += ".rgybmcw"[color];
        }
        text += '\n';
    }
    return text;
}

void Buttons::setup() {}
bool Buttons::isDown(Button button) { return buttonDown[static_cast<int>(button)]; }
int Buttons::takeKnobSteps() { return std::exchange(knobSteps, 0); }

void Sensors::setup() {}
bool Sensors::readBattery(uint8_t& percent, uint16_t& raw) {
    if (!sensors.works) {
        return false;
    }
    percent = sensors.batteryPercent;
    raw = static_cast<uint16_t>(475 + sensors.batteryPercent * 19 / 10);
    return true;
}
bool Sensors::hasLightSensor() { return sensors.hasLight; }
bool Sensors::readLight(uint16_t& raw) {
    if (!sensors.works || !sensors.hasLight) {
        return false;
    }
    raw = sensors.light;
    return true;
}
bool Sensors::readClimate(float& temperature, float& humidity) {
    if (!sensors.works) {
        return false;
    }
    temperature = sensors.temperature;
    humidity = sensors.humidity;
    return true;
}

void Speaker::setup() {}
void Speaker::play(const Melody& melody) { speaker.played.push_back(melody); }
bool Speaker::isPlaying() { return speaker.busy; }

void ConfigStore::setup() {}
ConfigStore::ReadResult ConfigStore::read(std::string& json) {
    if (storage.readFails) {
        return ReadResult::FAILED;
    }
    json = storage.saved;
    return json.empty() ? ReadResult::NOTHING_SAVED : ReadResult::OK;
}
bool ConfigStore::write(const std::string& json) {
    if (storage.writeFails) {
        return false;
    }
    storage.saved = json;
    storage.writes++;
    return true;
}
std::string ConfigStore::readSecret(const char* key) { return storage.secrets[key]; }
bool ConfigStore::writeSecret(const char* key, const std::string& value) {
    storage.secrets[key] = value;
    return true;
}
void ConfigStore::eraseSecrets() { storage.secrets.clear(); }
void ConfigStore::loadFactorySettings(JsonDocument& doc) {
    std::ifstream file(PROJECT_DIR "/data/config_initial.json");
    if (deserializeJson(doc, file) != DeserializationError::Ok) {
        throw std::runtime_error("data/config_initial.json is not JSON");
    }
    if (!storage.factoryChanges.empty()) {
        JsonDocument changes;
        deserializeJson(changes, storage.factoryChanges);
        overlaySettings(doc.as<JsonVariant>(), changes.as<JsonVariantConst>());
    }
}

void Memory::restartIfExhausted() {}
std::string Memory::report() { return "plenty"; }
size_t Memory::freeNow() { return 0; }
size_t Memory::lowestFree() { return 0; }
size_t Memory::heldByConnections() { return 0; }

static EmbeddedFile fileOf(const char* text) {
    return EmbeddedFile{reinterpret_cast<const uint8_t*>(text), strlen(text)};
}
EmbeddedFile EmbeddedFiles::settingsPage() { return fileOf("the settings page"); }
EmbeddedFile EmbeddedFiles::clockPreview() { return fileOf("the clock preview"); }
EmbeddedFile EmbeddedFiles::icon() { return fileOf("the icon"); }
EmbeddedFile EmbeddedFiles::timezones() { return fileOf("the time zones"); }
EmbeddedFile EmbeddedFiles::captivePortalPage() { return fileOf("the captive portal page"); }

FirmwareSlots::OtherFirmware FirmwareSlots::checkOther() { return slots.other; }
void FirmwareSlots::readOther(const std::function<bool(const uint8_t* data, size_t size)>& take) {
    constexpr size_t PIECE = 4096;
    for (size_t i = 0; i < slots.otherImage.size(); i += PIECE) {
        const size_t size = std::min(PIECE, slots.otherImage.size() - i);
        if (!take(reinterpret_cast<const uint8_t*>(slots.otherImage.data()) + i, size)) {
            return;
        }
    }
}
bool FirmwareSlots::beginUpdate(size_t size) {
    if (slots.beginFails || size > slots.size) {
        return false;
    }
    slots.receiving = true;
    slots.expected = size;
    slots.received.clear();
    return true;
}
bool FirmwareSlots::writeUpdate(const uint8_t* data, size_t size) {
    if (!slots.receiving) {
        throw std::logic_error("writeUpdate() without beginUpdate()");
    }
    if (slots.writeFails || slots.received.size() + size > slots.expected) {
        return false;
    }
    slots.received.append(reinterpret_cast<const char*>(data), size);
    return true;
}
size_t FirmwareSlots::missingBytes() { return slots.expected - slots.received.size(); }
bool FirmwareSlots::endUpdate() {
    slots.receiving = false;
    if (slots.checkFails) {
        return false;
    }
    slots.otherImage = slots.received;
    slots.other = OtherFirmware::WORKING;
    slots.otherSelected = true;
    return true;
}
void FirmwareSlots::abandonUpdate() { slots.receiving = false; }
const char* FirmwareSlots::error() { return "the flash says no"; }
bool FirmwareSlots::selectOther() {
    slots.otherSelected = !slots.selectFails;
    return slots.otherSelected;
}
bool FirmwareSlots::confirmRunning() {
    slots.confirmations++;
    return true;
}
void FirmwareSlots::beforeRestart(void (*callback)()) { beforeRestartCallback = callback; }
void FirmwareSlots::restartAfter(uint32_t ms) { slots.restartAt = hostClock.ms + ms; }
