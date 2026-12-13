#include "faces/BGDisplayFaceDeviceBase.h"

#include "globals.h"
#include "managers/BGSourceManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"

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
    // The previous face may have left a font selected that is too wide for this layout.
    DisplayManager.setFont(FONT_TYPE::SMALL);
    const DeviceValues& values = bgSourceManager.getDeviceValues();
    showValues(
        values, areDeviceValuesOld(
                    values, ServerManager.getUtcEpoch(),
                    SettingsManager.settings.bg_data_too_old_threshold_minutes));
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
