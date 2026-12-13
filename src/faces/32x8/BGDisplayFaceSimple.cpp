#include "faces/32x8/BGDisplayFaceSimple.h"

#include "globals.h"

void BGDisplayFaceSimple::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    auto lastReading = readings.back();
    showReading(lastReading, 0, 6, TEXT_ALIGNMENT::CENTER, FONT_TYPE::MEDIUM, dataIsOld);

    // show arrow in the right part of the screen
    showTrendArrow(lastReading, MATRIX_WIDTH - 5, 1, dataIsOld);

    // Call timer block function
    drawTimerBlocks(lastReading, MATRIX_WIDTH, 0, 7);
}
