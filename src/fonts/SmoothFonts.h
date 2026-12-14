#ifndef SMOOTHFONTS_H
#define SMOOTHFONTS_H

#include "fonts/ClockFont.h"

// The fonts of the 52x16 display, with soft edges. scripts/make_smooth_fonts.py draws them.

extern const ClockFont smoothSmall;   // 5x7, all capitals and signs
extern const ClockFont smoothMedium;  // 7x12: digits, + - . : and the letters of HIGH and LOW
extern const ClockFont smoothTime;    // 8x14, lighter: digits and + - . :
extern const ClockFont smoothLarge;   // 9x14: as smoothMedium
extern const ClockFont smoothHuge;    // 11x16: as smoothMedium

// The trend arrows, 7, 9 and 11 pixels wide and high: the character for a BG_TREND is '0' plus its
// number, and X is for a reading that is too old to have one.
extern const ClockFont trendArrows7;
extern const ClockFont trendArrows9;
extern const ClockFont trendArrows11;

// 16x16 faces, two moments of each: H h happy, S s shocked, D d dizzy.
extern const ClockFont smileys;

// The icons of the faces about the sensor, the pump, insulin and carbs, in parts: S s sensor and its
// middle, P p pump and its screen, all 15x15, and 10 high I insulin, C carbs.
// Also the units d, h and m, as high as smoothSmall.
extern const ClockFont deviceIcons;

#endif
