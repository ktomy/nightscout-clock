#ifndef CANVAS_H
#define CANVAS_H

#include <cstdint>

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
    void fillRect(int x, int y, int width, int height, uint16_t color);
    // One bit per pixel, each row starting with a new byte; zeros are left out.
    void drawBitmap(int x, int y, const uint8_t bitmap[], int width, int height, uint16_t color);

    void setFont(const ClockFont& newFont) { font = &newFont; }
    const ClockFont& getFont() const { return *font; }
    void setTextColor(uint16_t color) { textColor = color; }
    // Where the next character starts: x is its left side, and y the line the letters stand on.
    void setCursor(int x, int y);
    void print(char character);
    void print(const char* text);

    // What the LEDs can show in red mode: each pixel red, at the level of its brightest channel.
    void turnRed();

private:
    Frame frame = {};
    const ClockFont* font = nullptr;
    uint16_t textColor = 0xFFFF;
    int16_t cursorX = 0;
    int16_t cursorY = 0;
};

// The fully saturated rainbow from 0 (red) through green and blue back to red at 255, as RGB565.
uint16_t hsvToRgb565(uint8_t hue, uint8_t saturation, uint8_t value);

#endif
