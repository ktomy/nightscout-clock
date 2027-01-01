#ifndef SPRITES_H
#define SPRITES_H

#include <cstdint>

// A picture for the 52x16 display, made by scripts/make_pixel_art.py. Each pixel belongs to one
// named part, such as a horn, and the face that shows the picture gives the parts their colors.
struct Sprite {
    const uint8_t*
        pixels;  // row by row: the part's place in `parts` times 16, plus the coverage 0 to 15
    const char* parts;
    int width;
    int height;

    // Gives each part the color that `colorOf` has for it.
    void draw(int x, int y, uint16_t colorOf(char part)) const;
    // For old data: every other pixel in one color, except the eye, which stays dark.
    void drawFaded(int x, int y, uint16_t color) const;
    // The part a pixel belongs to, or 0 where the picture has none, and how much of the pixel it
    // covers, 1 to 15: for a face that colors the parts pixel by pixel.
    char partAt(int column, int row) const;
    int coverageAt(int column, int row) const;
};

// Parts: H horn, B body, N nostril, E eye, and 0 to 5 the bands of the mane from the top.
extern const Sprite unicornSprite;
// Parts: S body, D belly, W wing, H horns, E eye, T tooth. Its mouth is at the right edge, in row 6.
extern const Sprite dragonSprite;
// Parts: B body, W wings, S stripe, H helmet, V visor. Without its wheels.
extern const Sprite raceCarSprite;
// Two steps of a trot. Parts: B body, F hoofs, H horn, M mane, T tail, E eye.
extern const Sprite nyanUnicornASprite;
extern const Sprite nyanUnicornBSprite;

#endif
