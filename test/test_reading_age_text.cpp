// Tests how the Value and age face turns a reading's age into text.

#include <cassert>
#include <cstdio>

#include "ReadingAgeText.h"

static const long long MINUTE = 60;
static const long long HOUR = 60 * MINUTE;
static const long long DAY = 24 * HOUR;

static void minutesAreRoundedDown() {
    assert(readingAgeText(0) == "0M");
    assert(readingAgeText(MINUTE - 1) == "0M");
    assert(readingAgeText(MINUTE) == "1M");
    assert(readingAgeText(16 * MINUTE) == "16M");
    assert(readingAgeText(HOUR - 1) == "59M");
}

static void hoursThenDaysFollow() {
    assert(readingAgeText(HOUR) == "1H");
    assert(readingAgeText(2 * HOUR - 1) == "1H");
    assert(readingAgeText(DAY - 1) == "23H");
    assert(readingAgeText(DAY) == "1D");
    assert(readingAgeText(12 * DAY) == "12D");
}

static void aReadingSlightlyAheadIsNew() {
    assert(readingAgeText(-1) == "0M");
    assert(readingAgeText(-5 * MINUTE) == "0M");
}

static void anUnknownTimeIsAQuestionMark() {
    assert(readingAgeText(-5 * MINUTE - 1) == "?");
    assert(readingAgeText(-1800000000LL) == "?");
}

int main() {
    minutesAreRoundedDown();
    hoursThenDaysFollow();
    aReadingSlightlyAheadIsNew();
    anUnknownTimeIsAQuestionMark();
    std::puts("reading age text: ok");
    return 0;
}
