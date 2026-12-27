#ifndef VALUEANDAGELAYOUT_H
#define VALUEANDAGELAYOUT_H

#include <initializer_list>
#include <string>

#include "TallText.h"

// Where the Value and age face puts its parts.
// This header stays free of Arduino dependencies so that test/ can compile it on the host.

enum class TrendStyle {
    ARROW,  // the arrow, or the X of old data
    DOTS,   // the colored dots in the last column
    NONE,
};

struct ValueAndAgeLayout {
    TallFont font;
    int valueX;
    TrendStyle trend;
    int arrowX;  // only for TrendStyle::ARROW
    std::string age;
    int ageLastColumn;
};

constexpr int LAST_COLUMN = 31;
constexpr int TREND_ARROW_WIDTH = 5;
// The value ends here, or further right when it is wider, so the arrow mostly stays in one place.
constexpr int VALUE_LAST_COLUMN = 17;

// Width in pixels of an age in the medium font, whose digits and letters are 3 wide and ' is 1 wide.
inline int ageTextWidth(const std::string& age) {
    int width = 0;
    for (const char character : age) {
        width += (character == '\'' ? 1 : 3) + (width > 0 ? 1 : 0);
    }
    return width;
}

// The value, a trend arrow and the age, one dark column apart. The digits are wide when the three fit
// so, and narrow otherwise. Two-digit minutes have no room for their '.
inline ValueAndAgeLayout layOutValueAndAge(const std::string& value, std::string age, bool dataIsOld) {
    const std::string fullAge = age;
    if (age.size() == 3 && age.back() == '\'') {
        age.pop_back();
    }
    for (const TallFont font : {TallFont::WIDE, TallFont::NARROW}) {
        const int width = tallTextWidth(value.c_str(), font);
        const int valueX = width > VALUE_LAST_COLUMN + 1 ? 0 : VALUE_LAST_COLUMN + 1 - width;
        const int arrowX = valueX + width + 1;
        if (arrowX + TREND_ARROW_WIDTH + 1 + ageTextWidth(age) <= LAST_COLUMN + 1) {
            return ValueAndAgeLayout{font, valueX, TrendStyle::ARROW, arrowX, age, LAST_COLUMN};
        }
    }

    // From 20.0 mmol/L with two-digit minutes the trend is dots, and an age of 10 hours or more takes
    // the place of the X.
    const TallFont font =
        tallTextWidth(value.c_str(), TallFont::WIDE) + 1 + ageTextWidth(fullAge) <= LAST_COLUMN + 1 &&
                dataIsOld
            ? TallFont::WIDE
            : TallFont::NARROW;
    return dataIsOld ? ValueAndAgeLayout{font, 0, TrendStyle::NONE, 0, fullAge, LAST_COLUMN}
                     : ValueAndAgeLayout{font, 0, TrendStyle::DOTS, 0, fullAge, LAST_COLUMN - 2};
}

#endif
