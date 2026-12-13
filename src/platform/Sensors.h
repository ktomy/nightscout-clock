#ifndef PLATFORM_SENSORS_H
#define PLATFORM_SENSORS_H

#include <cstdint>

// Each reading returns false when the platform has no such sensor or could not read it; the value is
// then unchanged.
namespace Sensors {
void setup();
// The battery's charge in percent, and the value it was calculated from, for diagnostics.
bool readBattery(uint8_t& percent, uint16_t& raw);
// Whether this clock has a light sensor at all; without one there is no automatic brightness.
bool hasLightSensor();
// The light sensor's share of its full range, 0 to 1023 (see Photocell).
bool readLight(uint16_t& raw);
// Degrees Celsius and percent.
bool readClimate(float& temperature, float& humidity);
}  // namespace Sensors

#endif
