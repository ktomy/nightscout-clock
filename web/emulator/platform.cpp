// The platform of the settings page's preview: what src/platform/*.h declares, as far as the display code
// needs it. The page moves the time on, sets the light and presses the buttons.
#include "platform.h"

#include <stdlib.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "platform/Buttons.h"
#include "platform/ConfigStore.h"
#include "platform/LedPanel.h"
#include "platform/Sensors.h"
#include "platform/Speaker.h"
#include "platform/System.h"

namespace {
double nowEpoch = 0;
int tzOffsetSeconds = 0;
double nowMillis = 0;
double lightFraction = 0.5;
bool buttonDown[3] = {};
uint8_t shown[3 * MATRIX_WIDTH * MATRIX_HEIGHT] = {};
std::string savedConfig;
}  // namespace

void Preview::setClock(double epoch, int offsetSeconds) {
    nowEpoch = epoch;
    tzOffsetSeconds = offsetSeconds;
}
void Preview::advanceMillis(double ms) { nowMillis += ms; }
void Preview::setLightFraction(double fraction) { lightFraction = std::clamp(fraction, 0.0, 1.0); }
void Preview::setButton(Button button, bool down) { buttonDown[static_cast<int>(button)] = down; }
const uint8_t* Preview::shownFrame() { return shown; }

uint32_t System::millis() { return static_cast<uint32_t>(static_cast<uint64_t>(nowMillis)); }
uint64_t System::uptimeSeconds() { return static_cast<uint64_t>(nowMillis / 1000); }
void System::delay(uint32_t ms) { nowMillis += ms; }
time_t System::now() { return static_cast<time_t>(nowEpoch); }
// The clock applies the POSIX time zone from the settings; the preview is given a UTC offset.
tm System::localTime(time_t time) {
    const time_t local = time + tzOffsetSeconds;
    tm result;
    gmtime_r(&local, &result);
    return result;
}
void System::restart() { abort(); }

void LedPanel::setup() {}
// Each byte reaches the LEDs scaled by the brightness, as FastLED does it on the clock.
static uint8_t scale(uint8_t value, uint8_t brightness) {
    if (brightness == 0) {
        return 0;
    }
    return (value * (1 + brightness)) >> 8;
}

void LedPanel::show(const Rgb frame[MATRIX_WIDTH * MATRIX_HEIGHT], uint8_t brightness) {
    for (int i = 0; i < MATRIX_WIDTH * MATRIX_HEIGHT; i++) {
        shown[3 * i] = scale(frame[i].r, brightness);
        shown[3 * i + 1] = scale(frame[i].g, brightness);
        shown[3 * i + 2] = scale(frame[i].b, brightness);
    }
}

void Buttons::setup() {}
bool Buttons::isDown(Button button) { return buttonDown[static_cast<int>(button)]; }
int Buttons::takeKnobSteps() { return 0; }

void Sensors::setup() {}
// A charged clock, so the battery face does not show an empty one.
bool Sensors::readBattery(uint8_t& percent, uint16_t& raw) {
    percent = 90;
    raw = 646;
    return true;
}
// The TC002, the clock with the larger display, has none.
bool Sensors::hasLightSensor() { return MATRIX_HEIGHT == 8; }
bool Sensors::readLight(uint16_t& raw) {
    raw = static_cast<uint16_t>(std::lround(lightFraction * 1023));
    return true;
}
bool Sensors::readClimate(float&, float&) { return false; }

// The melody being played. Each change of tone is kept with its time, for the page to play.
namespace {
Melody melody;
size_t nextNote = 0;
bool inPause = false;
bool playing = false;
uint32_t nextStepAt = 0;
std::vector<std::pair<double, int>> tones;
int currentTone = 0;

void recordTone(int frequency) {
    if (frequency == currentTone) {
        return;
    }
    currentTone = frequency;
    tones.push_back({nowMillis, frequency});
    if (tones.size() > 512) {
        tones.erase(tones.begin());
    }
}
}  // namespace

void Speaker::setup() {}
void Speaker::play(const Melody& newMelody) {
    melody = newMelody;
    nextNote = 0;
    inPause = false;
    playing = true;
    nextStepAt = System::millis();
    recordTone(0);
}
bool Speaker::isPlaying() { return playing; }

void Preview::moveMelodyOn() {
    if (!playing || static_cast<int32_t>(System::millis() - nextStepAt) < 0) {
        return;
    }
    if (inPause) {
        recordTone(0);
        nextStepAt = System::millis() + static_cast<uint32_t>(0.3f * melody[nextNote - 1].milliseconds);
    } else if (nextNote < melody.size()) {
        recordTone(melody[nextNote].frequency);
        nextStepAt = System::millis() + static_cast<uint32_t>(melody[nextNote].milliseconds);
        nextNote++;
    } else {
        recordTone(0);
        playing = false;
        return;
    }
    inPause = !inPause;
}

std::string Preview::drainTones() {
    std::string json = "[";
    for (size_t i = 0; i < tones.size(); i++) {
        char item[48];
        snprintf(item, sizeof(item), "%s[%.0f,%d]", i ? "," : "", tones[i].first, tones[i].second);
        json += item;
    }
    tones.clear();
    return json + "]";
}

// The settings in memory: the page hands emu_boot() a complete config, so there are no factory
// settings to lay it over.
void ConfigStore::setup() {}
ConfigStore::ReadResult ConfigStore::read(std::string& json) {
    json = savedConfig;
    return json.empty() ? ReadResult::NOTHING_SAVED : ReadResult::OK;
}
bool ConfigStore::write(const std::string& json) {
    savedConfig = json;
    return true;
}
void ConfigStore::eraseSecrets() {}
void ConfigStore::loadFactorySettings(JsonDocument&) {}
