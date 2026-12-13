#include "platform/Console.h"

#include <Arduino.h>

void Console::write(const char* text, size_t length) {
    Serial.write(reinterpret_cast<const uint8_t*>(text), length);
}

int Console::read() { return Serial.available() > 0 ? Serial.read() : -1; }
