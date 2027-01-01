#ifndef GLUCOSEDELTA_H
#define GLUCOSEDELTA_H

#include <cmath>
#include <cstdint>

#include "readings/BGDisplayValueText.h"
#include "readings/GlucoseReadings.h"
#include "utilities/Common.h"

// The change between readings, the way Nightscout's main view calculates it, described in
// docs/NIGHTSCOUT_MMOL_AND_DELTA.md.

// Readings are grouped into buckets this wide, centred on the newest reading and every 5 minutes before.
constexpr int64_t DELTA_BUCKET_SECONDS = 5 * 60;
constexpr int DELTA_BUCKET_COUNT = 4;
// A reading at or below this is an error code or LOW, not a value to compare.
constexpr int DELTA_MIN_VALID_SGV = 39;
// A change across a longer gap is scaled to 5 minutes.
constexpr double DELTA_MAX_UNSCALED_MINUTES = 9;

struct DeltaResult {
    bool valid;
    double mgdl;
    double mmol;
    bool interpolated;
};

// Nightscout's delta for readings at epoch seconds, ignoring readings later than nowEpoch. mgdl is a
// whole number and mmol has one decimal place.
inline DeltaResult calculateDelta(const GlucoseReadings& readings, int64_t nowEpoch) {
    DeltaResult none = {false, 0, 0, false};

    bool hasAnchor = false;
    int64_t anchor = 0;
    for (GlucoseReading reading : readings) {
        int64_t epoch = (int64_t)reading.epoch;
        if (epoch <= nowEpoch && (!hasAnchor || epoch > anchor)) {
            anchor = epoch;
            hasAnchor = true;
        }
    }
    if (!hasAnchor) {
        return none;
    }

    double sums[DELTA_BUCKET_COUNT] = {};
    int counts[DELTA_BUCKET_COUNT] = {};
    int64_t times[DELTA_BUCKET_COUNT] = {};
    for (GlucoseReading reading : readings) {
        int64_t epoch = (int64_t)reading.epoch;
        if (epoch > nowEpoch || reading.sgv <= DELTA_MIN_VALID_SGV) {
            continue;
        }
        // Both ends of a bucket are inclusive, and a reading on a boundary goes in the newer bucket.
        for (int i = 0; i < DELTA_BUCKET_COUNT; i++) {
            int64_t centre = anchor - i * DELTA_BUCKET_SECONDS;
            if (epoch >= centre - DELTA_BUCKET_SECONDS / 2 &&
                epoch <= centre + DELTA_BUCKET_SECONDS / 2) {
                if (counts[i] == 0 || epoch > times[i]) {
                    times[i] = epoch;
                }
                sums[i] += reading.sgv;
                counts[i]++;
                break;
            }
        }
    }

    if (counts[0] == 0) {
        return none;
    }
    int previous = 1;
    while (previous < DELTA_BUCKET_COUNT && counts[previous] == 0) {
        previous++;
    }
    if (previous == DELTA_BUCKET_COUNT) {
        return none;
    }

    // Keep the order of operations from Nightscout, so floating-point results match.
    double recentMean = sums[0] / counts[0];
    double previousMean = sums[previous] / counts[previous];
    double absolute = recentMean - previousMean;
    double elapsedMins = (times[0] - times[previous]) / 60.0;
    bool interpolated = elapsedMins > DELTA_MAX_UNSCALED_MINUTES;
    double mean5MinsAgo = interpolated ? recentMean - absolute / elapsedMins * 5 : recentMean - absolute;

    return {
        true,
        std::floor(recentMean - mean5MinsAgo + 0.5),
        std::floor((toMmol(recentMean) - toMmol(mean5MinsAgo)) * 10 + 0.5) / 10,
        interpolated,
    };
}

// The delta text for readings at epoch seconds: "?" when Nightscout would show no delta, or when the
// delta needs three digits and does not fit on the screen, from 100 mg/dL or 10.0 mmol/L.
inline string formatDiff(const GlucoseReadings& readings, bool mmol, int64_t nowEpoch) {
    DeltaResult delta = calculateDelta(readings, nowEpoch);
    if (!delta.valid) {
        return "?";
    }
    double value = mmol ? delta.mmol : delta.mgdl;
    if (std::fabs(value) >= (mmol ? 10.0 : 100.0)) {
        return "?";
    }
    return formatDelta(value, mmol);
}

#endif  // GLUCOSEDELTA_H
