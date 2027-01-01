#ifndef BGDisplayValueText_h
#define BGDisplayValueText_h

#include <cmath>
#include <cstdint>
#include <cstdio>

#include "readings/GlucoseUnits.h"
#include "utilities/Common.h"

// Values and deltas are calculated the way Nightscout's main view does it, described in
// docs/NIGHTSCOUT_MMOL_AND_DELTA.md. Rounding is floor(x + 0.5), JavaScript's Math.round: std::round
// would turn -2.5 into -3 where Nightscout shows -2. All maths uses double, as JavaScript does.

// A mg/dL value in mmol/L, rounded to one decimal place.
inline double toMmol(double mgdl) { return std::floor(mgdl / MGDL_PER_MMOL * 10 + 0.5) / 10; }

// A reading's sgv is always raw mg/dL. This value is local to display code: whole mg/dL, or tenths
// of a mmol/L, so readings can be compared the way they are shown. For example, 193 is 107 in mmol/L.
inline int toDisplayTenths(int sgv, bool mmol) {
    if (!mmol) {
        return sgv;
    }
    return (int)std::floor(sgv / MGDL_PER_MMOL * 10 + 0.5);
}

// The on-screen text of a toDisplayTenths() value.
inline string formatDisplayTenths(int tenths, bool mmol) {
    if (!mmol) {
        return to_string(tenths);
    }
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%d.%d", tenths / 10, tenths % 10);
    return buffer;
}

inline string formatReading(int sgv, bool mmol) {
    return formatDisplayTenths(toDisplayTenths(sgv, mmol), mmol);
}

// The text shown at a sensor's limits, as Nightscout's main view does it (updateCurrentSGV in
// lib/client/index.js): 39 mg/dL is LOW and anything above 400 is HIGH. Below 39, where Nightscout
// shows error codes, the clock keeps the number. In the large font HIGH does not fit before the arrow,
// so it is HI.
inline const char* limitText(int sgv, bool largeFont) {
    if (sgv == 39) {
        return "LOW";
    }
    if (sgv > 400) {
        return largeFont ? "HI" : "HIGH";
    }
    return nullptr;
}

// The on-screen text of a reading: LOW or HIGH at the sensor's limits, its value otherwise.
inline string formatShownReading(int sgv, bool mmol, bool largeFont) {
    const char* limit = limitText(sgv, largeFont);
    return limit != nullptr ? limit : formatReading(sgv, mmol);
}

// Surprise mode celebrates a reading shown as exactly 100 mg/dL or 5.6 mmol/L.
inline bool isSurpriseReading(int sgv, bool mmol) {
    return toDisplayTenths(sgv, mmol) == (mmol ? 56 : 100);
}

// A rounded delta with its sign: +5 and -12 in mg/dL, +0.2 and -1.0 in mmol/L. Zero is never -0.
inline string formatDelta(double delta, bool mmol) {
    char value[16];
    snprintf(value, sizeof(value), mmol ? "%.1f" : "%.0f", std::fabs(delta));
    return string(delta < 0 ? "-" : "+") + value;
}

#endif
