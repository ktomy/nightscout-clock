#ifndef BGDISPLAYFACERAINBOWCLOCK_H
#define BGDISPLAYFACERAINBOWCLOCK_H

#include "faces/BGDisplayFace.h"

// Time display with per-character rainbow colors.
class BGDisplayFaceRainbowClock : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;
    RenderDecision getRenderDecision(const RenderContext& ctx) override;
    bool animatesWithoutFreshData() override;
    bool ticksEverySecond() override;
    bool suppressesNewAlarms() override;

private:
    void showTime();
};

#endif  // BGDISPLAYFACERAINBOWCLOCK_H
