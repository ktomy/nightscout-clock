#include "faces/32x8/BGDisplayFaceSimpleDark.h"

#include "globals.h"
#include "managers/BGDisplayManager.h"

void BGDisplayFaceSimpleDark::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    showDarkReading(
        readings.back(), dataIsOld, 0, 6, TEXT_ALIGNMENT::CENTER, FONT_TYPE::MEDIUM,
        SettingsManager.settings.face_simple_dark.value_color);
}

void BGDisplayFaceSimpleDark::showDarkReading(
    const GlucoseReading& reading, bool dataIsOld, int16_t x, int16_t y, TEXT_ALIGNMENT alignment,
    FONT_TYPE font, DISPLAY_COLOR numberColor) const {
    const uint16_t bandColor = getColorByBGValue(reading);
    const auto level = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    // An urgent number takes the urgent color, so it stays obvious even without a trend arrow.
    const bool urgent = isUrgent(level);
    const uint16_t valueColor = urgent ? bandColor : static_cast<uint16_t>(numberColor);
    DisplayManager.setTextColor(dataIsOld ? getDataOldColor() : valueColor);
    printReading(reading, x, y, alignment, font);

    showTrendArrow(reading, MATRIX_WIDTH - 5, 1, dataIsOld, bandColor);
}
