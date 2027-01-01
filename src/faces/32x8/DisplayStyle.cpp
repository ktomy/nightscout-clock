#include "faces/DisplayStyle.h"

#include "fonts/AwtrixFont.h"
#include "fonts/MuFont.h"
#include "managers/DisplayManager.h"
#include "utilities/Common.h"

const ClockFont& DisplayStyle::font(FONT_TYPE type) {
    return type == FONT_TYPE::LARGE ? muHeavy8ptBold : AwtrixFont;
}

void DisplayStyle::drawBrightness(const string& text, int /*level*/, uint16_t color) {
    const uint8_t brightnessIcon[7][7] = {
        {0, 0, 0, 1, 0, 0, 0}, {0, 1, 0, 1, 0, 1, 0}, {0, 0, 1, 1, 1, 0, 0}, {1, 1, 1, 1, 1, 1, 1},
        {0, 0, 1, 1, 1, 0, 0}, {0, 1, 0, 1, 0, 1, 0}, {0, 0, 0, 1, 0, 0, 0},
    };
    for (uint8_t row = 0; row < 7; row++) {
        for (uint8_t column = 0; column < 7; column++) {
            if (brightnessIcon[row][column] != 0) {
                DisplayManager.drawPixel(1 + column, row, color);
            }
        }
    }

    // x = 9 leaves just enough room for the widest text, AUTO-1.
    DisplayManager.setTextColor(color);
    DisplayManager.setFont(FONT_TYPE::SMALL);
    DisplayManager.printText(9, 6, text.c_str(), TEXT_ALIGNMENT::LEFT, 0);
}
