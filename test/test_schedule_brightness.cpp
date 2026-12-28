// Tests the brightness a schedule row gives each glucose band.

#include <cassert>
#include <cstdio>

#include "ScheduleBrightness.h"

static void testEachBandTakesItsBrightness() {
    ScheduleBrightness brightness;
    brightness.inRange = 2;
    brightness.warning = 5;
    brightness.urgent = 8;

    assert(brightness.forLevel(BG_LEVEL::NORMAL) == 2);
    assert(brightness.forLevel(BG_LEVEL::WARNING_LOW) == 5);
    assert(brightness.forLevel(BG_LEVEL::WARNING_HIGH) == 5);
    assert(brightness.forLevel(BG_LEVEL::URGENT_LOW) == 8);
    assert(brightness.forLevel(BG_LEVEL::URGENT_HIGH) == 8);
    assert(brightness.forLevel(BG_LEVEL::INVALID) == 2);
}

static void testUnsetBandsFollowInRange() {
    ScheduleBrightness brightness;
    brightness.inRange = 102;
    assert(brightness.forLevel(BG_LEVEL::WARNING_HIGH) == 102);
    assert(brightness.forLevel(BG_LEVEL::URGENT_LOW) == 102);

    // Urgent does not take over the warning brightness.
    brightness.warning = 6;
    assert(brightness.forLevel(BG_LEVEL::WARNING_LOW) == 6);
    assert(brightness.forLevel(BG_LEVEL::URGENT_LOW) == 102);
}

static void testKnownValues() {
    for (int value : {1, 10, 100, 101, 102}) {
        assert(ScheduleBrightness::isKnown(value));
    }
    for (int value : {-1, 0, 11, 99, 103}) {
        assert(!ScheduleBrightness::isKnown(value));
    }
}

int main() {
    testEachBandTakesItsBrightness();
    testUnsetBandsFollowInRange();
    testKnownValues();
    printf("schedule brightness: ok\n");
    return 0;
}
