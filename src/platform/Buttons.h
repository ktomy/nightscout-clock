#ifndef PLATFORM_BUTTONS_H
#define PLATFORM_BUTTONS_H

enum class Button { LEFT, SELECT, RIGHT };

// The buttons as they are now. Clicks and long presses are recognized by ButtonPress.
namespace Buttons {
void setup();
bool isDown(Button button);
}  // namespace Buttons

#endif
