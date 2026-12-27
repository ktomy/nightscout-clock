#ifndef TALLTEXT_H
#define TALLTEXT_H

#include <cstdint>

// Bold characters 7 rows high for a reading that shares the panel with other values. The large font's
// digits are 7 wide, too wide for that.
// This header stays free of Arduino dependencies so that test/ can compile it on the host.

constexpr int TALL_TEXT_HEIGHT = 7;

struct TallGlyph {
    char character;
    uint8_t width;
    uint8_t rows[TALL_TEXT_HEIGHT];  // bit width - 1 is the leftmost pixel
};

enum class TallFont {
    WIDE,    // digits 6 wide
    NARROW,  // digits 5 wide
};

// The glyph for a digit or a decimal point; nullptr for anything else.
inline const TallGlyph* tallGlyph(char character, TallFont font) {
    static const TallGlyph WIDE_GLYPHS[] = {
        {'0', 6, {0b011110, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b011110}},
        {'1', 4, {0b0110, 0b1110, 0b0110, 0b0110, 0b0110, 0b0110, 0b1111}},
        {'2', 6, {0b011110, 0b110011, 0b000011, 0b001110, 0b011000, 0b110000, 0b111111}},
        {'3', 6, {0b011110, 0b110011, 0b000011, 0b001110, 0b000011, 0b110011, 0b011110}},
        {'4', 6, {0b110011, 0b110011, 0b110011, 0b111111, 0b000011, 0b000011, 0b000011}},
        {'5', 6, {0b111111, 0b110000, 0b111110, 0b000011, 0b000011, 0b110011, 0b011110}},
        {'6', 6, {0b011110, 0b110000, 0b110000, 0b111110, 0b110011, 0b110011, 0b011110}},
        {'7', 6, {0b111111, 0b000011, 0b000110, 0b001100, 0b001100, 0b011000, 0b011000}},
        {'8', 6, {0b011110, 0b110011, 0b110011, 0b011110, 0b110011, 0b110011, 0b011110}},
        {'9', 6, {0b011110, 0b110011, 0b110011, 0b011111, 0b000011, 0b000011, 0b011110}},
        {'.', 1, {0, 0, 0, 0, 0, 0, 1}},
    };
    // 1 and the decimal point are the same in both.
    static const TallGlyph NARROW_GLYPHS[] = {
        {'0', 5, {0b01110, 0b11011, 0b11011, 0b11011, 0b11011, 0b11011, 0b01110}},
        {'2', 5, {0b01110, 0b11011, 0b00011, 0b00110, 0b01100, 0b11000, 0b11111}},
        {'3', 5, {0b11110, 0b00011, 0b00011, 0b01110, 0b00011, 0b00011, 0b11110}},
        {'4', 5, {0b11011, 0b11011, 0b11011, 0b11111, 0b00011, 0b00011, 0b00011}},
        {'5', 5, {0b11111, 0b11000, 0b11110, 0b00011, 0b00011, 0b11011, 0b01110}},
        {'6', 5, {0b01110, 0b11000, 0b11000, 0b11110, 0b11011, 0b11011, 0b01110}},
        {'7', 5, {0b11111, 0b00011, 0b00011, 0b00110, 0b00110, 0b01100, 0b01100}},
        {'8', 5, {0b01110, 0b11011, 0b11011, 0b01110, 0b11011, 0b11011, 0b01110}},
        {'9', 5, {0b01110, 0b11011, 0b11011, 0b01111, 0b00011, 0b00011, 0b01110}},
    };
    if (font == TallFont::NARROW) {
        for (const TallGlyph& glyph : NARROW_GLYPHS) {
            if (glyph.character == character) {
                return &glyph;
            }
        }
    }
    for (const TallGlyph& glyph : WIDE_GLYPHS) {
        if (glyph.character == character) {
            return &glyph;
        }
    }
    return nullptr;
}

// Width in pixels, with one dark column between characters.
inline int tallTextWidth(const char* text, TallFont font) {
    int width = 0;
    for (; *text != '\0'; text++) {
        const TallGlyph* glyph = tallGlyph(*text, font);
        if (glyph != nullptr) {
            width += glyph->width + (width > 0 ? 1 : 0);
        }
    }
    return width;
}

// Calls drawPixel(x, y) for every lit pixel of the text, whose top left corner is at x, y.
template <typename DrawPixel>
void drawTallText(const char* text, TallFont font, int x, int y, DrawPixel drawPixel) {
    for (; *text != '\0'; text++) {
        const TallGlyph* glyph = tallGlyph(*text, font);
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
