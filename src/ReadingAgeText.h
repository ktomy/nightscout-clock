#ifndef READINGAGETEXT_H
#define READINGAGETEXT_H

#include <cstdio>
#include <string>

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// A reading can be stamped slightly ahead of this clock. Further ahead than this, the clock does not
// know the time yet, so it does not know the reading's age either.
constexpr long long MAX_READING_CLOCK_SKEW_SECONDS = 5 * 60;

// How long ago the sensor took the reading: whole minutes below an hour, then whole hours, then whole
// days: 3M, 2H, 4D. "?" when the age is not known.
inline std::string readingAgeText(long long secondsAgo) {
    if (secondsAgo < -MAX_READING_CLOCK_SKEW_SECONDS) {
        return "?";
    }
    const long long minutes = secondsAgo > 0 ? secondsAgo / 60 : 0;
    char text[24];
    if (minutes < 60) {
        std::snprintf(text, sizeof(text), "%lldM", minutes);
    } else if (minutes < 24 * 60) {
        std::snprintf(text, sizeof(text), "%lldH", minutes / 60);
    } else {
        std::snprintf(text, sizeof(text), "%lldD", minutes / (24 * 60));
    }
    return text;
}

#endif
