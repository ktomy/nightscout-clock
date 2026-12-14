#include "faces/DisplayStyle.h"

#include "fonts/SmoothFonts.h"
#include "managers/DisplayManager.h"

const ClockFont& DisplayStyle::font(FONT_TYPE type) {
    switch (type) {
        case FONT_TYPE::LARGE:
            return smoothLarge;
        case FONT_TYPE::MEDIUM:
            return smoothMedium;
        default:
            return smoothSmall;
    }
}

// A sun and the text, over a bar of ten steps.
void DisplayStyle::drawBrightness(const std::string& text, int level, uint16_t color) {
    constexpr int SUN = 9;
    constexpr int GAP = 3;
    // 15 is a lit pixel and 7 half of one.
    static const uint8_t ICON[SUN][SUN] = {
        {0, 0, 0, 0, 15, 0, 0, 0, 0},       {0, 15, 0, 0, 0, 0, 0, 15, 0},
        {0, 0, 0, 7, 15, 7, 0, 0, 0},       {0, 0, 7, 15, 15, 15, 7, 0, 0},
        {15, 0, 15, 15, 15, 15, 15, 0, 15}, {0, 0, 7, 15, 15, 15, 7, 0, 0},
        {0, 0, 0, 7, 15, 7, 0, 0, 0},       {0, 15, 0, 0, 0, 0, 0, 15, 0},
        {0, 0, 0, 0, 15, 0, 0, 0, 0},
    };
    const bool bar = level >= 0;
    DisplayManager.setFont(FONT_TYPE::SMALL);
    const int textWidth = static_cast<int>(DisplayManager.getTextWidth(text.c_str(), 0)) - 1;
    const int x = (MATRIX_WIDTH - SUN - GAP - textWidth) / 2;
    const int y = bar ? 1 : 3;
    for (int row = 0; row < SUN; row++) {
        for (int column = 0; column < SUN; column++) {
            DisplayManager.blendPixel(x + column, y + row, color, ICON[row][column]);
        }
    }
    DisplayManager.setTextColor(color);
    DisplayManager.printText(x + SUN + GAP, y + 8, text.c_str(), TEXT_ALIGNMENT::LEFT, 0);
    if (!bar) {
        return;
    }
    constexpr int STEPS = 10;
    constexpr int STEP_WIDTH = 4;
    const int left = (MATRIX_WIDTH - STEPS * (STEP_WIDTH + 1) + 1) / 2;
    for (int step = 0; step < STEPS; step++) {
        for (int i = 0; i < STEP_WIDTH * 2; i++) {
            DisplayManager.blendPixel(
                left + step * (STEP_WIDTH + 1) + i % STEP_WIDTH, 13 + i / STEP_WIDTH, color,
                step < level ? 15 : 2);
        }
    }
}
