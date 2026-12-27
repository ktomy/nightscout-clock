#ifndef TALLTEXT_H
#define TALLTEXT_H

#include <cstdint>

// Characters 7 rows high for a reading that shares the panel with other values: taller than the medium
// font, and narrower than the large one, whose three digits leave no room for an arrow and an age.
// This header stays free of Arduino dependencies so that test/ can compile it on the host.

constexpr int TALL_TEXT_HEIGHT = 7;

struct TallGlyph {
    char character;
    uint8_t width;
    uint8_t rows[TALL_TEXT_HEIGHT];  // bit width - 1 is the leftmost pixel
};

// The glyph for a digit, a decimal point, or a letter of LOW and HIGH; nullptr for anything else.
inline const TallGlyph* tallGlyph(char character) {
    static const TallGlyph GLYPHS[] = {
        {'0', 4, {0b0110, 0b1001, 0b1001, 0b1001, 0b1001, 0b1001, 0b0110}},
        {'1', 3, {0b010, 0b110, 0b010, 0b010, 0b010, 0b010, 0b111}},
        {'2', 4, {0b0110, 0b1001, 0b0001, 0b0010, 0b0100, 0b1000, 0b1111}},
        {'3', 4, {0b1110, 0b0001, 0b0001, 0b0110, 0b0001, 0b0001, 0b1110}},
        {'4', 4, {0b1001, 0b1001, 0b1001, 0b1111, 0b0001, 0b0001, 0b0001}},
        {'5', 4, {0b1111, 0b1000, 0b1000, 0b1110, 0b0001, 0b0001, 0b1110}},
        {'6', 4, {0b0110, 0b1000, 0b1000, 0b1110, 0b1001, 0b1001, 0b0110}},
        {'7', 4, {0b1111, 0b0001, 0b0001, 0b0010, 0b0010, 0b0100, 0b0100}},
        {'8', 4, {0b0110, 0b1001, 0b1001, 0b0110, 0b1001, 0b1001, 0b0110}},
        {'9', 4, {0b0110, 0b1001, 0b1001, 0b0111, 0b0001, 0b0001, 0b0110}},
        {'.', 1, {0, 0, 0, 0, 0, 0, 1}},
        {'L', 4, {0b1000, 0b1000, 0b1000, 0b1000, 0b1000, 0b1000, 0b1111}},
        {'O', 4, {0b0110, 0b1001, 0b1001, 0b1001, 0b1001, 0b1001, 0b0110}},
        {'W', 5, {0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b11011, 0b10001}},
        {'H', 4, {0b1001, 0b1001, 0b1001, 0b1111, 0b1001, 0b1001, 0b1001}},
        {'I', 1, {1, 1, 1, 1, 1, 1, 1}},
        {'G', 4, {0b0110, 0b1001, 0b1000, 0b1011, 0b1001, 0b1001, 0b0110}},
    };
    for (const TallGlyph& glyph : GLYPHS) {
        if (glyph.character == character) {
            return &glyph;
        }
    }
    return nullptr;
}

// Width in pixels, with one dark column between characters.
inline int tallTextWidth(const char* text) {
    int width = 0;
    for (; *text != '\0'; text++) {
        const TallGlyph* glyph = tallGlyph(*text);
        if (glyph != nullptr) {
            width += glyph->width + (width > 0 ? 1 : 0);
        }
    }
    return width;
}

// Calls drawPixel(x, y) for every lit pixel of the text, whose top left corner is at x, y.
template <typename DrawPixel>
void drawTallText(const char* text, int x, int y, DrawPixel drawPixel) {
    for (; *text != '\0'; text++) {
        const TallGlyph* glyph = tallGlyph(*text);
        if (glyph == nullptr) {
            continue;
        }
        for (int row = 0; row < TALL_TEXT_HEIGHT; row++) {
            for (int column = 0; column < glyph->width; column++) {
                if (glyph->rows[row] & (1 << (glyph->width - 1 - column))) {
                    drawPixel(x + column, y + row);
                }
            }
        }
        x += glyph->width + 1;
    }
}

#endif
