#ifndef BGDISPLAYFACEGRAPH_H
#define BGDISPLAYFACEGRAPH_H

#include "faces/52x16/BGDisplayFaceText.h"

// The readings of the last three hours as one line in the colors of the glucose ranges. Dotted lines
// mark where in range begins and ends.
class BGDisplayFaceGraph : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;

protected:
    // The newest readings are at the right end.
    void drawGraph(int x, int width, int minutes, int height, const GlucoseReadings& readings) const;
};

// The line of the last hours, and the newest reading with its trend and age.
class BGDisplayFaceGraphAndBG : public BGDisplayFaceGraph {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
};

#endif
