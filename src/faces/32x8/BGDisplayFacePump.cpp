#include "faces/32x8/BGDisplayFacePump.h"

namespace {
constexpr int ICON_HEIGHT = 6;
// clang-format off
const uint8_t PUMP_ICON[] = {
    1, 1, 1, 1, 1, 1, 0,
    1, 3, 3, 3, 3, 1, 0,
    1, 3, 3, 3, 3, 1, 0,
    1, 1, 1, 1, 1, 1, 0,
    1, 0, 1, 1, 0, 1, 0,
    1, 1, 1, 1, 1, 1, 0,
};
// clang-format on
}  // namespace

void BGDisplayFacePump::showValues(const DeviceValues& values, bool old) const {
    showDevice(PUMP_ICON, ICON_HEIGHT, pumpAge(values), values.pump, old);
}
