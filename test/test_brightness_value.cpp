// Tests the brightness names of the HTTP API: every step of the middle button has one, and only
// those names are accepted.

#include <cassert>
#include <cstdio>
#include <string>

#include "managers/BrightnessValue.h"

static void roundTrip(const std::string& name) {
    BrightnessValue value;
    assert(parseBrightnessValue(name.c_str(), value));
    assert(brightnessValueName(value) == name);
}

// In the order the middle button selects them.
static void everyButtonStepHasAName() {
    roundTrip("red");
    roundTrip("min");
    for (int percent = 10; percent <= 100; percent += 10) {
        roundTrip(std::to_string(percent));
    }
    roundTrip("auto_linear");
    roundTrip("auto_dimmed");
    roundTrip("off");
}

static void namesMapToTheButtonSteps() {
    BrightnessValue value;
    assert(parseBrightnessValue("min", value));
    assert(value.kind == BrightnessValue::MANUAL && value.level == 0);
    assert(parseBrightnessValue("100", value));
    assert(value.kind == BrightnessValue::MANUAL && value.level == 10);
    assert(parseBrightnessValue("off", value));
    assert(value.kind == BrightnessValue::OFF);
    assert(parseBrightnessValue("auto_dimmed", value));
    assert(value.kind == BrightnessValue::AUTO_DIMMED);
    assert(parseBrightnessValue("red", value));
    assert(value.kind == BrightnessValue::RED);
}

static void otherValuesAreRejected() {
    const char* invalid[] = {"", "0", "5", "15", "110", "1", "101", "auto", "OFF", " 10", "10%", "RED"};
    for (const char* name : invalid) {
        BrightnessValue value;
        assert(!parseBrightnessValue(name, value));
    }
    BrightnessValue value;
    assert(!parseBrightnessValue(nullptr, value));
}

int main() {
    everyButtonStepHasAName();
    namesMapToTheButtonSteps();
    otherValuesAreRejected();
    std::puts("brightness value tests passed");
    return 0;
}
