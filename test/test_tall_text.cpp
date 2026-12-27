// Tests that the tall digits fill the width they are measured at.

#include <cassert>
#include <cstdio>
#include <initializer_list>

#include "TallText.h"

static void drawingStaysInsideTheMeasuredWidth() {
    for (const TallFont font : {TallFont::WIDE, TallFont::NARROW})
        for (const char* text : {"188", "401", "22.2"}) {
            int right = -1, bottom = -1;
            drawTallText(text, font, 0, 0, [&](int x, int y) {
                assert(x >= 0 && y >= 0);
                right = x > right ? x : right;
                bottom = y > bottom ? y : bottom;
            });
            assert(right == tallTextWidth(text, font) - 1);
            assert(bottom == TALL_TEXT_HEIGHT - 1);
        }
}

int main() {
    drawingStaysInsideTheMeasuredWidth();
    std::puts("tall text: ok");
    return 0;
}
