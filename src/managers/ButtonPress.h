#ifndef BUTTONPRESS_H
#define BUTTONPRESS_H

#include <cstdint>

enum class ButtonEvent { NONE, CLICK, LONG_PRESS };

// Turns a button's state into clicks and long presses. update() is called often, but not evenly: a data
// source's request can hold the main loop for seconds. A button found released then counts as held only
// until it was last seen down, so a click made meanwhile does not become a long press.
class ButtonPress {
public:
    enum class LongPress {
        ON_RELEASE,         // once, when the button is released
        REPEATS_WHILE_HELD  // after the time, and every time it passes again
    };

    ButtonPress(uint32_t longPressMs, LongPress mode) : longPressMs(longPressMs), mode(mode) {}

    ButtonEvent update(bool isDown, uint32_t now) {
        if (isDown && !wasDown) {
            wasDown = true;
            pressedAt = now;
            lastDownAt = now;
            repeats = 0;
            return ButtonEvent::NONE;
        }
        if (isDown) {
            lastDownAt = now;
            if (mode == LongPress::REPEATS_WHILE_HELD &&
                now - pressedAt >= longPressMs * (repeats + 1)) {
                repeats++;
                return ButtonEvent::LONG_PRESS;
            }
            return ButtonEvent::NONE;
        }
        if (!wasDown) {
            return ButtonEvent::NONE;
        }
        wasDown = false;
        if (now - pressedAt < DEBOUNCE_MS || repeats > 0) {
            return ButtonEvent::NONE;
        }
        return mode == LongPress::ON_RELEASE && lastDownAt - pressedAt >= longPressMs
                   ? ButtonEvent::LONG_PRESS
                   : ButtonEvent::CLICK;
    }

private:
    static constexpr uint32_t DEBOUNCE_MS = 50;
    const uint32_t longPressMs;
    const LongPress mode;
    bool wasDown = false;
    uint32_t pressedAt = 0;
    uint32_t lastDownAt = 0;
    uint32_t repeats = 0;
};

#endif
