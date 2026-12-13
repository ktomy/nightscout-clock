#include "platform/LedPanel.h"

#include <FastLED.h>

#include "Pins.h"

namespace {
CRGB leds[MATRIX_WIDTH * MATRIX_HEIGHT];
}

void LedPanel::setup() { FastLED.addLeds<NEOPIXEL, MATRIX_PIN>(leds, MATRIX_WIDTH * MATRIX_HEIGHT); }

void LedPanel::show(const Rgb (&frame)[MATRIX_WIDTH * MATRIX_HEIGHT], uint8_t brightness) {
    for (int y = 0; y < MATRIX_HEIGHT; y++) {
        for (int x = 0; x < MATRIX_WIDTH; x++) {
#ifdef WOKWI
            const int column = x;  // The simulator's NeoPixel canvas is wired row by row.
#else
            const int column = y % 2 == 0 ? x : MATRIX_WIDTH - 1 - x;  // In a zigzag.
#endif
            const Rgb& pixel = frame[y * MATRIX_WIDTH + x];
            leds[y * MATRIX_WIDTH + column] = CRGB(pixel.r, pixel.g, pixel.b);
        }
    }
    FastLED.setBrightness(brightness);
    FastLED.show();
}
