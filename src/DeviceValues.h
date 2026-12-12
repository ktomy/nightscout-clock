#ifndef DeviceValues_h
#define DeviceValues_h

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

// This header stays free of Arduino dependencies so that test/ can compile it on the host.
//
// What a data source knows about the sensor, the pump and the active insulin and carbs, besides the
// readings: only the latest of each, and any of them can be missing. Only Nightscout fills them.

// How close a value is to the limits set in the data source.
enum class DeviceLevel : uint8_t { OK, WARNING, URGENT };

enum class BatteryKind : uint8_t {
    NONE,     // not reported; patch pumps have no battery to report
    PERCENT,  // in DeviceBattery::percent
    VOLTS,    // reported in volts, which tell no percentage; only the level is known
};

// The age of a sensor, cannula or insulin reservoir, as the time it was changed.
struct DeviceAge {
    bool known = false;
    DeviceLevel level = DeviceLevel::OK;
    unsigned long long changedEpoch = 0;
};

struct DeviceBattery {
    BatteryKind kind = BatteryKind::NONE;
    DeviceLevel level = DeviceLevel::OK;
    uint8_t percent = 0;
};

struct DeviceValues {
    DeviceAge sensor;
    DeviceAge cannula;
    DeviceAge insulin;
    DeviceBattery uploader;
    DeviceBattery pump;
    float iob = NAN;  // units of active insulin; NAN when missing
    float cob = NAN;  // grams of active carbs; NAN when missing
    // When the data source last answered; 0 for never.
    unsigned long long updatedEpoch = 0;
};

const char* const MISSING_VALUE_TEXT = "-";

// Nightscout's levels run from -3, none, over 0, info, to 1, warning, and 2, urgent.
inline DeviceLevel deviceLevel(int nightscoutLevel) {
    if (nightscoutLevel >= 2) {
        return DeviceLevel::URGENT;
    }
    return nightscoutLevel == 1 ? DeviceLevel::WARNING : DeviceLevel::OK;
}

// The age the pump face shows: the cannula's, or the insulin's when no cannula change is known.
inline const DeviceAge& pumpAge(const DeviceValues& values) {
    return values.cannula.known ? values.cannula : values.insulin;
}

// Whole hours below a day, days and hours below ten days, then whole days: 14h, 4d1h, 14d. A change
// logged by a phone whose clock is ahead of this one is 0h old.
inline std::string ageText(const DeviceAge& age, unsigned long long nowEpoch) {
    if (!age.known) {
        return MISSING_VALUE_TEXT;
    }
    const unsigned hours = nowEpoch > age.changedEpoch ? (nowEpoch - age.changedEpoch) / 3600 : 0;
    const unsigned days = hours / 24;
    char text[16];
    if (days == 0) {
        std::snprintf(text, sizeof(text), "%uh", hours);
    } else if (days < 10) {
        std::snprintf(text, sizeof(text), "%ud%uh", days, hours % 24);
    } else {
        std::snprintf(text, sizeof(text), "%ud", days);
    }
    return text;
}

// Units with one decimal, or none from 10 units up, which leaves room for three-digit carbs.
inline std::string iobText(float iob) {
    if (std::isnan(iob)) {
        return MISSING_VALUE_TEXT;
    }
    const long tenths = std::lround(iob * 10);
    if (tenths >= 100 || tenths <= -100) {
        return std::to_string(std::lround(iob));
    }
    char text[8];
    const long size = tenths < 0 ? -tenths : tenths;
    std::snprintf(text, sizeof(text), "%s%ld.%ld", tenths < 0 ? "-" : "", size / 10, size % 10);
    return text;
}

// Whole grams.
inline std::string cobText(float cob) {
    return std::isnan(cob) ? MISSING_VALUE_TEXT : std::to_string(std::lround(cob));
}

// How many of `width` pixels of the battery bar are lit: none without a battery, and at least one with
// it. A battery in volts lights them all, so only their color tells its state.
inline int batteryBarLength(const DeviceBattery& battery, int width) {
    if (battery.kind == BatteryKind::NONE) {
        return 0;
    }
    if (battery.kind == BatteryKind::VOLTS || battery.percent >= 100) {
        return width;
    }
    const int length = (battery.percent * width + 50) / 100;
    return length > 0 ? length : 1;
}

// Whether the data source has not answered for longer than `limitMinutes`.
inline bool areDeviceValuesOld(
    const DeviceValues& values, unsigned long long nowEpoch, int limitMinutes) {
    return nowEpoch > values.updatedEpoch + 60ULL * limitMinutes;
}

#endif
