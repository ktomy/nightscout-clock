#ifndef GLUCOSEREADING_H
#define GLUCOSEREADING_H

#include "enums.h"
#include "platform/System.h"
#include "utilities/Common.h"

struct GlucoseReading {
public:
    int sgv;
    BG_TREND trend;
    unsigned long long epoch;

    int getSecondsAgo() const { return System::now() - epoch; }

    bool isEmpty() const { return sgv == 0 && trend == BG_TREND::NONE && epoch == 0; }

    string toString() const {
        return to_string(sgv) + "," + ::toString(trend) + "," + to_string(epoch) + "(" +
               to_string(getSecondsAgo()) + ")";
    }
};

// For sorting readings by their time.
inline bool isEarlier(GlucoseReading a, GlucoseReading b) { return a.epoch < b.epoch; }

#endif  // GLUCOSEREADING_H
