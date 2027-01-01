#include "faces/32x8/BGDisplayFacePump.h"

static const int ICON_HEIGHT = 6;
// clang-format off
static const uint8_t PUMP_ICON[] = {
    1, 1, 1, 1, 1, 1, 0,
    1, 3, 3, 3, 3, 1, 0,
    1, 3, 3, 3, 3, 1, 0,
    1, 1, 1, 1, 1, 1, 0,
    1, 0, 1, 1, 0, 1, 0,
    1, 1, 1, 1, 1, 1, 0,
};
// clang-format on

void BGDisplayFacePump::showValues(DeviceValues values, bool old) {
    showDevice(PUMP_ICON, ICON_HEIGHT, pumpAge(values), values.pump, old);
}
