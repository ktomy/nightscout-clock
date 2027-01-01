#ifndef PIXELFONTS_H
#define PIXELFONTS_H

#include "fonts/ClockFont.h"

// The fonts of the 52x16 display, made for its pixels. scripts/make_pixel_art.py makes them from
// scripts/pixel_art/, which also says where they come from.

extern const ClockFont textFont;    // 5x7 and lower case, with one row below the line: all of ASCII
extern const ClockFont mediumFont;  // 7x10: digits, + - . : % and the letters of HIGH, LOW, AM and PM
extern const ClockFont largeFont;   // 8x12: as mediumFont
extern const ClockFont hugeFont;    // 11x15, bolder: as mediumFont

// The trend arrows, 7, 10 and 11 pixels wide and high, beside the text, large and huge fonts: the
// character for a BG_TREND is '0' plus its number, and X is for a reading that is too old to have one.
extern const ClockFont trendArrows7;
extern const ClockFont trendArrows10;
extern const ClockFont trendArrows11;

// 16x16 faces, two moments of each: H h happy, S s shocked, D d dizzy.
extern const ClockFont smileys;

// The icons of the faces about the sensor, the pump, insulin and carbs, in parts that are drawn over
// each other: S s the sensor and its middle, P p the pump and its screen, all 15x15, and 10 high I
// insulin and 9 high C carbs.
extern const ClockFont deviceIcons;

#endif
