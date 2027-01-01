#ifndef BGDISPLAYFACECLOCK_H
#define BGDISPLAYFACECLOCK_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

class BGDisplayFaceClock : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    RenderDecision getRenderDecision(const RenderContext& ctx) override;
    void renderPartial(const RenderContext& ctx) override;

private:
    RenderDecision getAgeTickRenderDecision() override;
    void showClock();
    void clearClockRegion(bool hasTimerBlocks);
};

#endif
