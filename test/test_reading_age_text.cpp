// Tests how the Value and age face turns a reading's age into text.

#include <cassert>
#include <cstdio>

#include "ReadingAgeText.h"

static const long long MINUTE = 60;

static void minutesAreRoundedDown() {
    assert(readingAgeText(0) == "0'");
    assert(readingAgeText(MINUTE - 1) == "0'");
    assert(readingAgeText(MINUTE) == "1'");
    assert(readingAgeText(16 * MINUTE) == "16'");
    assert(readingAgeText(31 * MINUTE - 1) == "30'");
}

static void above30MinutesTheAgeStopsCounting() {
    assert(readingAgeText(31 * MINUTE) == "30+");
    assert(readingAgeText(60 * MINUTE) == "30+");
    assert(readingAgeText(12 * 24 * 60 * MINUTE) == "30+");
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
    above30MinutesTheAgeStopsCounting();
    aReadingSlightlyAheadIsNew();
    anUnknownTimeIsAQuestionMark();
    std::puts("reading age text: ok");
    return 0;
}
