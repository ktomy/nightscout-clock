#include <Arduino.h>

#include "App.h"
#include "Pins.h"
#include "TlsMemory.h"

// The loop runs the data sources' TLS handshakes, and LibreLinkUp's connections request starts one
// deep in its call chain. The ECDSA check in that handshake overflowed the default 8 KB stack.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

void setup() {
    // Keeps the buzzer silent until Speaker is set up.
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
    Serial.begin(115200);
    TlsMemory::setup();
    App::setup();
}

void loop() { App::loop(); }
