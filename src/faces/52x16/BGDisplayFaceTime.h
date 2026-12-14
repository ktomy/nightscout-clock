#ifndef BGDISPLAYFACETIME_H
#define BGDISPLAYFACETIME_H

#include "faces/52x16/BGDisplayFaceText.h"

// Always shows only the time, with the seconds and, in the 12-hour format, AM or PM; suppresses new
// glucose alarms.
class BGDisplayFaceTimeOnly : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
    bool ticksEverySecond() const override { return true; }
    bool suppressesNewAlarms() const override { return true; }

protected:
    void drawTime(bool rainbow) const;
};

// The time in a moving rainbow.
class BGDisplayFaceRainbowClock : public BGDisplayFaceTimeOnly {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    unsigned long getAnimationStepMillis() const override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) const override;
    // The face shows no glucose, so the rainbow keeps moving whatever the data state.
    bool animatesWithoutFreshData() const override { return true; }
};

// The time, over the trend and the reading's age, beside the reading.
class BGDisplayFaceClock : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;

private:
    void drawClock() const;
};

#endif
