// Tests that every value and every age fit side by side on the Value and age face.

#include <cassert>
#include <cstdio>
#include <string>

#include "BGDisplayValueText.h"
#include "ReadingAgeText.h"
#include "ValueAndAgeLayout.h"

static void everyValueFitsBesideEveryAge() {
    for (const bool mmol : {false, true}) {
        for (int sgv = 1; sgv <= 600; sgv++) {
            const std::string value = formatReading(sgv, mmol);
            for (const char character : value) {
                assert(tallGlyph(character) != nullptr);
            }
            for (long long minutes = -10; minutes < 3 * 24 * 60; minutes += minutes < 60 ? 1 : 30) {
                for (const bool old : {false, true}) {
                    // A reading counts as old after an hour at the latest.
                    if (!old && minutes > 60) {
                        continue;
                    }
                    const ValueAndAgeLayout layout =
                        layOutValueAndAge(value, readingAgeText(minutes * 60), old);
                    const int valueEnd = layout.valueX + tallTextWidth(value.c_str());
                    const int ageStart = layout.ageLastColumn - ageTextWidth(layout.age) + 1;
                    assert(layout.valueX >= 0);
                    assert(ageStart > valueEnd);
                    assert(layout.ageLastColumn <= (old ? TREND_COLUMN : AGE_LAST_COLUMN));
                    // In mg/dL the age is never shortened.
                    assert(mmol || layout.age == readingAgeText(minutes * 60));
                }
            }
        }
    }
}

static void theMinuteSignGivesWayToAWideValue() {
    assert(layOutValueAndAge("22.2", "9'", false).age == "9'");
    assert(layOutValueAndAge("22.2", "12'", false).age == "12");
    assert(layOutValueAndAge("22.2", "16'", true).age == "16'");
    assert(layOutValueAndAge("22.2", "23h", true).age == "--");
}

int main() {
    everyValueFitsBesideEveryAge();
    theMinuteSignGivesWayToAWideValue();
    std::puts("value and age layout: ok");
    return 0;
}
