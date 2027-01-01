#include "utilities/Canvas.h"

#include <algorithm>
#include <iterator>

#include "utilities/Common.h"

// The gamma correction of the Adafruit NeoMatrix library, for 5-bit and 6-bit channels.
static const uint8_t GAMMA_5[32] = {0x00, 0x01, 0x02, 0x03, 0x05, 0x07, 0x09, 0x0b, 0x0e, 0x11, 0x14,
                                    0x18, 0x1d, 0x22, 0x28, 0x2e, 0x36, 0x3d, 0x46, 0x4f, 0x59, 0x64,
                                    0x6f, 0x7c, 0x89, 0x97, 0xa6, 0xb6, 0xc7, 0xd9, 0xeb, 0xff};
static const uint8_t GAMMA_6[64] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x08, 0x09, 0x0a, 0x0b, 0x0d, 0x0e, 0x10, 0x12, 0x13,
    0x15, 0x17, 0x19, 0x1b, 0x1d, 0x20, 0x22, 0x25, 0x27, 0x2a, 0x2d, 0x30, 0x33, 0x37, 0x3a, 0x3e,
    0x41, 0x45, 0x49, 0x4d, 0x52, 0x56, 0x5b, 0x5f, 0x64, 0x69, 0x6e, 0x74, 0x79, 0x7f, 0x85, 0x8b,
    0x91, 0x97, 0x9d, 0xa4, 0xab, 0xb2, 0xb9, 0xc0, 0xc7, 0xcf, 0xd6, 0xde, 0xe6, 0xee, 0xf7, 0xff};

// The coverage of a pixel that a shape fills.
static const int FULL = 15;

static Rgb expand(uint16_t color) {
    return {GAMMA_5[color >> 11], GAMMA_6[(color >> 5) & 0x3F], GAMMA_5[color & 0x1F]};
}

void Canvas::clear() {
    for (int i = 0; i < MATRIX_WIDTH * MATRIX_HEIGHT; i++) {
        frame[i] = {0, 0, 0};
    }
}

void Canvas::drawPixel(int x, int y, uint16_t color) {
    if (x >= 0 && y >= 0 && x < MATRIX_WIDTH && y < MATRIX_HEIGHT) {
        frame[y * MATRIX_WIDTH + x] = expand(color);
    }
}

// The light of a pixel that `coverage` of another one covers.
static uint8_t mixLight(uint8_t below, uint8_t above, int coverage) {
    return static_cast<uint8_t>((below * (FULL - coverage) + above * coverage + FULL / 2) / FULL);
}

void Canvas::blendPixel(int x, int y, uint16_t color, int coverage) {
    if (!softEdges) {
        coverage = coverage * 2 > FULL ? FULL : 0;
    }
    if (coverage <= 0 || x < 0 || y < 0 || x >= MATRIX_WIDTH || y >= MATRIX_HEIGHT) {
        return;
    }
    // The frame holds amounts of light, which add up in proportion.
    Rgb top = expand(color);
    Rgb& pixel = frame[y * MATRIX_WIDTH + x];
    pixel = {
        mixLight(pixel.r, top.r, coverage), mixLight(pixel.g, top.g, coverage),
        mixLight(pixel.b, top.b, coverage)};
}

void Canvas::fillRect(int x, int y, int width, int height, uint16_t color) {
    for (int row = y; row < y + height; row++) {
        for (int column = x; column < x + width; column++) {
            drawPixel(column, row, color);
        }
    }
}

void Canvas::drawBitmap(int x, int y, const uint8_t bitmap[], int width, int height, uint16_t color) {
    int bytesPerRow = (width + 7) / 8;
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            if (bitmap[row * bytesPerRow + column / 8] & (0x80 >> (column % 8))) {
                drawPixel(x + column, y + row, color);
            }
        }
    }
}

void Canvas::setCursor(int x, int y) {
    cursorX = static_cast<int16_t>(x);
    cursorY = static_cast<int16_t>(y);
}

void Canvas::print(char character) {
    const FontGlyph* found = font == nullptr ? nullptr : font->glyphOf(character);
    if (found == nullptr) {
        return;
    }
    const FontGlyph& glyph = *found;
    // A glyph's bits follow each other without padding between its rows.
    int depth = font->bitsPerPixel;
    int full = (1 << depth) - 1;
    int bit = 0;
    for (int row = 0; row < glyph.height; row++) {
        for (int column = 0; column < glyph.width; column++, bit += depth) {
            int level = font->bitmap[glyph.bitmapOffset + bit / 8] >> (8 - depth - bit % 8) & full;
            if (level == 0) {
                continue;
            }
            int x = cursorX + glyph.xOffset + column;
            uint16_t color = textColor;
            if (x >= 0 && x < static_cast<int>(columnColors.size())) {
                color = columnColors[x];
            }
            blendPixel(x, cursorY + glyph.yOffset + row, color, level == full ? FULL : level);
        }
    }
    cursorX = static_cast<int16_t>(cursorX + glyph.xAdvance);
}

void Canvas::print(const char* text) {
    for (; *text != '\0'; text++) {
        print(*text);
    }
}

void Canvas::turnRed() {
    for (Rgb& pixel : frame) {
        pixel = {max(pixel.r, max(pixel.g, pixel.b)), 0, 0};
    }
}

// hsv2rgb_spectrum() of the FastLED library: three straight ramps, from red to green, green to blue and
// blue to red, with its rounding.
uint16_t hsvToRgb565(uint8_t hue, uint8_t saturation, uint8_t value) {
    const uint8_t SECTION = 0x40;
    uint8_t scaledHue = static_cast<uint8_t>((hue * (1 + 191)) >> 8);  // 0 to 191
    uint8_t floor = static_cast<uint8_t>(value * (255 - saturation) / 256);
    uint8_t amplitude = value - floor;
    uint8_t offset = scaledHue % SECTION;
    uint8_t rising = static_cast<uint8_t>(offset * amplitude / SECTION) + floor;
    uint8_t falling = static_cast<uint8_t>((SECTION - 1 - offset) * amplitude / SECTION) + floor;

    uint8_t r = falling, g = rising, b = floor;
    if (scaledHue / SECTION == 1) {
        r = floor, g = falling, b = rising;
    } else if (scaledHue / SECTION >= 2) {
        r = rising, g = floor, b = falling;
    }
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
