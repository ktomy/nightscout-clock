#ifndef BGDISPLAYFACETIMEONLY_H
#define BGDISPLAYFACETIMEONLY_H

#include "faces/BGDisplayFace.h"

// Always show only the time and suppress new glucose alarms.
class BGDisplayFaceTimeOnly : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
    bool ticksEverySecond() const override;
    bool suppressesNewAlarms() const override;

private:
    void showTime() const;
};

#endif  // BGDISPLAYFACETIMEONLY_H
