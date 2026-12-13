#ifndef SPRITES_H
#define SPRITES_H

#include <cstdint>
#include <functional>

// A picture for the 52x16 display, drawn by scripts/make_smooth_sprites.py. Each pixel belongs to one
// named part, such as a horn, and the face that shows the picture gives the parts their colors.
struct Sprite {
    const uint8_t*
        pixels;  // row by row: the part's place in `parts` times 16, plus the coverage 0 to 15
    const char* parts;
    int width;
    int height;

    // `colorOf` gets the part and the place in the sprite.
    void draw(
        int x, int y, const std::function<uint16_t(char part, int column, int row)>& colorOf) const;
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
