#ifndef BGDISPLAYFACETIMEONLY_H
#define BGDISPLAYFACETIMEONLY_H

#include "faces/BGDisplayFace.h"

// Always show only the time and suppress new glucose alarms.
class BGDisplayFaceTimeOnly : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    RenderDecision getRenderDecision(const RenderContext& ctx) override;
    bool ticksEverySecond() override;
    bool suppressesNewAlarms() override;

private:
    void showTime();
};

#endif  // BGDISPLAYFACETIMEONLY_H
