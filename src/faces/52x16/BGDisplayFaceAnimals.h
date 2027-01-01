#ifndef BGDISPLAYFACEANIMALS_H
#define BGDISPLAYFACEANIMALS_H

#include "faces/52x16/BGDisplayFaceText.h"

// Base of the faces with a moving picture at the left and the reading over its age at the right.
class BGDisplayFaceWithPicture : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;

protected:
    static constexpr int PICTURE_WIDTH = 22;
    // Draws the picture for a step on the empty left part, or once the data is old its still,
    // pale version.
    virtual void drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) = 0;
};

// The unicorn's mane is color bands: purple and blue for normal readings and the glucose colors
// otherwise. A moving mane moves those colors in the configured flow while the reading is fresh.
class BGDisplayFaceUnicorn : public BGDisplayFaceWithPicture {
public:
    unsigned long getAnimationStepMillis() override;

protected:
    void drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) override;

private:
    uint16_t maneColor(GlucoseReading reading, int band, int column, unsigned long frame);
    uint16_t partColor(
        char part, int column, GlucoseReading reading, bool dataIsOld, unsigned long frame);
};

// A little dragon breathing fire at the glucose value, in the glucose colors. The fire is out when the
// data is old.
class BGDisplayFaceDragon : public BGDisplayFaceWithPicture {
public:
    unsigned long getAnimationStepMillis() override;

protected:
    void drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) override;

private:
    void drawFlame(GlucoseReading reading, unsigned long frame);
};

// A race car speeds toward the value, with speed lines in the glucose colors. It stands when the data is
// old.
class BGDisplayFaceRaceCar : public BGDisplayFaceWithPicture {
public:
    unsigned long getAnimationStepMillis() override;

protected:
    void drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) override;

private:
    void putRacePixel(int x, int y, uint16_t color, bool dataIsOld);
};

// A smiley beside the reading in a rainbow; its expression follows the glucose range and trend.
class BGDisplayFaceRainbowMood : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    RenderDecision getRenderDecision(RenderContext ctx) override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;

private:
    void drawMood(GlucoseReading reading, bool dataIsOld);
};

// Surprise mode: a unicorn crosses the display on a rainbow and pulls the reading behind it.
class BGDisplayFaceNyanUnicorn : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    bool needsFrequentRefresh() override { return true; }
    unsigned long getFrequentRefreshIntervalMs() override { return 35; }
    void onActivate() override;
};

#endif
