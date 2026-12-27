#ifndef VALUEANDAGELAYOUT_H
#define VALUEANDAGELAYOUT_H

#include <string>

#include "TallText.h"

// Where the Value and age face puts its parts.
// This header stays free of Arduino dependencies so that test/ can compile it on the host.

struct ValueAndAgeLayout {
    int valueX;
    std::string age;
    int ageLastColumn;
};

// The value ends here, two dark columns more than it needs before the age, so that the two do not read
// as one number. A wider one starts at column 0 and ends further right.
constexpr int VALUE_LAST_COLUMN = 17;
constexpr int AGE_FIRST_COLUMN = 21;
constexpr int AGE_LAST_COLUMN = 29;
constexpr int TREND_COLUMN = 31;

// Width in pixels of an age in the medium font, whose digits and letters are 3 wide and ' is 1 wide.
inline int ageTextWidth(const std::string& age) {
    int width = 0;
    for (const char character : age) {
        width += (character == '\'' ? 1 : 3) + (width > 0 ? 1 : 0);
    }
    return width;
}

// Values of 20.0 mmol/L and up reach into the age's columns. An old reading has no trend, so its age can
// use that column; otherwise the minute sign gives way.
inline ValueAndAgeLayout layOutValueAndAge(const std::string& value, std::string age, bool dataIsOld) {
    const int valueWidth = tallTextWidth(value.c_str());
    const int valueX = valueWidth > VALUE_LAST_COLUMN + 1 ? 0 : VALUE_LAST_COLUMN + 1 - valueWidth;
    const int ageStart = valueX + valueWidth + 1;

    int lastColumn = AGE_LAST_COLUMN;
    if (dataIsOld && ageStart + ageTextWidth(age) - 1 > lastColumn) {
        lastColumn = TREND_COLUMN;
    }
    if (ageStart + ageTextWidth(age) - 1 > lastColumn) {
        if (age.back() == '\'') {
            age.pop_back();
        } else {
            age = "--";  // 10 hours or more beside such a value: long out of date
        }
    }
    return ValueAndAgeLayout{valueX, age, lastColumn};
}

#endif
