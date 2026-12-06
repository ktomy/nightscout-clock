#ifndef GlucoseBands_h
#define GlucoseBands_h

#include <cstdint>

#include "BGDisplayValueText.h"

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

enum class BG_LEVEL : uint8_t {
    INVALID = 0,
    URGENT_LOW = 1,
    WARNING_LOW = 2,
    NORMAL = 3,
    WARNING_HIGH = 4,
    URGENT_HIGH = 5,
};

// The glucose limits from the settings, in mg/dL, and the band a reading falls in. The settings page
// labels them: urgent low up to `urgentLow`, low up to `low`, high from `high`, urgent high from
// `urgentHigh`; in range is between low and high. Urgent high has no upper end: a sensor past its
// range still reads urgent high.
//
// Readings and limits are compared as the clock shows them: whole mg/dL, or tenths of a mmol/L. Two
// mg/dL values can show as the same mmol/L value (180 and 181 both show 10.0), and both then get the
// same band. A limit the settings page stored from a mmol/L entry always shows as the value entered.
struct GlucoseBands {
    int urgentLow = 0;
    int low = 0;
    int high = 0;
    int urgentHigh = 0;
    bool mmol = false;

    // A mg/dL value as it is compared: whole mg/dL, or tenths of a mmol/L.
    int shown(int mgdl) const { return toDisplayTenths(mgdl, mmol); }

    BG_LEVEL level(int sgv) const {
        if (sgv < 1) {
            return BG_LEVEL::INVALID;
        }
        const int value = shown(sgv);
        if (value <= shown(urgentLow)) {
            return BG_LEVEL::URGENT_LOW;
        }
        if (value <= shown(low)) {
            return BG_LEVEL::WARNING_LOW;
        }
        if (value >= shown(urgentHigh)) {
            return BG_LEVEL::URGENT_HIGH;
        }
        if (value >= shown(high)) {
            return BG_LEVEL::WARNING_HIGH;
        }
        return BG_LEVEL::NORMAL;
    }
};

#endif
