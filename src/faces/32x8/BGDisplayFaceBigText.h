#ifndef BGDISPLAYFACEBIGTEXT_H
#define BGDISPLAYFACEBIGTEXT_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

class BGDisplayFaceBigText : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    RenderDecision getRenderDecision(const RenderContext& ctx) override;

private:
    // True from the configured early-stale minute until the data-is-old threshold.
    bool isEarlyStale(GlucoseReading reading, bool dataIsOld);
};

#endif
