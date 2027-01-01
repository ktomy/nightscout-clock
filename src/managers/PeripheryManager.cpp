#include "managers/PeripheryManager.h"

#include <algorithm>
#include <cmath>

#include "globals.h"
#include "managers/BGAlarmManager.h"
#include "managers/ButtonPress.h"
#include "managers/DisplayManager.h"
#include "managers/LowBatteryAlert.h"
#include "managers/Photocell.h"
#include "managers/SettingsManager.h"
#include "platform/Buttons.h"
#include "platform/Sensors.h"
#include "platform/Speaker.h"
#include "platform/System.h"
#include "utilities/Common.h"
#include "utilities/Rtttl.h"

namespace {
constexpr uint32_t SENSOR_INTERVAL_MS = 10000;
constexpr uint32_t LIGHT_INTERVAL_MS = 100;
// The linear automatic brightness follows the light's average over 100 seconds.
constexpr int LIGHT_READINGS = 1000;
const char* LOW_BATTERY_BEEP = "bat:d=32,o=6,b=220:c";

ButtonPress leftButton(500, ButtonPress::LongPress::REPEATS_WHILE_HELD);
ButtonPress rightButton(500, ButtonPress::LongPress::REPEATS_WHILE_HELD);
ButtonPress selectButton(1000, ButtonPress::LongPress::ON_RELEASE);

uint32_t lastSensorReading = 0;
uint32_t lastLightReading = 0;
uint16_t lightReadings[LIGHT_READINGS];
int lightReadingIndex = 0;
uint32_t lightReadingSum = 0;
Photocell photocell;
// The dimmed automatic brightness before this reading, which the next one moves on from.
int previousDimmedBrightness = -1;
LowBatteryAlert lowBatteryAlert;

int linearBrightness(float averageLight) {
    // Full brightness from a quarter of what a 12-bit reading could be, the most a 10-bit one is.
    const int percent = static_cast<int>(averageLight / 4095.0 * 100.0 * 4);
    return MIN_BRIGHTNESS + percent * (MAX_BRIGHTNESS - MIN_BRIGHTNESS) / 100;
}

int dimmedBrightness(float lux) {
    // Knee bends (may need to tweak here depending on individual devices), e.g. ~0.1 lux moonlit, 5 to
    // 50 indoor, 200+ very bright indoor
    const float LUX_KNEE_DARK = 1.0f;   // <=1 lux → stay near MIN_BRIGHTNESS
    const float LUX_KNEE_ROOM = 30.0f;  // ~30 lux = typical indoor
    const float LUX_MAX_REF = 300.0f;   // treat this as “very bright indoor”; cap above

    float t;  // 0..1 brightness control
    if (lux <= LUX_KNEE_DARK) {
        // In very dark rooms, keep a non-zero, comfortable floor
        t = 0.0f;
    } else if (lux < LUX_KNEE_ROOM) {
        // Between dark and indoor: gentle ramp (gamma slightly > 1 to hold dim lower-end)
        const float u = (lux - LUX_KNEE_DARK) / (LUX_KNEE_ROOM - LUX_KNEE_DARK);  // 0..1
        t = powf(u, 1.6f) * 0.45f;  // tops at ~45% of the range by indoor
    } else {
        // Above indoor, go logarithmic so it gets obviously brighter in bright rooms
        const float v = min(lux, LUX_MAX_REF);
        const float w = log10f(v / LUX_KNEE_ROOM + 1.0f) / log10f(LUX_MAX_REF / LUX_KNEE_ROOM + 1.0f);
        t = 0.45f + w * 0.55f;  // fill the remaining 55% up to MAX
    }
    const int target = static_cast<int>(lroundf(MIN_BRIGHTNESS + t * (MAX_BRIGHTNESS - MIN_BRIGHTNESS)));

    // Light smoothing to avoid flicker when people move near the sensor
    if (previousDimmedBrightness < 0) {
        previousDimmedBrightness = target;
    }
    previousDimmedBrightness = (previousDimmedBrightness * 3 + target) / 4;
    return previousDimmedBrightness;
}
}  // namespace

// The getter for the instantiated singleton instance
PeripheryManager_& PeripheryManager_::getInstance() {
    static PeripheryManager_ instance;
    return instance;
}

// Initialize the global shared instance
PeripheryManager_& PeripheryManager = PeripheryManager.getInstance();

namespace {
void leftButtonEvent(ButtonEvent event) {
    if (event == ButtonEvent::CLICK) {
        DEBUG_PRINTLN("Left button clicked");
        DisplayManager.leftButton();
    } else if (event == ButtonEvent::LONG_PRESS) {
        DEBUG_PRINTLN("Left button pressed long");
        DisplayManager.leftButtonLong();
    }
}

void rightButtonEvent(ButtonEvent event) {
    if (event == ButtonEvent::CLICK) {
        DEBUG_PRINTLN("Right button clicked");
        DisplayManager.rightButton();
    } else if (event == ButtonEvent::LONG_PRESS) {
        DEBUG_PRINTLN("Right button pressed long");
        DisplayManager.rightButtonLong();
    }
}

void selectButtonEvent(ButtonEvent event) {
    if (event == ButtonEvent::CLICK) {
        DEBUG_PRINTLN("Select button clicked");
        // A press that snoozes an alarm must not also step the brightness, which could turn the display
        // off.
        if (!bgAlarmManager.snoozeAlarm()) {
            DisplayManager.selectButton();
        }
    } else if (event == ButtonEvent::LONG_PRESS) {
        DEBUG_PRINTLN("Select button pressed long");
        DisplayManager.selectButtonLong();
    }
}

void readBattery(uint32_t now) {
    if (!Sensors::readBattery(BATTERY_PERCENT, BATTERY_RAW)) {
        return;
    }
    if (lowBatteryAlert.shouldBeep(
            BATTERY_PERCENT, SettingsManager.settings.low_battery_alert_enable, Speaker::isPlaying(),
            now)) {
        Speaker::play(parseRtttl(LOW_BATTERY_BEEP));
    }
}

void followLight() {
    uint16_t raw;
    if (!Sensors::readLight(raw)) {
        return;
    }
    lightReadingSum += raw - lightReadings[lightReadingIndex];
    lightReadings[lightReadingIndex] = raw;
    lightReadingIndex = (lightReadingIndex + 1) % LIGHT_READINGS;
    const float averageLight = lightReadingSum / static_cast<float>(LIGHT_READINGS);
    CURRENT_LUX = roundf(photocell.addReading(raw) * 1000) / 1000;

    const BRIGHTNES_MODE mode = SettingsManager.settings.brightness_mode;
    if (MATRIX_OFF || DisplayManager.isBrightnessOverlayActive()) {
        return;
    }
    if (mode == BRIGHTNES_MODE::AUTO_LINEAR) {
        DisplayManager.setBrightness(linearBrightness(averageLight));
    } else if (mode == BRIGHTNES_MODE::AUTO_DIMMED) {
        DisplayManager.setBrightness(dimmedBrightness(CURRENT_LUX));
    }
#ifdef DEBUG_BRIGHTNESS
    DEBUG_PRINTF("Light: %u, average %.1f, %.3f lux", raw, averageLight, CURRENT_LUX);
#endif
}
}  // namespace

void PeripheryManager_::readButtonsAtStart() {
    Buttons::setup();
    selectHeldAtStart = Buttons::isDown(Button::SELECT);
}

bool PeripheryManager_::isSelectHeldSinceStart() const {
    return selectHeldAtStart && Buttons::isDown(Button::SELECT);
}

void PeripheryManager_::setup() {
    DEBUG_PRINTLN("Setup periphery");
    Sensors::setup();
    Speaker::setup();
}

void PeripheryManager_::tick() {
    selectButtonEvent(selectButton.update(Buttons::isDown(Button::SELECT), System::millis()));
    leftButtonEvent(leftButton.update(Buttons::isDown(Button::LEFT), System::millis()));
    rightButtonEvent(rightButton.update(Buttons::isDown(Button::RIGHT), System::millis()));

    if (const int steps = Buttons::takeKnobSteps(); steps != 0) {
        DisplayManager.turnKnob(steps);
    }

    uint32_t now = System::millis();
    if (now - lastSensorReading >= SENSOR_INTERVAL_MS) {
        lastSensorReading = now;
        readBattery(now);
        if (Sensors::readClimate(CURRENT_TEMP, CURRENT_HUM)) {
            CURRENT_TEMP += TEMP_OFFSET;
        }
    }

    now = System::millis();
    if (now - lastLightReading >= LIGHT_INTERVAL_MS) {
        lastLightReading = now;
        followLight();
    }
}

void PeripheryManager_::playRTTTLString(const string& rtttl) {
    const Melody melody = parseRtttl(rtttl);
    if (!melody.empty()) {
        Speaker::play(melody);
    }
}
