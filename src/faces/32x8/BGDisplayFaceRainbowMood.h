#ifndef BGDISPLAYFACERAINBOWMOOD_H
#define BGDISPLAYFACERAINBOWMOOD_H

#include "faces/32x8/BGDisplayFaceTextBase.h"

// Mood face with a rainbow reading; the expression follows the glucose
// level and trend.
class BGDisplayFaceRainbowMood : public BGDisplayFaceTextBase {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;

private:
    void showAnimatedReading(GlucoseReading reading, bool dataIsOld);
};

#endif  // BGDISPLAYFACERAINBOWMOOD_H
