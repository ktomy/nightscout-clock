#include "BGDisplayFaceValueAndAge.h"

#include "BGDisplayValueText.h"
#include "ReadingAgeText.h"
#include "TallText.h"
#include "globals.h"

namespace {
// The value ends at column 15, and the arrow and the age share the rest.
constexpr int VALUE_RIGHT = 16;
constexpr int ARROW_X = 17;
constexpr int AGE_X = 23;
}  // namespace

void BGDisplayFaceValueAndAge::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& lastReading = readings.back();

    // Always the number, also at the sensor's limits, where the other faces show LOW and HIGH.
    const std::string value =
        formatReading(lastReading.sgv, SettingsManager.settings.bg_units == BG_UNIT::MMOLL);
    const uint16_t valueColor = dataIsOld ? getDataOldColor() : getColorByBGValue(lastReading);
    drawTallText(
        value.c_str(), VALUE_RIGHT - tallTextWidth(value.c_str()), 0,
        [valueColor](int x, int y) { DisplayManager.drawPixel(x, y, valueColor, false); });

    // The age and the bars below it change color together.
    const std::string age = readingAgeText(lastReading.getSecondsAgo());
    DisplayManager.setFont(FONT_TYPE::MEDIUM);
    DisplayManager.setTextColor(getAgeColor(lastReading, COLOR_WHITE));
    DisplayManager.printText(MATRIX_WIDTH + 1, 6, age.c_str(), TEXT_ALIGNMENT::RIGHT, 2);

    // An age of 10 hours or more takes the place of the X; the value's color still marks it as old.
    if (MATRIX_WIDTH + 1 - DisplayManager.getTextWidth(age.c_str(), 2) >= AGE_X) {
        showTrendArrow(lastReading, ARROW_X, 1, dataIsOld);
    }

    drawTimerBlocks(lastReading, MATRIX_WIDTH - ARROW_X, ARROW_X, 7);
}

// The age changes at the reading's own second, not at the start of the clock's minute.
bool BGDisplayFaceValueAndAge::ticksEverySecond() const { return true; }
