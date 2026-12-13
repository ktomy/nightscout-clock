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
    size_t widthCount;

    int widthOf(char character) const {
        for (size_t i = 0; i < widthCount; i++) {
            if (static_cast<uint8_t>(widths[i].character) == static_cast<uint8_t>(character)) {
                return widths[i].width;
            }
        }
        return 4;
    }
};

#endif
