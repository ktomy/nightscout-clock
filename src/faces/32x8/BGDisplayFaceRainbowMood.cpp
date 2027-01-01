#include "faces/32x8/BGDisplayFaceRainbowMood.h"

#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "platform/System.h"
#include "utilities/Common.h"

// The reading is centered between the smiley and the trend arrow.
static const int16_t SMILEY_WIDTH = 8;
static const int16_t ARROW_X = MATRIX_WIDTH - 5;

static const uint8_t MOOD_HAPPY_A[] = {0b00111100, 0b01000010, 0b10100101, 0b10000001,
                                       0b10100101, 0b10011001, 0b01000010, 0b00111100};

static const uint8_t MOOD_HAPPY_B[] = {0b00111100, 0b01000010, 0b10100101, 0b10000001,
                                       0b10000001, 0b10111101, 0b01000010, 0b00111100};

// The shocked mouth pulses between big and small.
static const uint8_t MOOD_SHOCKED_A[] = {0b00111100, 0b01000010, 0b10100101, 0b10100101,
                                         0b10000001, 0b10011001, 0b01011010, 0b00111100};

static const uint8_t MOOD_SHOCKED_B[] = {0b00111100, 0b01000010, 0b10100101, 0b10100101,
                                         0b10000001, 0b10011001, 0b01000010, 0b00111100};

// The dizzy eyes swap rows, so they seem to spin.
static const uint8_t MOOD_DIZZY_A[] = {0b00111100, 0b01000010, 0b10011001, 0b10100101,
                                       0b10000001, 0b01011010, 0b01000010, 0b00111100};

static const uint8_t MOOD_DIZZY_B[] = {0b00111100, 0b01000010, 0b10100101, 0b10011001,
                                       0b10000001, 0b01011010, 0b01000010, 0b00111100};

void BGDisplayFaceRainbowMood::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    auto lastReading = readings.back();
    showAnimatedReading(lastReading, dataIsOld);
    showTrendArrow(lastReading, ARROW_X, 1, dataIsOld);
}

unsigned long BGDisplayFaceRainbowMood::getAnimationStepMillis() { return 60; }

void BGDisplayFaceRainbowMood::showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) {
    auto lastReading = readings.back();
    DisplayManager.clearMatrix();
    showAnimatedReading(lastReading, false);
    showTrendArrow(lastReading, ARROW_X, 1, false);
}

void BGDisplayFaceRainbowMood::showAnimatedReading(GlucoseReading reading, bool dataIsOld) {
    auto bgLevel = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    bool isFallingFast =
        (reading.trend == BG_TREND::DOUBLE_DOWN || reading.trend == BG_TREND::SINGLE_DOWN);

    // The expression follows the range, and a fall turns the in-range smile to shock. Each expression
    // swaps between its two frames. The color is the configured range color, so warning and urgent
    // differ and match the other faces.
    bool firstFrame = System::millis() / 300 % 2 == 0;
    const uint8_t* faceBmp = firstFrame ? MOOD_HAPPY_A : MOOD_HAPPY_B;
    if (bgLevel == BG_LEVEL::URGENT_LOW || bgLevel == BG_LEVEL::WARNING_LOW || isFallingFast) {
        faceBmp = firstFrame ? MOOD_SHOCKED_A : MOOD_SHOCKED_B;
    }
    if (bgLevel == BG_LEVEL::URGENT_HIGH || bgLevel == BG_LEVEL::WARNING_HIGH) {
        faceBmp = firstFrame ? MOOD_DIZZY_A : MOOD_DIZZY_B;
    }
    uint16_t faceColor = getBandColor(bgLevel);

    if (dataIsOld) {
        faceColor = getDataOldColor();
    }

    DisplayManager.drawBitmap(0, 0, faceBmp, 8, 8, faceColor);

    string readingToDisplay = getPrintableReading(reading.sgv, FONT_TYPE::MEDIUM);
    uint8_t hueOffset = (System::millis() / 25) % 256;
    uint8_t textLen = readingToDisplay.length();
    DisplayManager.setFont(FONT_TYPE::MEDIUM);
    // Each character's width includes the one-pixel gap after it, which is not part of the drawn text.
    int16_t textWidth = DisplayManager.getTextWidth(readingToDisplay.c_str(), 2) - 1;
    int16_t x = SMILEY_WIDTH + (ARROW_X - SMILEY_WIDTH - textWidth) / 2;
    for (uint8_t i = 0; i < textLen; i++) {
        char buf[2] = {readingToDisplay[i], '\0'};
        uint8_t charHue = hueOffset + (i * 35);
        uint16_t color = dataIsOld ? getDataOldColor() : getRainbowColor(charHue);
        DisplayManager.setTextColor(color);
        DisplayManager.printText(x, 6, buf, TEXT_ALIGNMENT::LEFT, 2);
        x += DisplayManager.getTextWidth(buf, 2);
    }
}
