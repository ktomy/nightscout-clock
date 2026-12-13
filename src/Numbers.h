#ifndef NUMBERS_H
#define NUMBERS_H

// Moves `value` from one range to another, in whole numbers: Arduino's map().
inline long mapRange(long value, long fromLow, long fromHigh, long toLow, long toHigh) {
    if (fromHigh == fromLow) {
        return -1;
    }
    return (value - fromLow) * (toHigh - toLow) / (fromHigh - fromLow) + toLow;
}

#endif
