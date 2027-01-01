#include "faces/52x16/Sprites.h"
#include "managers/DisplayManager.h"

char Sprite::partAt(int column, int row) const {
    uint8_t pixel = pixels[row * width + column];
    if (pixel == 0) {
        return 0;
    }
    return parts[pixel >> 4];
}

int Sprite::coverageAt(int column, int row) const { return pixels[row * width + column] & 15; }

void Sprite::draw(int x, int y, uint16_t colorOf(char part)) const {
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            char part = partAt(column, row);
            if (part != 0) {
                DisplayManager.blendPixel(x + column, y + row, colorOf(part), coverageAt(column, row));
            }
        }
    }
}

void Sprite::drawFaded(int x, int y, uint16_t color) const {
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            char part = partAt(column, row);
            if (part == 0) {
                continue;
            }
            uint16_t shown = 0;
            if (part != 'E' && (column + row) % 2 == 0) {
                shown = color;
            }
            DisplayManager.blendPixel(x + column, y + row, shown, coverageAt(column, row));
        }
    }
}
