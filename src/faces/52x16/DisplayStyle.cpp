#include "faces/DisplayStyle.h"

#include "fonts/PixelFonts.h"
#include "managers/DisplayManager.h"
#include "utilities/Common.h"

const ClockFont& DisplayStyle::font(FONT_TYPE type) {
    switch (type) {
        case FONT_TYPE::LARGE:
            return largeFont;
        case FONT_TYPE::MEDIUM:
            return mediumFont;
        default:
            return textFont;
    }
}

// A sun and the text, over a bar of ten steps.
void DisplayStyle::drawBrightness(const string& text, int level, uint16_t color) {
    constexpr int SUN = 9;
    constexpr int GAP = 3;
    static const char* const ICON[SUN] = {
        "....#....", ".#.....#.", "...###...", "..#####..", "#.#####.#",
        "..#####..", "...###...", ".#.....#.", "....#....",
    };
    const bool bar = level >= 0;
    DisplayManager.setFont(FONT_TYPE::SMALL);
    const int textWidth = static_cast<int>(DisplayManager.getTextWidth(text.c_str(), 0)) - 1;
    const int x = (MATRIX_WIDTH - SUN - GAP - textWidth) / 2;
    const int y = bar ? 1 : 3;
    for (int row = 0; row < SUN; row++) {
        for (int column = 0; column < SUN; column++) {
            if (ICON[row][column] == '#') {
                DisplayManager.drawPixel(x + column, y + row, color);
            }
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
        for (int i = 0; i < STEP_WIDTH; i++) {
            DisplayManager.blendPixel(
                left + step * (STEP_WIDTH + 1) + i, 14, color, step < level ? 15 : 2);
        }
    }
}
