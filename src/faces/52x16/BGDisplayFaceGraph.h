#ifndef BGDISPLAYFACEGRAPH_H
#define BGDISPLAYFACEGRAPH_H

#include "faces/52x16/BGDisplayFaceText.h"

// The readings of the last three hours as a line one pixel thin, in the colors of the glucose ranges.
// In range takes most of its height, so the line has room where it usually is; dotted lines mark where
// in range begins and ends.
class BGDisplayFaceGraph : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;

protected:
    // The newest readings are at the right end.
    void drawGraph(
        int x, int y, int width, int height, int minutes, const GlucoseReadings& readings) const;
};

// Two rows: the newest reading with its trend and change, and under them the line of the last hours.
class BGDisplayFaceGraphAndBG : public BGDisplayFaceGraph {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
};

#endif
