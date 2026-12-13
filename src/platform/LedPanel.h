#ifndef PLATFORM_LEDPANEL_H
#define PLATFORM_LEDPANEL_H

#include <cstdint>

#include "utilities/Canvas.h"

// The display itself. It is given finished frames; how the LEDs are wired is its own business.
namespace LedPanel {
void setup();
// Shows a frame, row by row from the top left, at a brightness from 0 to 255.
void show(const Rgb (&frame)[MATRIX_WIDTH * MATRIX_HEIGHT], uint8_t brightness);
}  // namespace LedPanel

#endif
