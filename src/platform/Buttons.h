#ifndef PLATFORM_BUTTONS_H
#define PLATFORM_BUTTONS_H

enum class Button { LEFT, SELECT, RIGHT };

// The buttons as they are now. Clicks and long presses are recognized by ButtonPress.
namespace Buttons {
void setup();
bool isDown(Button button);
// How many steps the knob has been turned since the last call, clockwise positive. 0 without a knob.
int takeKnobSteps();
}  // namespace Buttons

#endif
