#ifndef DISPLAYSTYLE_H
#define DISPLAYSTYLE_H

#include "enums.h"
#include "fonts/ClockFont.h"
#include "utilities/Common.h"

// What else is drawn for one size of the display, besides the faces: the fonts, and the screen that
// shows the brightness while it changes. Each size has its own implementation, next to its FaceSet.cpp.
namespace DisplayStyle {
// SMALL is for messages and has all capitals. The others may have only what the faces show in them.
const ClockFont& font(FONT_TYPE type);
// Draws the brightness, such as "70%", "MIN" or "AUTO-1", on the empty canvas. `level` is the share of
// the full brightness from 0 to 10, or -1 when `text` is not a level.
void drawBrightness(const string& text, int level, uint16_t color);
}  // namespace DisplayStyle

#endif
