#ifndef BrightnessValue_h
#define BrightnessValue_h

#include <cstring>
#include <string>

// A brightness the middle button can select, by the name the HTTP API uses for it: "off", "red",
// "min", "10" to "100" in steps of 10, "auto_linear" or "auto_dimmed".
struct BrightnessValue {
    enum Kind { OFF, MANUAL, AUTO_LINEAR, AUTO_DIMMED, RED };

    BrightnessValue(Kind kind = OFF, int level = 0) : kind(kind), level(level) {}

    Kind kind;
    // For MANUAL: 0 is "min", 1 to 10 are "10" to "100".
    int level;
};

inline bool parseBrightnessValue(const char* text, BrightnessValue& value) {
    if (text == nullptr) {
        return false;
    }
    if (strcmp(text, "off") == 0) {
        value = {BrightnessValue::OFF, 0};
        return true;
    }
    if (strcmp(text, "red") == 0) {
        value = {BrightnessValue::RED, 0};
        return true;
    }
    if (strcmp(text, "min") == 0) {
        value = {BrightnessValue::MANUAL, 0};
        return true;
    }
    if (strcmp(text, "auto_linear") == 0) {
        value = {BrightnessValue::AUTO_LINEAR, 0};
        return true;
    }
    if (strcmp(text, "auto_dimmed") == 0) {
        value = {BrightnessValue::AUTO_DIMMED, 0};
        return true;
    }
    for (int level = 1; level <= 10; level++) {
        if (std::to_string(level * 10) == text) {
            value = {BrightnessValue::MANUAL, level};
            return true;
        }
    }
    return false;
}

inline std::string brightnessValueName(const BrightnessValue& value) {
    switch (value.kind) {
        case BrightnessValue::OFF:
            return "off";
        case BrightnessValue::AUTO_LINEAR:
            return "auto_linear";
        case BrightnessValue::AUTO_DIMMED:
            return "auto_dimmed";
        case BrightnessValue::RED:
            return "red";
        case BrightnessValue::MANUAL:
            break;
    }
    return value.level <= 0 ? "min" : std::to_string(value.level * 10);
}

#endif
