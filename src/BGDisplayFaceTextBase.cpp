#include "BGDisplayFaceTextBase.h"

#include <map>

#include "BGDisplayManager.h"
#include "BGDisplayValueText.h"
#include "globals.h"

void BGDisplayFaceTextBase::showReading(
    const GlucoseReading reading, int16_t x, int16_t y, TEXT_ALIGNMENT alignment, FONT_TYPE font,
    bool isOld) const {
    DisplayManager.setTextColor(isOld ? getDataOldColor() : getColorByBGValue(reading));
    printReading(reading, x, y, alignment, font);
}

void BGDisplayFaceTextBase::printReading(
    const GlucoseReading& reading, int16_t x, int16_t y, TEXT_ALIGNMENT alignment,
    FONT_TYPE font) const {
    String readingToDisplay = getPrintableReading(reading.sgv, font);
    DisplayManager.setFont(font);

    // A centered reading is already in the middle of the screen.
    const int16_t shift = getLimitShift(reading.sgv, font);
    if (alignment == TEXT_ALIGNMENT::LEFT) {
        x += shift;
    } else if (alignment == TEXT_ALIGNMENT::RIGHT) {
        x -= shift;
    }

    DisplayManager.printText(x, y, readingToDisplay.c_str(), alignment, 2);
}

// Lit widths in the fonts of lib/Fonts, gaps between characters included. In the medium font HIGH and
// LOW are 13, as wide as 22.2, so they take its place unshifted. In the large font, where only
// left-aligned faces use it, 400 is 23, 22.2 is 26, HI 14 and LOW 23. The shift is half the
// difference, rounded down.
int16_t BGDisplayFaceTextBase::getLimitShift(int sgv, FONT_TYPE font) const {
    const char* limit = limitText(sgv, font == FONT_TYPE::LARGE);
    if (limit == nullptr || font != FONT_TYPE::LARGE) {
        return 0;
    }
    const bool high = limit[0] == 'H';
    const bool mmol = SettingsManager.settings.bg_units != BG_UNIT::MGDL;
    return mmol ? (high ? 6 : 1) : (high ? 4 : 0);
}

uint16_t BGDisplayFaceTextBase::getColorByBGValue(const GlucoseReading& reading) const {
    auto bgLevel = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    return getBandColor(bgLevel);
}

String BGDisplayFaceTextBase::getPrintableReading(const int sgv, FONT_TYPE font) const {
    const bool mmol = SettingsManager.settings.bg_units != BG_UNIT::MGDL;
    return String(formatShownReading(sgv, mmol, font == FONT_TYPE::LARGE).c_str());
}

#pragma region Show arrow

// Glucose trends: 5x5 pixel images, one row per line.
// clang-format off
const uint8_t symbol_doubleUp[] PROGMEM = {
    0b01010000,
    0b11111000,
    0b01010000,
    0b01010000,
    0b01010000,
};
const uint8_t symbol_singleUp[] PROGMEM = {
    0b00100000,
    0b01110000,
    0b10101000,
    0b00100000,
    0b00100000,
};
const uint8_t symbol_fortyFiveUp[] PROGMEM = {
    0b00111000,
    0b00011000,
    0b00101000,
    0b01000000,
    0b10000000,
};
const uint8_t symbol_flat[] PROGMEM = {
    0b00100000,
    0b00010000,
    0b11111000,
    0b00010000,
    0b00100000,
};
const uint8_t symbol_fortyFiveDown[] PROGMEM = {
    0b10000000,
    0b01000000,
    0b00101000,
    0b00011000,
    0b00111000,
};
const uint8_t symbol_singleDown[] PROGMEM = {
    0b00100000,
    0b00100000,
    0b10101000,
    0b01110000,
    0b00100000,
};
const uint8_t symbol_doubleDown[] PROGMEM = {
    0b01010000,
    0b01010000,
    0b01010000,
    0b11111000,
    0b01010000,
};

const uint8_t symbol_empty[] PROGMEM = {
    0b00000000,
    0b00000000,
    0b00000000,
    0b00000000,
    0b00000000,
};

// Drawn in the arrow's place once the reading is too old: the clock has no current trend to show.
const uint8_t symbol_dataOld[] PROGMEM = {
    0b10001000,
    0b01010000,
    0b00100000,
    0b01010000,
    0b10001000,
};
// clang-format on

const std::map<BG_TREND, const uint8_t*> glucoseTrendSymbols = {
    {BG_TREND::NONE, symbol_empty},
    {BG_TREND::DOUBLE_UP, symbol_doubleUp},
    {BG_TREND::SINGLE_UP, symbol_singleUp},
    {BG_TREND::FORTY_FIVE_UP, symbol_fortyFiveUp},
    {BG_TREND::FLAT, symbol_flat},
    {BG_TREND::FORTY_FIVE_DOWN, symbol_fortyFiveDown},
    {BG_TREND::SINGLE_DOWN, symbol_singleDown},
    {BG_TREND::DOUBLE_DOWN, symbol_doubleDown},
    {BG_TREND::NOT_COMPUTABLE, symbol_empty},
    {BG_TREND::RATE_OUT_OF_RANGE, symbol_doubleUp},
};

void BGDisplayFaceTextBase::showTrendArrow(
    const GlucoseReading reading, int16_t x, int16_t y, bool dataIsOld, uint16_t freshColor) const {
    if (dataIsOld) {
        DisplayManager.drawBitmap(x, y, symbol_dataOld, 5, 5, getDataOldColor());
        return;
    }

    DisplayManager.drawBitmap(x, y, glucoseTrendSymbols.at(reading.trend), 5, 5, freshColor);
}

#pragma endregion Show arrow

void BGDisplayFaceTextBase::showTrendVerticalLine(int x, BG_TREND trend, bool dataIsOld) const {
    if (dataIsOld) {
        trend = BG_TREND::NONE;
    }
    switch (trend) {
        case BG_TREND::DOUBLE_UP:
            DisplayManager.drawPixel(x, 0, COLOR_RED);
            DisplayManager.drawPixel(x, 1, COLOR_YELLOW);
            DisplayManager.drawPixel(x, 2, COLOR_GREEN);
            DisplayManager.drawPixel(x, 3, COLOR_WHITE);
            break;
        case BG_TREND::DOUBLE_DOWN:
            DisplayManager.drawPixel(x, 4, COLOR_WHITE);
            DisplayManager.drawPixel(x, 5, COLOR_GREEN);
            DisplayManager.drawPixel(x, 6, COLOR_YELLOW);
            DisplayManager.drawPixel(x, 7, COLOR_RED);
            break;
        case BG_TREND::SINGLE_UP:
            DisplayManager.drawPixel(x, 1, COLOR_YELLOW);
            DisplayManager.drawPixel(x, 2, COLOR_GREEN);
            DisplayManager.drawPixel(x, 3, COLOR_WHITE);
            break;
        case BG_TREND::SINGLE_DOWN:
            DisplayManager.drawPixel(x, 4, COLOR_WHITE);
            DisplayManager.drawPixel(x, 5, COLOR_GREEN);
            DisplayManager.drawPixel(x, 6, COLOR_YELLOW);
            break;
        case BG_TREND::FORTY_FIVE_UP:
            DisplayManager.drawPixel(x, 2, COLOR_GREEN);
            DisplayManager.drawPixel(x, 3, COLOR_WHITE);
            break;
        case BG_TREND::FORTY_FIVE_DOWN:
            DisplayManager.drawPixel(x, 4, COLOR_WHITE);
            DisplayManager.drawPixel(x, 5, COLOR_GREEN);
            break;
        case BG_TREND::FLAT:
            DisplayManager.drawPixel(x, 3, COLOR_WHITE);
            DisplayManager.drawPixel(x, 4, COLOR_WHITE);
            break;
        default:
            DisplayManager.setTextColor(COLOR_BLACK);
            break;
    }
}
