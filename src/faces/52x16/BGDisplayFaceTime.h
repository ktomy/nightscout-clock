#ifndef BGDISPLAYFACETIME_H
#define BGDISPLAYFACETIME_H

#include "faces/52x16/BGDisplayFaceText.h"

// Always shows only the time, with the seconds and, in the 12-hour format, AM or PM; suppresses new
// glucose alarms.
class BGDisplayFaceTimeOnly : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    RenderDecision getRenderDecision(RenderContext ctx) override;
    bool ticksEverySecond() override { return true; }
    bool suppressesNewAlarms() override { return true; }

protected:
    void drawTime(bool rainbow);
    static void drawTimeText(string text, int x, int y, TextStyle style, bool rainbow);
    static int drawTimeNumber(int number, bool leadingZero, int x, int y, TextStyle style, bool rainbow);
};

// The time in a moving rainbow.
class BGDisplayFaceRainbowClock : public BGDisplayFaceTimeOnly {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;
    // The face shows no glucose, so the rainbow keeps moving whatever the data state.
    bool animatesWithoutFreshData() override { return true; }
};

// The time, over the trend and the reading's age, beside the reading.
class BGDisplayFaceClock : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showNoData() override;
    RenderDecision getRenderDecision(RenderContext ctx) override;

private:
    void drawClock();
    static int drawClockNumber(int number, int x);
};

#endif
