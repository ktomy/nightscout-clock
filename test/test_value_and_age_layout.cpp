// Tests that every value and every age fit side by side on the Value and age face.

#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <string>

#include "BGDisplayValueText.h"
#include "ReadingAgeText.h"
#include "ValueAndAgeLayout.h"

static void everyValueFitsBesideEveryAge() {
    for (const bool mmol : {false, true}) {
        for (int sgv = 1; sgv <= 600; sgv++) {
            const std::string value = formatReading(sgv, mmol);
            for (const char character : value) {
                assert(tallGlyph(character, TallFont::WIDE) != nullptr);
            }
            for (long long minutes = -10; minutes < 3 * 24 * 60; minutes += minutes < 60 ? 1 : 30) {
                for (const bool old : {false, true}) {
                    // A reading counts as old after an hour at the latest.
                    if (!old && minutes > 60) {
                        continue;
                    }
                    const ValueAndAgeLayout layout =
                        layOutValueAndAge(value, readingAgeText(minutes * 60), old);
                    const int valueEnd = layout.valueX + tallTextWidth(value.c_str(), layout.font);
                    const int ageStart = layout.ageLastColumn - ageTextWidth(layout.age) + 1;
                    assert(layout.valueX >= 0);
                    if (layout.trend == TrendStyle::ARROW) {
                        assert(layout.arrowX > valueEnd);
                        assert(ageStart > layout.arrowX + TREND_ARROW_WIDTH);
                    } else {
                        assert(ageStart > valueEnd);
                    }
                    assert(layout.ageLastColumn <= LAST_COLUMN);
                    if (layout.trend == TrendStyle::DOTS) {
                        assert(layout.ageLastColumn < LAST_COLUMN - 1);
                    }
                    // A current reading always shows its trend, and in mg/dL as the arrow up to 30
                    // minutes.
                    assert(old || layout.trend != TrendStyle::NONE);
                    assert(old || mmol || minutes > 30 || layout.trend == TrendStyle::ARROW);
                }
            }
        }
    }
}

static void digitsAreWideUnlessTheArrowNeedsTheRoom() {
    assert(layOutValueAndAge("124", "2'", false).font == TallFont::WIDE);
    assert(layOutValueAndAge("188", "12'", false).font == TallFont::WIDE);
    assert(layOutValueAndAge("243", "9'", false).font == TallFont::WIDE);
    assert(layOutValueAndAge("243", "12'", false).font == TallFont::NARROW);
}

static void ageSignsGiveWayToTheTrend() {
    assert(layOutValueAndAge("124", "9'", false).age == "9'");
    assert(layOutValueAndAge("124", "12'", false).age == "12");
    assert(layOutValueAndAge("22.2", "12'", false).trend == TrendStyle::DOTS);
    assert(layOutValueAndAge("22.2", "12'", false).age == "12'");
    assert(layOutValueAndAge("222", "30+", true).age == "30+");
    assert(layOutValueAndAge("22.2", "30+", true).age == "30+");
    assert(layOutValueAndAge("222", "30+", false).trend == TrendStyle::DOTS);
    assert(layOutValueAndAge("222", "30+", false).age == "30+");
    assert(layOutValueAndAge("22.2", "30+", false).age == "30");
}

int main() {
    everyValueFitsBesideEveryAge();
    digitsAreWideUnlessTheArrowNeedsTheRoom();
    ageSignsGiveWayToTheTrend();
    std::puts("value and age layout: ok");
    return 0;
}
