#include "faces/32x8/BGDisplayFaceIobCob.h"

#include "globals.h"
#include "utilities/Common.h"

namespace {
constexpr int SMALL_ICON_WIDTH = 3;
constexpr int SMALL_ICON_HEIGHT = 5;
constexpr int SMALL_ICON_Y = 1;
// Text aligned right to this column ends in the last one, as each glyph has an empty column after it.
constexpr int RIGHT_EDGE = MATRIX_WIDTH + 1;
// clang-format off
const uint8_t INSULIN_ICON[] = {
    0, 3, 0,
    0, 3, 0,
    3, 3, 3,
    3, 3, 3,
    0, 3, 0,
};
const uint8_t CARBS_ICON[] = {
    4, 0, 4,
    4, 4, 4,
    0, 4, 0,
    0, 4, 0,
    0, 4, 0,
};
// clang-format on
}  // namespace

void BGDisplayFaceIobCob::showValues(const DeviceValues& values, bool old) const {
    DisplayManager.drawIndexedSprite(
        0, SMALL_ICON_Y, INSULIN_ICON, SMALL_ICON_WIDTH, SMALL_ICON_HEIGHT, ICON_PALETTE);
    DisplayManager.setTextColor(
        getValueColor(DeviceLevel::OK, COLOR_WHITE, old || std::isnan(values.iob)));
    DisplayManager.printText(
        SMALL_ICON_WIDTH + 1, 6, iobText(values.iob).c_str(), TEXT_ALIGNMENT::LEFT, 2);

    const string carbs = cobText(values.cob);
    const int carbsIconX = RIGHT_EDGE - static_cast<int>(DisplayManager.getTextWidth(carbs.c_str(), 2)) -
                           SMALL_ICON_WIDTH - 1;
    DisplayManager.drawIndexedSprite(
        carbsIconX, SMALL_ICON_Y, CARBS_ICON, SMALL_ICON_WIDTH, SMALL_ICON_HEIGHT, ICON_PALETTE);
    DisplayManager.setTextColor(
        getValueColor(DeviceLevel::OK, COLOR_WHITE, old || std::isnan(values.cob)));
    DisplayManager.printText(RIGHT_EDGE, 6, carbs.c_str(), TEXT_ALIGNMENT::RIGHT, 2);
}
