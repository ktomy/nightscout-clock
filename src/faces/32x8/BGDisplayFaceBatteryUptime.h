#ifndef BGDISPLAYFACEBATTERYUPTIME_H
#define BGDISPLAYFACEBATTERYUPTIME_H

#include "faces/BGDisplayFace.h"
#include "utilities/Common.h"

// Battery indicator, battery percentage, and uptime. Disabled by default;
// enable it in the web UI when needed.
class BGDisplayFaceBatteryUptime : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    RenderDecision getRenderDecision(const RenderContext& ctx) override;

private:
    uint16_t getBatteryColor();
    void showSystemInfo();
    void showBatteryIndicator();
    string formatUptime();
};

#endif  // BGDISPLAYFACEBATTERYUPTIME_H
