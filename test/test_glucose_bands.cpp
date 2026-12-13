// Tests the glucose band a reading falls in, against the limits as the settings page labels them:
// urgent low up to, low up to, high from, urgent high from.

#include <cassert>
#include <cmath>
#include <cstdio>

#include "readings/GlucoseBands.h"

// A limit entered in mmol/L, stored the way the settings page stores it (web/src/js/schema.js
// textToMgdl).
static int storedMgdl(double mmol) { return (int)std::floor(mmol * MGDL_PER_MMOL + 0.5); }

static GlucoseBands mmolBands(double urgentLow, double low, double high, double urgentHigh) {
    GlucoseBands bands;
    bands.urgentLow = storedMgdl(urgentLow);
    bands.low = storedMgdl(low);
    bands.high = storedMgdl(high);
    bands.urgentHigh = storedMgdl(urgentHigh);
    bands.mmol = true;
    return bands;
}

static void testMgdlLimitsStartTheirBand() {
    GlucoseBands bands;
    bands.urgentLow = 55;
    bands.low = 70;
    bands.high = 180;
    bands.urgentHigh = 250;

    assert(bands.level(55) == BG_LEVEL::URGENT_LOW);
    assert(bands.level(56) == BG_LEVEL::WARNING_LOW);
    assert(bands.level(70) == BG_LEVEL::WARNING_LOW);
    assert(bands.level(71) == BG_LEVEL::NORMAL);
    assert(bands.level(179) == BG_LEVEL::NORMAL);
    assert(bands.level(180) == BG_LEVEL::WARNING_HIGH);
    assert(bands.level(249) == BG_LEVEL::WARNING_HIGH);
    assert(bands.level(250) == BG_LEVEL::URGENT_HIGH);
    assert(bands.level(401) == BG_LEVEL::URGENT_HIGH);
    assert(bands.level(1) == BG_LEVEL::URGENT_LOW);
    assert(bands.level(0) == BG_LEVEL::INVALID);
    assert(bands.level(402) == BG_LEVEL::URGENT_HIGH);
    assert(bands.level(450) == BG_LEVEL::URGENT_HIGH);
}

// Every reading the clock shows as the same mmol/L value is in the same band.
static void testSameShownValueSameBand() {
    for (int highTenths = 41; highTenths <= 299; highTenths++) {
        const GlucoseBands bands = mmolBands(3.0, 3.9, highTenths / 10.0, 30.0);
        int previous = -1;
        BG_LEVEL previousLevel = BG_LEVEL::INVALID;
        for (int sgv = 36; sgv <= 401; sgv++) {
            const int shown = toDisplayTenths(sgv, true);
            const BG_LEVEL level = bands.level(sgv);
            if (shown == previous) {
                assert(level == previousLevel);
            }
            previous = shown;
            previousLevel = level;
        }
    }
}

// A limit entered in mmol/L starts its band at exactly the value entered, for every value the page
// allows.
static void testMmolLimitsStartTheirBand() {
    for (int tenths = 21; tenths <= 298; tenths++) {
        const GlucoseBands high = mmolBands(1.0, 2.0, tenths / 10.0, 29.9);
        const GlucoseBands low = mmolBands(2.0, tenths / 10.0, 29.8, 29.9);
        for (int sgv = 36; sgv <= 401; sgv++) {
            const int shown = toDisplayTenths(sgv, true);
            if (shown >= tenths && shown < 299) {
                assert(high.level(sgv) == BG_LEVEL::WARNING_HIGH);
            } else if (shown < tenths && shown > 20) {
                assert(high.level(sgv) == BG_LEVEL::NORMAL);
            }
            if (shown > 20 && shown <= tenths) {
                assert(low.level(sgv) == BG_LEVEL::WARNING_LOW);
            } else if (shown > tenths && shown < 298) {
                assert(low.level(sgv) == BG_LEVEL::NORMAL);
            }
        }
    }
}

// The settings from the bug report: high from 10.0 showed 10.0 green for 180 mg/dL and yellow for 181.
static void testReportedSettings() {
    const GlucoseBands bands = mmolBands(3.0, 3.9, 10.0, 13.9);
    assert(toDisplayTenths(180, true) == 100 && toDisplayTenths(181, true) == 100);
    assert(bands.level(179) == BG_LEVEL::NORMAL);
    assert(bands.level(180) == BG_LEVEL::WARNING_HIGH);
    assert(bands.level(181) == BG_LEVEL::WARNING_HIGH);

    const GlucoseBands from101 = mmolBands(3.0, 3.9, 10.1, 13.9);
    assert(from101.level(181) == BG_LEVEL::NORMAL);
    assert(from101.level(182) == BG_LEVEL::WARNING_HIGH);

    assert(toDisplayTenths(70, true) == 39 && toDisplayTenths(71, true) == 39);
    assert(bands.level(70) == BG_LEVEL::WARNING_LOW);
    assert(bands.level(71) == BG_LEVEL::WARNING_LOW);
    assert(bands.level(72) == BG_LEVEL::NORMAL);
}

int main() {
    testMgdlLimitsStartTheirBand();
    testSameShownValueSameBand();
    testMmolLimitsStartTheirBand();
    testReportedSettings();
    printf("All glucose band tests passed.\n");
    return 0;
}
