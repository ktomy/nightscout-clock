#ifndef READINGAGETEXT_H
#define READINGAGETEXT_H

#include <string>

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// A reading can be stamped slightly ahead of this clock. Further ahead than this, the clock does not
// know the time yet, so it does not know the reading's age either.
constexpr long long MAX_READING_CLOCK_SKEW_SECONDS = 5 * 60;

// Above this the exact age no longer matters: the wearer has to be checked either way.
constexpr long long MAX_SHOWN_AGE_MINUTES = 30;

// How long ago the sensor took the reading, in whole minutes: 3', and 30+ for anything above 30 minutes.
// "?" when the age is not known.
inline std::string readingAgeText(long long secondsAgo) {
    if (secondsAgo < -MAX_READING_CLOCK_SKEW_SECONDS) {
        return "?";
    }
    const long long minutes = secondsAgo > 0 ? secondsAgo / 60 : 0;
    if (minutes > MAX_SHOWN_AGE_MINUTES) {
        return std::to_string(MAX_SHOWN_AGE_MINUTES) + "+";
    }
    return std::to_string(minutes) + "'";
}

#endif
