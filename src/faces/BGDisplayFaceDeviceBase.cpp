#include "faces/BGDisplayFaceDeviceBase.h"

#include "globals.h"
#include "managers/BGSourceManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"

namespace {
constexpr int AGE_X = 10;
constexpr int BATTERY_BAR_X = 8;
constexpr int BATTERY_BAR_Y = 7;
constexpr int BATTERY_BAR_WIDTH = MATRIX_WIDTH - BATTERY_BAR_X;
}  // namespace

const uint16_t BGDisplayFaceDeviceBase::ICON_PALETTE[] = {
    COLOR_WHITE, COLOR_GREEN, COLOR_CYAN, COLOR_YELLOW};

void BGDisplayFaceDeviceBase::showReadings(
    const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) const {
    showCurrentValues();
}

void BGDisplayFaceDeviceBase::showNoData() const { showCurrentValues(); }

// The ages count on and new values arrive between readings, so re-render on the per-minute tick.
RenderDecision BGDisplayFaceDeviceBase::getRenderDecision(const RenderContext& ctx) const {
    if (ctx.reason == RenderReason::TIME_TICK) {
        return RenderDecision::FULL;
    }
    return BGDisplayFace::getRenderDecision(ctx);
}

void BGDisplayFaceDeviceBase::showCurrentValues() const {
    DisplayManager.clearMatrix();
    // The previous face may have left LARGE selected, which is too wide for this layout.
    DisplayManager.setFont(FONT_TYPE::MEDIUM);
    const DeviceValues& values = bgSourceManager.getDeviceValues();
    showValues(
        values, areDeviceValuesOld(
                    values, ServerManager.getUtcEpoch(),
                    SettingsManager.settings.bg_data_too_old_threshold_minutes));
}

void BGDisplayFaceDeviceBase::showDevice(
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

uint16_t BGDisplayFaceDeviceBase::getValueColor(DeviceLevel level, uint16_t okColor, bool old) const {
    if (old) {
        return getDataOldColor();
    }
    switch (level) {
        case DeviceLevel::URGENT:
            return getBandColor(BG_LEVEL::URGENT_LOW);
        case DeviceLevel::WARNING:
            return getBandColor(BG_LEVEL::WARNING_LOW);
        default:
            return okColor;
    }
}
