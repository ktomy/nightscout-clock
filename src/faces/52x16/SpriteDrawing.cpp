#include "faces/52x16/Sprites.h"
#include "managers/DisplayManager.h"

void Sprite::draw(
    int x, int y, const std::function<uint16_t(char part, int column, int row)>& colorOf) const {
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            const uint8_t pixel = pixels[row * width + column];
            if (pixel != 0) {
                DisplayManager.blendPixel(
                    x + column, y + row, colorOf(parts[pixel >> 4], column, row), pixel & 15);
            }
        }
    }
}
