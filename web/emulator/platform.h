// How the preview's entry points (emu.cpp) drive its platform (platform.cpp).
#ifndef PREVIEW_PLATFORM_H
#define PREVIEW_PLATFORM_H

#include <cstdint>
#include <string>

#include "platform/Buttons.h"

namespace Preview {
void setClock(double epoch, int tzOffsetSeconds);
void advanceMillis(double ms);
// The light sensor's reading as a share of its full range.
void setLightFraction(double fraction);
void setButton(Button button, bool down);
// The last frame sent to the LEDs at its brightness, RGB bytes row by row.
const uint8_t* shownFrame();
void moveMelodyOn();
// Buzzer changes since the last call: JSON [[millis, hz], ...], 0 hz is silence.
std::string drainTones();
}  // namespace Preview

#endif
