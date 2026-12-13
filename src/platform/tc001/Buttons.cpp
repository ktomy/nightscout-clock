#include "platform/Buttons.h"

#include <Arduino.h>

#include "Pins.h"

namespace {
int pinOf(Button button) {
    switch (button) {
        case Button::LEFT:
            return BUTTON_LEFT_PIN;
        case Button::SELECT:
            return BUTTON_SELECT_PIN;
        default:
            return BUTTON_RIGHT_PIN;
    }
}
}  // namespace

void Buttons::setup() {
    for (Button button : {Button::LEFT, Button::SELECT, Button::RIGHT}) {
        pinMode(pinOf(button), INPUT_PULLUP);
    }
}

bool Buttons::isDown(Button button) { return digitalRead(pinOf(button)) == LOW; }

int Buttons::takeKnobSteps() { return 0; }
