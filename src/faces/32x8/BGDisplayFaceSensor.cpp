#include "faces/32x8/BGDisplayFaceSensor.h"

namespace {
constexpr int ICON_HEIGHT = 7;
// clang-format off
const uint8_t SENSOR_ICON[] = {
    0, 0, 1, 1, 1, 0, 0,
    0, 1, 1, 1, 1, 1, 0,
    1, 1, 0, 0, 0, 1, 1,
    1, 1, 0, 2, 0, 1, 1,
    1, 1, 0, 0, 0, 1, 1,
    0, 1, 1, 1, 1, 1, 0,
    0, 0, 1, 1, 1, 0, 0,
};
// clang-format on
}  // namespace

void BGDisplayFaceSensor::showValues(const DeviceValues& values, bool old) const {
    showDevice(SENSOR_ICON, ICON_HEIGHT, values.sensor, values.uploader, old);
}
