#include "faces/32x8/BGDisplayFaceDevice.h"

#include "globals.h"
#include "managers/ServerManager.h"

namespace {
constexpr int AGE_X = 10;
constexpr int BATTERY_BAR_X = 8;
constexpr int BATTERY_BAR_Y = 7;
constexpr int BATTERY_BAR_WIDTH = MATRIX_WIDTH - BATTERY_BAR_X;
}  // namespace

void BGDisplayFaceDevice::showDevice(
    const uint8_t icon[], int iconHeight, const DeviceAge& age, const DeviceBattery& battery,
    bool old) const {
    DisplayManager.drawIndexedSprite(0, 0, icon, ICON_WIDTH, iconHeight, ICON_PALETTE);

    DisplayManager.setTextColor(getValueColor(age.level, COLOR_WHITE, old || !age.known));
    DisplayManager.printText(
        AGE_X, 6, ageText(age, ServerManager.getUtcEpoch()).c_str(), TEXT_ALIGNMENT::LEFT, 2);

    if (battery.kind == BatteryKind::NONE) {
        return;
    }
    const int lit = batteryBarLength(battery, BATTERY_BAR_WIDTH);
    const uint16_t color = getValueColor(battery.level, getBandColor(BG_LEVEL::NORMAL), old);
    // The old-data color can be the gray of the unlit part, which then stays dark.
    const int drawn = old ? lit : BATTERY_BAR_WIDTH;
    for (int i = 0; i < drawn; i++) {
        DisplayManager.drawPixel(BATTERY_BAR_X + i, BATTERY_BAR_Y, i < lit ? color : COLOR_GRAY);
    }
}
