#ifndef CANVAS_H
#define CANVAS_H

#include <cstdint>
#include <functional>

#include "fonts/ClockFont.h"

// The size of the display, in pixels. A build for another one sets both, and has its own faces
// (faces/FaceSet.h).
#ifndef MATRIX_WIDTH
#define MATRIX_WIDTH 32
#define MATRIX_HEIGHT 8
#endif

struct Rgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// The frame being drawn, and the drawing on it. Colors are given as RGB565 and kept with the gamma
// correction the LEDs need. Anything outside the frame is left out.
class Canvas {
public:
    using Frame = Rgb[MATRIX_WIDTH * MATRIX_HEIGHT];

    // Row by row from the top left.
    const Frame& pixels() const { return frame; }
    void clear();
    void drawPixel(int x, int y, uint16_t color);
    // Lays the color over what is there, for a part of the pixel from 0 to 15.
    void blendPixel(int x, int y, uint16_t color, int coverage);
    void fillRect(int x, int y, int width, int height, uint16_t color);
    // One bit per pixel, each row starting with a new byte; zeros are left out.
    void drawBitmap(int x, int y, const uint8_t bitmap[], int width, int height, uint16_t color);

    void setFont(const ClockFont& newFont) { font = &newFont; }
    const ClockFont& getFont() const { return *font; }
    void setTextColor(uint16_t color) {
        textColor = color;
        textColorAt = nullptr;
    }
    // A color for each column of the display, until the next setTextColor().
    void setTextColors(std::function<uint16_t(int x)> colorAt) { textColorAt = std::move(colorAt); }
    // Where the next character starts: x is its left side, and y the line the letters stand on.
    void setCursor(int x, int y);
    void print(char character);
    void print(const char* text);

    // Without them, a pixel that a shape covers in part is lit or dark: at a low brightness the LEDs
    // cannot show half of it.
    void setSoftEdges(bool soft) { softEdges = soft; }

    // What the LEDs can show in red mode: each pixel red, at the level of its brightest channel.
    void turnRed();

private:
    Frame frame = {};
    const ClockFont* font = nullptr;
    uint16_t textColor = 0xFFFF;
    std::function<uint16_t(int x)> textColorAt;
    bool softEdges = true;
    int16_t cursorX = 0;
    int16_t cursorY = 0;
};

// The fully saturated rainbow from 0 (red) through green and blue back to red at 255, as RGB565.
uint16_t hsvToRgb565(uint8_t hue, uint8_t saturation, uint8_t value);

#endif
