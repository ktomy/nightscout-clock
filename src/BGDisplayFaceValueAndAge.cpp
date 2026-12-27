#include "BGDisplayFaceValueAndAge.h"

#include "BGDisplayValueText.h"
#include "ReadingAgeText.h"
#include "globals.h"

void BGDisplayFaceValueAndAge::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& lastReading = readings.back();

    // 10.7, HIGH and LOW are a pixel wider than a three-digit value, so they end a pixel further right.
    const bool wide = (SettingsManager.settings.bg_units == BG_UNIT::MMOLL &&
                       toDisplayTenths(lastReading.sgv, true) >= 100) ||
                      limitText(lastReading.sgv, false) != nullptr;
    showReading(lastReading, wide ? 14 : 13, 6, TEXT_ALIGNMENT::RIGHT, FONT_TYPE::MEDIUM, dataIsOld);

    showTrendArrow(lastReading, 13, 1, dataIsOld);

    // The number and the bars below it change color together.
    DisplayManager.setTextColor(getAgeColor(lastReading, COLOR_WHITE));
    DisplayManager.printText(
        MATRIX_WIDTH + 1, 6, readingAgeText(lastReading.getSecondsAgo()).c_str(), TEXT_ALIGNMENT::RIGHT,
        2);

    drawTimerBlocks(lastReading, MATRIX_WIDTH, 0, 7);
}

// The age changes at the reading's own second, not at the start of the clock's minute.
bool BGDisplayFaceValueAndAge::ticksEverySecond() const { return true; }
