#include "managers/DisplayManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "faces/DisplayStyle.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/FirmwareUpdateManager.h"
#include "platform/LedPanel.h"
#include "platform/Sensors.h"
#include "platform/System.h"
#include "serial/improv_consume.h"
#include "utilities/Numbers.h"

// The getter for the instantiated singleton instance
DisplayManager_& DisplayManager_::getInstance() {
    static DisplayManager_ instance;
    return instance;
}

// Below this, the LEDs have too few steps to show half of a pixel (see Canvas::setSoftEdges).
static constexpr int SOFT_EDGES_FROM_BRIGHTNESS = 12;

// Initialize the global shared instance
DisplayManager_& DisplayManager = DisplayManager.getInstance();

bool UPPERCASE_LETTERS = true;

void DisplayManager_::setFont(FONT_TYPE fontType) {
    currentFontType = fontType;
    canvas.setFont(DisplayStyle::font(fontType));
}

void DisplayManager_::setFont(const ClockFont& font) { canvas.setFont(font); }

void DisplayManager_::setup() {
    LedPanel::setup();
    ledBrightness = 70;
    setFont(currentFontType);
}

namespace {
// The LEDs' brightness for a manual level, 0 to 10.
int brightnessOf(int level) {
    // make brightness grow logarithmically
    float t = std::clamp(level / 10.0f, 0.0f, 1.0f);
    const float gamma = 2.2f;       // raise to 2.4–2.6 for darker lows
    float curved = powf(t, gamma);  // 0..1, biased toward 0

    return (int)lroundf(MIN_BRIGHTNESS + curved * (MAX_BRIGHTNESS - MIN_BRIGHTNESS));
}

// The highest level that is not brighter than this.
int levelOf(int brightness) {
    int level = 10;
    while (level > 0 && brightnessOf(level) > brightness) {
        level--;
    }
    return level;
}
}  // namespace

void DisplayManager_::applySettings() {
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::RED) {
        DisplayManager.setBrightness(MIN_BRIGHTNESS);
        return;
    }
    if (SettingsManager.settings.brightness_mode != BRIGHTNES_MODE::MANUAL) {
        // Keep the current brightness until the light-sensor loop updates automatic mode.
        return;
    }

    const int displayBrightness = brightnessOf(SettingsManager.settings.brightness_level);

#ifdef DEBUG_BRIGHTNESS
    DEBUG_PRINTLN(
        "Setting brightness to " + std::to_string(displayBrightness) +
        " brightness mode: " + toString(SettingsManager.settings.brightness_mode) +
        " and brightness level: " + std::to_string(SettingsManager.settings.brightness_level));
#endif

    DisplayManager.setBrightness(displayBrightness);
}

void DisplayManager_::startBrightnessOverlay() {
    brightnessOverlayStarted = System::millis();
    brightnessOverlayLastDraw = 0;
    brightnessOverlayActive = true;
    showBrightnessOverlay();
}

std::string DisplayManager_::brightnessOverlayText() const {
    if (powerOffAfterBrightnessOverlay) {
        return "OFF";
    }
    switch (SettingsManager.settings.brightness_mode) {
        case BRIGHTNES_MODE::AUTO_LINEAR:
            return "AUTO-1";
        case BRIGHTNES_MODE::AUTO_DIMMED:
            return "AUTO-2";
        case BRIGHTNES_MODE::RED:
            return "RED";
        default:
            break;
    }
    const int level = SettingsManager.settings.brightness_level;
    return level == 0 ? std::string("MIN") : std::to_string(level * 10) + "%";
}

void DisplayManager_::showBrightnessOverlay() {
    const uint32_t elapsed = System::millis() - brightnessOverlayStarted;
    if (elapsed >= 2500) {
        brightnessOverlayActive = false;
        if (powerOffAfterBrightnessOverlay) {
            powerOffAfterBrightnessOverlay = false;
            setPower(false);
        }
        if (!MATRIX_OFF) {
            clearMatrix();
            update();
        }
        return;
    }

    if (MATRIX_OFF) {
        return;  // Display is off; don't flash the overlay.
    }

    // The overlay only changes as it fades out, so throttle to one draw per
    // 50 ms. (clearMatrix() here never pushes a frame, so unlike the first
    // version there is no intermediate blank frame to skip.)
    if (System::millis() - brightnessOverlayLastDraw < 50) {
        return;
    }
    brightnessOverlayLastDraw = System::millis();

    uint8_t intensity = 255;
    if (elapsed > 2000) {
        intensity = static_cast<uint8_t>(255 - ((elapsed - 2000) * 255 / 500));
    }

    const uint16_t color = ((intensity >> 3) << 11) | ((intensity >> 2) << 5) | (intensity >> 3);
    clearMatrix();
    const FONT_TYPE selectedFont = currentFontType;
    const BrightnessValue shown = getBrightnessValue();
    DisplayStyle::drawBrightness(
        brightnessOverlayText(), shown.kind == BrightnessValue::MANUAL ? shown.level : -1, color);
    setFont(selectedFont);
    update();
}

void DisplayManager_::requestBrightnessStep() { pendingBrightnessSteps.fetch_add(1); }

void DisplayManager_::requestPreviousBrightnessStep() { pendingBrightnessSteps.fetch_sub(1); }

// The web server task leaves the value for tick() on the main loop as kind * 16 + level.
void DisplayManager_::requestBrightnessValue(const BrightnessValue& value) {
    pendingBrightnessValue = value.kind * 16 + value.level;
}

BrightnessValue DisplayManager_::getBrightnessValue() const {
    if (MATRIX_OFF || powerOffAfterBrightnessOverlay) {
        return {BrightnessValue::OFF, 0};
    }
    switch (SettingsManager.settings.brightness_mode) {
        case BRIGHTNES_MODE::AUTO_LINEAR:
            return {BrightnessValue::AUTO_LINEAR, 0};
        case BRIGHTNES_MODE::AUTO_DIMMED:
            return {BrightnessValue::AUTO_DIMMED, 0};
        case BRIGHTNES_MODE::RED:
            return {BrightnessValue::RED, 0};
        default:
            return {BrightnessValue::MANUAL, SettingsManager.settings.brightness_level};
    }
}

// Selects the value as if the middle button had been pressed until it came up.
void DisplayManager_::applyBrightnessValue(const BrightnessValue& value) {
    if (value.kind == BrightnessValue::OFF) {
        if (!MATRIX_OFF && !powerOffAfterBrightnessOverlay) {
            startPowerOff();
            startBrightnessOverlay();
        }
        return;
    }

    Settings& settings = SettingsManager.settings;
    if (MATRIX_OFF || powerOffAfterBrightnessOverlay) {
        setPower(true);
    }
    if (value.kind == BrightnessValue::AUTO_LINEAR) {
        settings.brightness_mode = BRIGHTNES_MODE::AUTO_LINEAR;
    } else if (value.kind == BrightnessValue::AUTO_DIMMED) {
        settings.brightness_mode = BRIGHTNES_MODE::AUTO_DIMMED;
    } else if (value.kind == BrightnessValue::RED) {
        settings.brightness_mode = BRIGHTNES_MODE::RED;
    } else {
        settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
        settings.brightness_level = value.level;
    }

    applySettings();
    startBrightnessOverlay();
}

void DisplayManager_::tick() {
    const int brightnessValue = pendingBrightnessValue.exchange(-1);
    if (brightnessValue >= 0) {
        applyBrightnessValue(
            {static_cast<BrightnessValue::Kind>(brightnessValue / 16), brightnessValue % 16});
    }

    int pendingSteps = pendingBrightnessSteps.exchange(0);
    while (pendingSteps > 0) {
        selectButton();
        pendingSteps--;
    }
    while (pendingSteps < 0) {
        selectButtonPrevious();
        pendingSteps++;
    }

    if (brightnessOverlayActive) {
        showBrightnessOverlay();
    }
    saveKnobBrightness();
}

bool DisplayManager_::isBrightnessOverlayActive() const { return brightnessOverlayActive; }

float DisplayManager_::getTextWidth(const char* text, uint8_t textCase) {
    float width = 0;
    for (const char* c = text; *c != '\0'; ++c) {
        char current_char = *c;
        if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
            current_char = toupper(current_char);
        }
        width += canvas.getFont().widthOf(current_char);
    }
    return width;
}
void DisplayManager_::setTextColor(uint16_t color) { canvas.setTextColor(color); }

void DisplayManager_::setTextColors(std::function<uint16_t(int x)> colorAt) {
    canvas.setTextColors(std::move(colorAt));
}

int16_t DisplayManager_::messageY() {
    const int height = DisplayStyle::font(FONT_TYPE::SMALL).capitalHeight;
    return static_cast<int16_t>((MATRIX_HEIGHT - height) / 2 + height);
}

void DisplayManager_::clearMatrix(bool updateMatrix) {
    canvas.clear();
    if (updateMatrix) {
        pushFrame();
    }
}

void DisplayManager_::printText(
    int16_t x, int16_t y, const char* text, TEXT_ALIGNMENT alignment, uint8_t textCase,
    bool updateMatrix) {
    if (alignment == TEXT_ALIGNMENT::LEFT) {
        canvas.setCursor(x, y);
    } else if (alignment == TEXT_ALIGNMENT::RIGHT) {
        uint16_t textWidth = getTextWidth(text, textCase);
        int16_t textX = x - textWidth;
        canvas.setCursor(textX, y);
    } else if (alignment == TEXT_ALIGNMENT::CENTER) {
        uint16_t textWidthForCenter = getTextWidth(text, textCase);
        int16_t textXForCenter = ((MATRIX_WIDTH - textWidthForCenter) / 2);
        canvas.setCursor(textXForCenter, y);
    }

    if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
        for (const char* c = text; *c != '\0'; ++c) {
            canvas.print(static_cast<char>(toupper(*c)));
        }
    } else {
        canvas.print(text);
    }

    if (updateMatrix) {
        pushFrame();
    }
}

void DisplayManager_::drawBitmap(
    int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color) {
    canvas.drawBitmap(x, y, bitmap, w, h, color);
}

void DisplayManager_::drawIndexedSprite(
    int16_t x, int16_t y, const uint8_t sprite[], int16_t w, int16_t h, const uint16_t palette[]) {
    for (int16_t row = 0; row < h; row++) {
        for (int16_t col = 0; col < w; col++) {
            uint8_t paletteIndex = sprite[row * w + col];
            if (paletteIndex == 0) {
                continue;  // transparent, leave whatever is already on the matrix
            }
            uint16_t color = palette[paletteIndex - 1];
            canvas.drawPixel(x + col, y + row, color);
        }
    }
}

void DisplayManager_::scrollColorfulText(std::string message) {
    auto finalPosition = -1 * getTextWidth(message.c_str(), 1);

    float x = MATRIX_WIDTH;
    while (x >= finalPosition) {
        checckForImprovWifiConnection();
        DisplayManager.HSVtext(x, messageY(), (message).c_str(), true, 0);
        x -= 0.18;
    }
}

void DisplayManager_::HSVtext(int16_t x, int16_t y, const char* text, bool clear, uint8_t textCase) {
    if (clear)
        canvas.clear();
    static uint8_t hueOffset = 0;
    uint16_t xpos = 0;
    const size_t len = strlen(text);
    for (size_t i = 0; i < len; i++) {
        uint8_t hue = mapRange(i, 0, len, 0, 255) + hueOffset;
        uint16_t textColor = hsvToRgb565(hue, 255, 255);
        canvas.setTextColor(textColor);

        canvas.setCursor(xpos + x, y);
        if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
            canvas.print((char)toupper(text[i]));
        } else {
            canvas.print(text[i]);
        }
        char temp_str[2] = {'\0', '\0'};
        temp_str[0] = text[i];
        xpos += getTextWidth(temp_str, textCase);
    }
    hueOffset++;
    if (clear)
        pushFrame();
}

void DisplayManager_::drawMessage(const std::string& text, uint16_t color) {
    clearMatrix();
    // Faces may leave a font active that is too wide for a message.
    setFont(FONT_TYPE::SMALL);
    setTextColor(color);
    printText(0, messageY(), text.c_str(), TEXT_ALIGNMENT::CENTER, 2);
}

void DisplayManager_::showMessage(const std::string& text, uint16_t color) {
    drawMessage(text, color);
    update();
}

void DisplayManager_::showFatalError(std::string errorMessage, bool restart) {
    DEBUG_PRINTF("%s: %s\n", restart ? "Fatal error" : "Error", errorMessage.c_str());
    setFont(FONT_TYPE::SMALL);
    setTextColor(COLOR_WHITE);

    auto startMills = System::millis();

    while (true) {
        if (restart && System::millis() - startMills > 16 * 1000 * 10) {
            System::restart();
        }

        auto finalPosition = -1 * getTextWidth(errorMessage.c_str(), 1);
        float position = MATRIX_WIDTH;
        while (position > finalPosition) {
            canvas.clear();
            printText(position, messageY(), errorMessage.c_str(), TEXT_ALIGNMENT::LEFT, 1);
            update();
            position -= 0.18;
            checckForImprovWifiConnection();
            // A clock with a failing data source can still be updated, for example to the debug build.
            FirmwareUpdateManager.takeOverIfStarted();
        }

        clearMatrix();
        if (!restart) {
            return;
        }
    }
}

void DisplayManager_::drawPixel(uint8_t x, uint8_t y, uint16_t color, bool updateMatrix) {
    canvas.drawPixel(x, y, color);
    if (updateMatrix) {
        pushFrame();
    }
}

void DisplayManager_::blendPixel(int x, int y, uint16_t color, int coverage) {
    canvas.blendPixel(x, y, color, coverage);
}

void DisplayManager_::setBrightness(int bri) {
    if (MATRIX_OFF) {
        ledBrightness = 0;
        // Keep currentBrightness untouched so setPower(true) can restore it;
        // overwriting it here left the display dark after a power cycle.
    } else {
        ledBrightness = static_cast<uint8_t>(bri);
        currentBrightness = bri;
        canvas.setSoftEdges(bri >= SOFT_EDGES_FROM_BRIGHTNESS);
    }

    pushFrame();
}

void DisplayManager_::setPower(bool state) {
    if (state) {
        powerOffAfterBrightnessOverlay = false;
        MATRIX_OFF = false;
        setBrightness(currentBrightness);
    } else {
        MATRIX_OFF = true;
        // showSleepAnimation();
        setBrightness(0);
    }
}

// cycle to previous face
void DisplayManager_::leftButton() { bgDisplayManager.showPreviousFace(); }

// cycle to next face
void DisplayManager_::rightButton() { bgDisplayManager.showNextFace(); }

// decrease brightness if not auto mode (temporary; the web UI's configured
// brightness is restored with a long press on the middle button)
void DisplayManager_::leftButtonLong() {
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::MANUAL) {
        int newBrightness = SettingsManager.settings.brightness_level - 1;
        if (newBrightness < 0) {
            newBrightness = 0;
        }
        SettingsManager.settings.brightness_level = newBrightness;
        DisplayManager.applySettings();
    }
}

// increase brightness if not auto mode (temporary; the web UI's configured
// brightness is restored with a long press on the middle button)
void DisplayManager_::rightButtonLong() {
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::MANUAL) {
        int newBrightness = SettingsManager.settings.brightness_level + 1;
        if (newBrightness > 10) {
            newBrightness = 10;
        }
        SettingsManager.settings.brightness_level = newBrightness;
        DisplayManager.applySettings();
    }
}

// The cycle: OFF, RED, MIN, 10%..100%, AUTO-1, AUTO-2, and back to OFF. Button tweaks apply in
// memory only and never overwrite the brightness configured in the web UI; a long press restores it.
void DisplayManager_::selectButton() {
    Settings& settings = SettingsManager.settings;

    if (MATRIX_OFF || powerOffAfterBrightnessOverlay) {
        settings.brightness_mode = BRIGHTNES_MODE::RED;
        // setPower(true) restores currentBrightness; set it first so that the first frame is
        // already dim rather than a flash at the brightness the display had before going off.
        currentBrightness = MIN_BRIGHTNESS;
        setPower(true);
    } else {
        switch (settings.brightness_mode) {
            case BRIGHTNES_MODE::RED:
                settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
                settings.brightness_level = 0;
                break;
            case BRIGHTNES_MODE::MANUAL:
                if (settings.brightness_level < 10) {
                    settings.brightness_level++;
                } else if (Sensors::hasLightSensor()) {
                    settings.brightness_mode = BRIGHTNES_MODE::AUTO_LINEAR;
                } else {
                    startPowerOff();
                }
                break;
            case BRIGHTNES_MODE::AUTO_LINEAR:
                settings.brightness_mode = BRIGHTNES_MODE::AUTO_DIMMED;
                break;
            case BRIGHTNES_MODE::AUTO_DIMMED:
                startPowerOff();
                break;
        }
    }

    // The overlay says "OFF" at the lowest brightness.
    if (!powerOffAfterBrightnessOverlay) {
        applySettings();
    }
    startBrightnessOverlay();
}

// Shows "OFF" at the lowest brightness; the display goes dark when the overlay ends.
void DisplayManager_::startPowerOff() {
    powerOffAfterBrightnessOverlay = true;
    setBrightness(MIN_BRIGHTNESS);
}

void DisplayManager_::selectButtonPrevious() {
    Settings& settings = SettingsManager.settings;

    if (MATRIX_OFF || powerOffAfterBrightnessOverlay) {
        if (Sensors::hasLightSensor()) {
            settings.brightness_mode = BRIGHTNES_MODE::AUTO_DIMMED;
        } else {
            settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
            settings.brightness_level = 10;
        }
        if (MATRIX_OFF) {
            setPower(true);
        } else {
            powerOffAfterBrightnessOverlay = false;
        }
    } else {
        switch (settings.brightness_mode) {
            case BRIGHTNES_MODE::RED:
                startPowerOff();
                break;
            case BRIGHTNES_MODE::MANUAL:
                if (settings.brightness_level > 0) {
                    settings.brightness_level--;
                } else {
                    settings.brightness_mode = BRIGHTNES_MODE::RED;
                }
                break;
            case BRIGHTNES_MODE::AUTO_LINEAR:
                settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
                settings.brightness_level = 10;
                break;
            case BRIGHTNES_MODE::AUTO_DIMMED:
                settings.brightness_mode = BRIGHTNES_MODE::AUTO_LINEAR;
                break;
        }
    }

    if (!powerOffAfterBrightnessOverlay) {
        applySettings();
    }
    startBrightnessOverlay();
}

void DisplayManager_::turnKnob(int steps) {
    Settings& settings = SettingsManager.settings;
    const BrightnessValue now = getBrightnessValue();
    int level = settings.brightness_level + steps;
    if (now.kind == BrightnessValue::OFF) {
        if (steps < 0) {
            return;
        }
        // Back to the brightness the display had.
        level = settings.brightness_mode == BRIGHTNES_MODE::MANUAL ? settings.brightness_level : 0;
    } else if (now.kind == BrightnessValue::RED) {
        if (steps < 0) {
            startBrightnessOverlay();
            return;
        }
        level = steps - 1;
    } else if (now.kind != BrightnessValue::MANUAL) {
        level = levelOf(currentBrightness) + steps;
    }
    applyBrightnessValue({BrightnessValue::MANUAL, std::clamp(level, 0, 10)});
    knobBrightnessUnsaved = true;
    knobTurnedAt = System::millis();
}

// The schedule sets the brightness again at its next time, so there the knob is for now only.
void DisplayManager_::saveKnobBrightness() {
    constexpr uint32_t KNOB_RESTS_MS = 2000;
    if (!knobBrightnessUnsaved || System::millis() - knobTurnedAt < KNOB_RESTS_MS) {
        return;
    }
    knobBrightnessUnsaved = false;
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::MANUAL &&
        !SettingsManager.settings.face_schedule_enabled) {
        SettingsManager.saveBrightness();
    }
}

void DisplayManager_::selectButtonLong() {
    // Restore whatever brightness was configured in the web UI (the persisted
    // settings file); button tweaks are temporary and never overwrite it.
    if (!SettingsManager.loadBrightnessFromFile()) {
        return;
    }
    setPower(true);
    applySettings();
    startBrightnessOverlay();
}

void DisplayManager_::update() { pushFrame(); }

// Sends the frame to the LEDs. In red mode each LED first turns red at the level of its brightest
// channel: green and blue pixels show red instead of going dark, and a pixel too dim for the lowest
// brightness stays dark. The frame itself changes, so the preview and the Wokwi console see what the
// LEDs show, and a face that redraws only part of it gets the same result again.
void DisplayManager_::pushFrame() {
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::RED) {
        canvas.turnRed();
    }
    LedPanel::show(canvas.pixels(), ledBrightness);
}

void DisplayManager_::clearMatrixPart(
    uint8_t x, uint8_t y, uint8_t width, uint8_t height, bool updateMatrix) {
    canvas.fillRect(x, y, width, height, 0);
    if (updateMatrix) {
        pushFrame();
    }
}
