#ifndef BGDISPLAYFACEBIGTEXTDARK_H
#define BGDISPLAYFACEBIGTEXTDARK_H

#include "faces/32x8/BGDisplayFaceSimpleDark.h"
#include "faces/BGDisplayFaceWithAge.h"

// Simple (dark) with Big text's placement and font, readable across a dark room, with optional age dots
// under the trend arrow.
class BGDisplayFaceBigTextDark : public BGDisplayFaceSimpleDark, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
};

#endif
