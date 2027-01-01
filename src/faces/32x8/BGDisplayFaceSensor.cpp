#include "faces/32x8/BGDisplayFaceSensor.h"

static const int ICON_HEIGHT = 7;
// clang-format off
static const uint8_t SENSOR_ICON[] = {
    0, 0, 1, 1, 1, 0, 0,
    0, 1, 1, 1, 1, 1, 0,
    1, 1, 0, 0, 0, 1, 1,
    1, 1, 0, 2, 0, 1, 1,
    1, 1, 0, 0, 0, 1, 1,
    0, 1, 1, 1, 1, 1, 0,
    0, 0, 1, 1, 1, 0, 0,
};
// clang-format on

void BGDisplayFaceSensor::showValues(DeviceValues values, bool old) {
    showDevice(SENSOR_ICON, ICON_HEIGHT, values.sensor, values.uploader, old);
}
