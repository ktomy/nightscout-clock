#ifndef BGDISPLAYFACEWITHAGE_H
#define BGDISPLAYFACEWITHAGE_H

#include "faces/BGDisplayFace.h"

class BGDisplayFaceWithAge : virtual public BGDisplayFace {
public:
    RenderDecision getRenderDecision(const RenderContext& ctx) override;

protected:
    void drawTimerBlocks(
        GlucoseReading lastReading, int width, int xPosition, int yPosition, int height = 1);
    // Single-pixel age dots on the bottom row under a trend arrow at the right edge, for faces whose
    // number fills the rows above.
    void drawAgeDotsUnderArrow(GlucoseReading lastReading);
    virtual RenderDecision getAgeTickRenderDecision();
};

#endif  // BGDISPLAYFACEWITHAGE_H
