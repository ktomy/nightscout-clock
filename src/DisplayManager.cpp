#include "DisplayManager.h"

#include <FastLED_NeoMatrix.h>

#include <algorithm>
#include <map>

#include "AwtrixFont.h"
#include "BGDisplayManager.h"
#include "ClockFont.h"
#include "FirmwareUpdateManager.h"
#include "MuFont.h"
#include "globals.h"
#include "improv_consume.h"

// The getter for the instantiated singleton instance
DisplayManager_& DisplayManager_::getInstance() {
    static DisplayManager_ instance;
    return instance;
}

ClockFont currentFont = AwtrixFont;

// Initialize the global shared instance
DisplayManager_& DisplayManager = DisplayManager.getInstance();

bool UPPERCASE_LETTERS = true;
#define MATRIX_PIN 32

CRGB leds[MATRIX_WIDTH * MATRIX_HEIGHT];

FastLED_NeoMatrix* matrix = new FastLED_NeoMatrix(
    leds, 8, 8, 4, 1, NEO_MATRIX_TOP + NEO_MATRIX_LEFT + NEO_MATRIX_ROWS + NEO_MATRIX_PROGRESSIVE);

void DisplayManager_::setFont(FONT_TYPE fontType) {
    if (fontType == currentFontType) {
        return;
    }
    currentFontType = fontType;

    switch (fontType) {
        case FONT_TYPE::SMALL:
            currentFont = AwtrixFont;
            break;
        case FONT_TYPE::MEDIUM:
            currentFont = AwtrixFont;
            break;
        case FONT_TYPE::LARGE:
            currentFont = muHeavy8ptBold;
        default:
            break;
    }
    matrix->setFont(&currentFont.font);
}

void setMatrixLayout(int layout) {
    delete matrix;  // Free memory from the current matrix object
    DEBUG_PRINTF("Set matrix layout to %i", layout);
    switch (layout) {
        case 0:  // Ulanzi
            matrix = new FastLED_NeoMatrix(
                leds, MATRIX_WIDTH, 8,
                NEO_MATRIX_TOP + NEO_MATRIX_LEFT + NEO_MATRIX_ROWS + NEO_MATRIX_ZIGZAG);
            break;
        case 1:  // Custom board
            matrix = new FastLED_NeoMatrix(
                leds, 8, 8, 4, 1,
                NEO_MATRIX_TOP + NEO_MATRIX_LEFT + NEO_MATRIX_ROWS + NEO_MATRIX_PROGRESSIVE);
            break;
        case 2:  // Custom board
            matrix = new FastLED_NeoMatrix(
                leds, MATRIX_WIDTH, 8,
                NEO_MATRIX_TOP + NEO_MATRIX_LEFT + NEO_MATRIX_COLUMNS + NEO_MATRIX_ZIGZAG);
            break;
        case 3:  // Wokwi simulator layout
            matrix = new FastLED_NeoMatrix(
                leds, MATRIX_WIDTH, 8,
                NEO_MATRIX_TOP + NEO_MATRIX_LEFT + NEO_MATRIX_ROWS + NEO_MATRIX_PROGRESSIVE);
            break;
        default:
            break;
    }
}

void DisplayManager_::setup() {
    random16_set_seed(millis());
    FastLED.addLeds<NEOPIXEL, MATRIX_PIN>(leds, MATRIX_WIDTH * MATRIX_HEIGHT);
#ifdef WOKWI
    setMatrixLayout(3);  // The simulator's NeoPixel canvas is wired row by row, not zigzag
#else
    setMatrixLayout(0);
#endif
    matrix->setRotation(0);
    matrix->begin();
    matrix->setTextWrap(false);
    matrix->setBrightness(70);
    matrix->setFont(&currentFont.font);
}

void DisplayManager_::applySettings() {
    if (SettingsManager.settings.brightness_mode == BRIGHTNES_MODE::RED) {
        DisplayManager.setBrightness(MIN_BRIGHTNESS);
        return;
    }
    if (SettingsManager.settings.brightness_mode != BRIGHTNES_MODE::MANUAL) {
        // Keep the current brightness until the light-sensor loop updates automatic mode.
        return;
    }

    // make brightness grow logarithmically
    float t = constrain(SettingsManager.settings.brightness_level / 10.0f, 0.0f, 1.0f);
    const float gamma = 2.2f;       // raise to 2.4–2.6 for darker lows
    float curved = powf(t, gamma);  // 0..1, biased toward 0

    int displayBrightness = (int)lroundf(MIN_BRIGHTNESS + curved * (MAX_BRIGHTNESS - MIN_BRIGHTNESS));

#ifdef DEBUG_BRIGHTNESS
    DEBUG_PRINTLN(
        "Setting brightness to " + String(displayBrightness) +
        " brightness mode: " + toString(SettingsManager.settings.brightness_mode) +
        " and brightness level: " + String(SettingsManager.settings.brightness_level));
#endif

    DisplayManager.setBrightness(displayBrightness);
}

void DisplayManager_::startBrightnessOverlay() {
    brightnessOverlayStarted = millis();
    brightnessOverlayLastDraw = 0;
    brightnessOverlayActive = true;
    showBrightnessOverlay();
}

String DisplayManager_::brightnessOverlayText() const {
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
    return level == 0 ? String("MIN") : String(level * 10) + "%";
}

void DisplayManager_::showBrightnessOverlay() {
    const unsigned long elapsed = millis() - brightnessOverlayStarted;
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
    if (millis() - brightnessOverlayLastDraw < 50) {
        return;
    }
    brightnessOverlayLastDraw = millis();

    uint8_t intensity = 255;
    if (elapsed > 2000) {
        intensity = static_cast<uint8_t>(255 - ((elapsed - 2000) * 255 / 500));
    }

    const uint16_t color = ((intensity >> 3) << 11) | ((intensity >> 2) << 5) | (intensity >> 3);
    const uint8_t brightnessIcon[7][7] = {
        {0, 0, 0, 1, 0, 0, 0}, {0, 1, 0, 1, 0, 1, 0}, {0, 0, 1, 1, 1, 0, 0}, {1, 1, 1, 1, 1, 1, 1},
        {0, 0, 1, 1, 1, 0, 0}, {0, 1, 0, 1, 0, 1, 0}, {0, 0, 0, 1, 0, 0, 0},
    };

    clearMatrix();
    for (uint8_t row = 0; row < 7; row++) {
        for (uint8_t column = 0; column < 7; column++) {
            if (brightnessIcon[row][column] != 0) {
                drawPixel(1 + column, row, color);
            }
        }
    }

    setTextColor(color);
    // Faces may leave the large font active, which does not fit beside the icon. x = 9 leaves just
    // enough room for the widest text, AUTO-1.
    const FONT_TYPE selectedFont = currentFontType;
    setFont(FONT_TYPE::MEDIUM);
    printText(9, 6, brightnessOverlayText().c_str(), TEXT_ALIGNMENT::LEFT, 0);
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
            powerOffAfterBrightnessOverlay = true;
            setBrightness(MIN_BRIGHTNESS);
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
}

bool DisplayManager_::isBrightnessOverlayActive() const { return brightnessOverlayActive; }

uint16_t DisplayManager_::hsvToRgb(uint8_t h, uint8_t s, uint8_t v) {
    CHSV hsv(h, s, v);
    CRGB rgb;
    hsv2rgb_spectrum(hsv, rgb);
    return ((uint16_t)(rgb.r & 0xF8) << 8) | ((uint16_t)(rgb.g & 0xFC) << 3) | (rgb.b >> 3);
}

uint16_t DisplayManager_::rainbowColor(uint8_t hue) {
    static const uint16_t DIM_COLORS[6] = {
        static_cast<uint16_t>(DISPLAY_COLOR::RED),   static_cast<uint16_t>(DISPLAY_COLOR::YELLOW),
        static_cast<uint16_t>(DISPLAY_COLOR::GREEN), static_cast<uint16_t>(DISPLAY_COLOR::CYAN),
        static_cast<uint16_t>(DISPLAY_COLOR::BLUE),  static_cast<uint16_t>(DISPLAY_COLOR::MAGENTA),
    };
    const int rich = MIN_BRIGHTNESS + (MAX_BRIGHTNESS - MIN_BRIGHTNESS) / 8;
    if (getBrightness() < rich) {
        return DIM_COLORS[hue * 6 / 256];
    }
    return hsvToRgb(hue, 255, 255);
}

float DisplayManager_::getTextWidth(const char* text, byte textCase) {
    float width = 0;
    for (const char* c = text; *c != '\0'; ++c) {
        char current_char = *c;
        if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
            current_char = toupper(current_char);
        }
        if (currentFont.charSizeMap.count(current_char) > 0) {
            width += currentFont.charSizeMap[current_char];
        } else {
            width += 4;
        }
    }
    return width;
}
void DisplayManager_::setTextColor(uint16_t color) { matrix->setTextColor(color); }

void DisplayManager_::clearMatrix(bool updateMatrix) {
    matrix->clear();
    if (updateMatrix) {
        pushFrame();
    }
}

// DisplayManager_::printText(int16_t x, int16_t y, const char *text, TEXT_ALIGNMENT alignment, byte
// textCase) {
// }

void DisplayManager_::printText(
    int16_t x, int16_t y, const char* text, TEXT_ALIGNMENT alignment, byte textCase, bool updateMatrix) {
    if (alignment == TEXT_ALIGNMENT::LEFT) {
        matrix->setCursor(x, y);
    } else if (alignment == TEXT_ALIGNMENT::RIGHT) {
        uint16_t textWidth = getTextWidth(text, textCase);
        int16_t textX = x - textWidth;
        matrix->setCursor(textX, y);
    } else if (alignment == TEXT_ALIGNMENT::CENTER) {
        uint16_t textWidthForCenter = getTextWidth(text, textCase);
        int16_t textXForCenter = ((MATRIX_WIDTH - textWidthForCenter) / 2);
        matrix->setCursor(textXForCenter, y);
    }

    if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
        size_t length = strlen(text);
        char upperText[length + 1];  // +1 for the null terminator

        for (size_t i = 0; i < length; ++i) {
            upperText[i] = toupper(text[i]);
        }

        upperText[length] = '\0';  // Null terminator
        matrix->print(upperText);
    } else {
        matrix->print(text);
    }

    if (updateMatrix) {
        pushFrame();
    }
}

void DisplayManager_::drawBitmap(
    int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color) {
    matrix->setCursor(x, y);
    matrix->drawBitmap(x, y, bitmap, w, h, color);
}

void DisplayManager_::drawIndexedSprite(
    int16_t x, int16_t y, const uint8_t sprite[], int16_t w, int16_t h, const uint16_t palette[]) {
    for (int16_t row = 0; row < h; row++) {
        for (int16_t col = 0; col < w; col++) {
            uint8_t paletteIndex = pgm_read_byte(&sprite[row * w + col]);
            if (paletteIndex == 0) {
                continue;  // transparent, leave whatever is already on the matrix
            }
            uint16_t color = pgm_read_word(&palette[paletteIndex - 1]);
            matrix->drawPixel(x + col, y + row, color);
        }
    }
}

void DisplayManager_::scrollColorfulText(String message) {
    auto finalPosition = -1 * getTextWidth(message.c_str(), 1);

    float x = MATRIX_WIDTH;
    while (x >= finalPosition) {
        checckForImprovWifiConnection();
        DisplayManager.HSVtext(x, 6, (message).c_str(), true, 0);
        x -= 0.18;
    }
}

void DisplayManager_::HSVtext(int16_t x, int16_t y, const char* text, bool clear, byte textCase) {
    if (clear)
        matrix->clear();
    static uint8_t hueOffset = 0;
    uint16_t xpos = 0;
    const size_t len = strlen(text);
    for (size_t i = 0; i < len; i++) {
        uint8_t hue = map(i, 0, len, 0, 255) + hueOffset;
        matrix->setTextColor(rainbowColor(hue));

        matrix->setCursor(xpos + x, y);
        if ((UPPERCASE_LETTERS && textCase == 0) || textCase == 1) {
            matrix->print((char)toupper(text[i]));
        } else {
            matrix->print(text[i]);
        }
        char temp_str[2] = {'\0', '\0'};
        temp_str[0] = text[i];
        xpos += getTextWidth(temp_str, textCase);
    }
    hueOffset++;
    if (clear)
        pushFrame();
}

void DisplayManager_::showFatalError(String errorMessage, bool restart) {
    DEBUG_PRINTF("%s: %s\n", restart ? "Fatal error" : "Error", errorMessage.c_str());
    setFont(FONT_TYPE::MEDIUM);
    setTextColor(COLOR_WHITE);

    auto startMills = millis();

    while (true) {
        if (restart && millis() - startMills > 16 * 1000 * 10) {
            ESP.restart();
        }

        auto finalPosition = -1 * getTextWidth(errorMessage.c_str(), 1);
        float position = MATRIX_WIDTH;
        while (position > finalPosition) {
            matrix->clear();
            printText(position, 6, errorMessage.c_str(), TEXT_ALIGNMENT::LEFT, 1);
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
    matrix->drawPixel(x, y, color);
    if (updateMatrix) {
        pushFrame();
    }
}

void DisplayManager_::setBrightness(int bri) {
    if (MATRIX_OFF) {
        matrix->setBrightness(0);
        // Keep currentBrightness untouched so setPower(true) can restore it;
        // overwriting it here left the display dark after a power cycle.
    } else {
        matrix->setBrightness(bri);
        currentBrightness = bri;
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
                } else {
                    settings.brightness_mode = BRIGHTNES_MODE::AUTO_LINEAR;
                }
                break;
            case BRIGHTNES_MODE::AUTO_LINEAR:
                settings.brightness_mode = BRIGHTNES_MODE::AUTO_DIMMED;
                break;
            case BRIGHTNES_MODE::AUTO_DIMMED:
                // Show "OFF" at the lowest brightness, then go dark when the overlay ends.
                powerOffAfterBrightnessOverlay = true;
                setBrightness(MIN_BRIGHTNESS);
                break;
        }
    }

    applySettings();
    startBrightnessOverlay();
}

void DisplayManager_::selectButtonPrevious() {
    Settings& settings = SettingsManager.settings;

    if (MATRIX_OFF || powerOffAfterBrightnessOverlay) {
        settings.brightness_mode = BRIGHTNES_MODE::AUTO_DIMMED;
        if (MATRIX_OFF) {
            setPower(true);
        } else {
            powerOffAfterBrightnessOverlay = false;
        }
    } else {
        switch (settings.brightness_mode) {
            case BRIGHTNES_MODE::RED:
                powerOffAfterBrightnessOverlay = true;
                setBrightness(MIN_BRIGHTNESS);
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

    applySettings();
    startBrightnessOverlay();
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
        for (CRGB& led : leds) {
            led = CRGB(std::max(led.r, std::max(led.g, led.b)), 0, 0);
        }
    }
    matrix->show();
}

void DisplayManager_::clearMatrixPart(
    uint8_t x, uint8_t y, uint8_t width, uint8_t height, bool updateMatrix) {
    matrix->fillRect(x, y, width, height, 0);
    if (updateMatrix) {
        pushFrame();
    }
}
