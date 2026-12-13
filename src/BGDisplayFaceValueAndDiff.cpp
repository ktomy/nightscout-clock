#include "BGDisplayFaceValueAndDiff.h"

#include "BGDisplayValueText.h"
#include "globals.h"

void BGDisplayFaceValueAndDiff::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    auto lastReading = readings.back();

    // treating special casse where the value representation is too wide, so we move it one pixel to the
    // right

    // HIGH and LOW are as wide as 22.2, in either unit.
    if ((SettingsManager.settings.bg_units == BG_UNIT::MMOLL &&
         toDisplayTenths(lastReading.sgv, true) >= 100) ||
        limitText(lastReading.sgv, false) != nullptr) {
        showReading(lastReading, 14, 6, TEXT_ALIGNMENT::RIGHT, FONT_TYPE::MEDIUM, dataIsOld);
    } else {
        showReading(lastReading, 13, 6, TEXT_ALIGNMENT::RIGHT, FONT_TYPE::MEDIUM, dataIsOld);
    }

    showTrendArrow(lastReading, 13, 1, dataIsOld);

    std::string diff = getDiff(readings);

    if (dataIsOld) {
        DisplayManager.setTextColor(getDataOldColor());
    } else {
        DisplayManager.setTextColor(COLOR_WHITE);
    }

    DisplayManager.printText(33, 6, diff.c_str(), TEXT_ALIGNMENT::RIGHT, 2);

    // Calculate time since last data update
    int elapsedMinutes = (ServerManager.getUtcEpoch() - lastReading.epoch) / 60;

    // Call timer block function
    drawTimerBlocks(lastReading, MATRIX_WIDTH, 0, 7);
}

std::string BGDisplayFaceValueAndDiff::getDiff(const GlucoseReadings& readings) const {
    const std::string diff = formatDiff(
        readings, SettingsManager.settings.bg_units != BG_UNIT::MGDL, ServerManager.getUtcEpoch());

#ifdef DEBUG_DISPLAY
    DEBUG_PRINTF("SGV Diff: %s", diff.c_str());
#endif

    return std::string(diff.c_str());
}
