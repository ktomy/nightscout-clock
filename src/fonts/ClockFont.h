#ifndef CLOCKFONT_H
#define CLOCKFONT_H

#include <cstddef>
#include <cstdint>

struct FontGlyph {
    uint16_t bitmapOffset;  // into ClockFont::bitmap
    uint8_t width;
    uint8_t height;
    uint8_t xAdvance;  // from this character to the next
    int8_t xOffset;    // from the cursor to the glyph's top left corner
    int8_t yOffset;
};

// How wide a character counts when text is aligned.
struct CharacterWidth {
    uint16_t character;  // Only its low byte counts, and the first entry with that byte.
    uint8_t width;
};

struct ClockFont {
    const uint8_t* bitmap;
    const FontGlyph* glyphs;
    uint16_t first;  // the characters that have a glyph
    uint16_t last;
    const CharacterWidth* widths;
    size_t widthCount;  // 0 when a character is as wide as its glyph's xAdvance
    // 1, or 4 for how much of a pixel the glyph covers, two pixels in each byte.
    uint8_t bitsPerPixel = 1;
    uint8_t capitalHeight = 5;

    const FontGlyph* glyphOf(char character) const {
        const uint8_t code = static_cast<uint8_t>(character);
        return code < first || code > last ? nullptr : &glyphs[code - first];
    }

    // The size of a character's pixels; 0 for one the font does not have.
    int glyphWidth(char character) const {
        const FontGlyph* glyph = glyphOf(character);
        return glyph != nullptr ? glyph->width : 0;
    }
    int glyphHeight(char character) const {
        const FontGlyph* glyph = glyphOf(character);
        return glyph != nullptr ? glyph->height : 0;
    }

    int widthOf(char character) const {
        if (widthCount == 0) {
            const FontGlyph* glyph = glyphOf(character);
            return glyph != nullptr ? glyph->xAdvance : 0;
        }
        for (size_t i = 0; i < widthCount; i++) {
            if (static_cast<uint8_t>(widths[i].character) == static_cast<uint8_t>(character)) {
                return widths[i].width;
            }
        }
        return 4;
    }
};

#endif
