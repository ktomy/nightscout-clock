#include "BGDisplayFaceValueAndAge.h"

#include "BGDisplayValueText.h"
#include "ReadingAgeText.h"
#include "ValueAndAgeLayout.h"
#include "globals.h"

void BGDisplayFaceValueAndAge::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& lastReading = readings.back();

    // Always the number, also at the sensor's limits, where the other faces show LOW and HIGH.
    const std::string value =
        formatReading(lastReading.sgv, SettingsManager.settings.bg_units == BG_UNIT::MMOLL);
    const ValueAndAgeLayout layout =
        layOutValueAndAge(value, readingAgeText(lastReading.getSecondsAgo()), dataIsOld);

    const uint16_t valueColor = dataIsOld ? getDataOldColor() : getColorByBGValue(lastReading);
    drawTallText(value.c_str(), layout.font, layout.valueX, 0, [valueColor](int x, int y) {
        DisplayManager.drawPixel(x, y, valueColor, false);
    });

    // The age and the dots below it change color together.
    DisplayManager.setFont(FONT_TYPE::MEDIUM);
    DisplayManager.setTextColor(getAgeColor(lastReading, COLOR_WHITE));
    DisplayManager.printText(layout.ageLastColumn + 2, 6, layout.age.c_str(), TEXT_ALIGNMENT::RIGHT, 2);
    drawAgeDotsUnderArrow(lastReading);

    if (layout.trend == TrendStyle::ARROW) {
        showTrendArrow(lastReading, layout.arrowX, 1, dataIsOld);
    } else if (layout.trend == TrendStyle::DOTS) {
        showTrendVerticalLine(LAST_COLUMN, lastReading.trend, dataIsOld);
    }
}

// The age changes at the reading's own second, not at the start of the clock's minute.
bool BGDisplayFaceValueAndAge::ticksEverySecond() const { return true; }
