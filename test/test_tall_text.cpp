// Tests that every reading the clock can show fits its place on the Value and age face.

#include <cassert>
#include <cstdio>
#include <string>

#include "BGDisplayValueText.h"
#include "TallText.h"

static const int VALUE_WIDTH = 16;

static void everyReadingFits() {
    for (const bool mmol : {false, true}) {
        for (int sgv = 1; sgv <= 500; sgv++) {
            const std::string text = formatShownReading(sgv, mmol, false);
            for (const char character : text) {
                assert(tallGlyph(character) != nullptr);
            }
            assert(tallTextWidth(text.c_str()) <= VALUE_WIDTH);
        }
    }
}

static void drawingStaysInsideTheMeasuredWidth() {
    for (const char* text : {"188", "22.2", "LOW", "HIGH"}) {
        int right = -1, bottom = -1;
        drawTallText(text, 0, 0, [&](int x, int y) {
            assert(x >= 0 && y >= 0);
            right = x > right ? x : right;
            bottom = y > bottom ? y : bottom;
        });
        assert(right == tallTextWidth(text) - 1);
        assert(bottom == TALL_TEXT_HEIGHT - 1);
    }
}

int main() {
    everyReadingFits();
    drawingStaysInsideTheMeasuredWidth();
    std::puts("tall text: ok");
    return 0;
}
