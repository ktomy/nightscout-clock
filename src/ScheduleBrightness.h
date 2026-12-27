#ifndef ScheduleBrightness_h
#define ScheduleBrightness_h

#include "GlucoseBands.h"

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// The brightness of a schedule row, as the Web UI's values: 1-10 for a manual level, 100 and 101 for
// the two automatic modes, 102 for red. `warning` and `urgent` are 0 when the row does not set them.
struct ScheduleBrightness {
    int inRange = 100;
    int warning = 0;
    int urgent = 0;

    static bool isKnown(int value) {
        return (value >= 1 && value <= 10) || (value >= 100 && value <= 102);
    }

    // INVALID stands for no reading, or one too old to show in its glucose color.
    int forLevel(BG_LEVEL level) const {
        switch (level) {
            case BG_LEVEL::URGENT_LOW:
            case BG_LEVEL::URGENT_HIGH:
                return urgent != 0 ? urgent : inRange;
            case BG_LEVEL::WARNING_LOW:
            case BG_LEVEL::WARNING_HIGH:
                return warning != 0 ? warning : inRange;
            default:
                return inRange;
        }
    }
};

#endif
