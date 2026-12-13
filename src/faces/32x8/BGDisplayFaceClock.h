#ifndef BGDISPLAYFACECLOCK_H
#define BGDISPLAYFACECLOCK_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

class BGDisplayFaceClock : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
    void renderPartial(const RenderContext& ctx) const override;

private:
    RenderDecision getAgeTickRenderDecision() const override;
    void showClock() const;
    void clearClockRegion(bool hasTimerBlocks) const;
};

#endif
