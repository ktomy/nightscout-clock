// Tests how the Value and age face turns a reading's age into text.

#include <cassert>
#include <cstdio>

#include "ReadingAgeText.h"

static const long long MINUTE = 60;
static const long long HOUR = 60 * MINUTE;
static const long long DAY = 24 * HOUR;

static void minutesAreRoundedDown() {
    assert(readingAgeText(0) == "0'");
    assert(readingAgeText(MINUTE - 1) == "0'");
    assert(readingAgeText(MINUTE) == "1'");
    assert(readingAgeText(16 * MINUTE) == "16'");
    assert(readingAgeText(HOUR - 1) == "59'");
}

static void hoursThenDaysFollow() {
    assert(readingAgeText(HOUR) == "1h");
    assert(readingAgeText(2 * HOUR - 1) == "1h");
    assert(readingAgeText(DAY - 1) == "23h");
    assert(readingAgeText(DAY) == "1d");
    assert(readingAgeText(12 * DAY) == "12d");
}

static void aReadingSlightlyAheadIsNew() {
    assert(readingAgeText(-1) == "0'");
    assert(readingAgeText(-5 * MINUTE) == "0'");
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
