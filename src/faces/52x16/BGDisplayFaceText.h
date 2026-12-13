#ifndef BGDISPLAYFACETEXT_H
#define BGDISPLAYFACETEXT_H

#include "faces/BGDisplayFace.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "fonts/ClockFont.h"

// Base of the 52x16 faces that show the reading as text. Positions are the top left corner of what is
// drawn, in pixels.
class BGDisplayFaceText : public BGDisplayFaceWithAge {
protected:
    // The reading as shown: LOW or HIGH at the sensor's limits, its value otherwise.
    static std::string textOf(const GlucoseReading& reading);
    uint16_t colorOf(const GlucoseReading& reading) const;
    // The reading's range color, or the old-data color.
    uint16_t colorOf(const GlucoseReading& reading, bool dataIsOld) const;
    // The lit width, without the gap after the last character.
    static int widthOf(const std::string& text, const ClockFont& font);
    static void drawText(const std::string& text, int x, int y, const ClockFont& font, uint16_t color);
    // In a rainbow that runs across the display and moves.
    static void drawRainbowText(const std::string& text, int x, int y, const ClockFont& font);
    // In the middle between two columns, the second one excluded.
    static int centered(int width, int from, int to) { return from + (to - from - width) / 2; }
    // The trend in an arrow font, or a cross once the data is old.
    void drawArrow(
        const GlucoseReading& reading, int x, int y, const ClockFont& font, bool dataIsOld,
        uint16_t freshColor = 0xFFFF) const;
};

// The reading between two markers of its trend and age: the simplest face.
class BGDisplayFaceSimple : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

// Simple for a dark room: the number in one configured color, the glucose range color on the trend
// arrow, and no age.
class BGDisplayFaceSimpleDark : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;

protected:
    // An urgent number keeps the urgent color, so it stays obvious without looking at the arrow.
    uint16_t darkColorOf(const GlucoseReading& reading, bool dataIsOld, DISPLAY_COLOR color) const;
};

// The reading as high as the display.
class BGDisplayFaceBigText : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;

private:
    // True from the configured early-stale minute until the data-is-old threshold.
    bool isEarlyStale(const GlucoseReading& reading, bool dataIsOld) const;
};

class BGDisplayFaceBigTextDark : public BGDisplayFaceSimpleDark {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
};

// The reading in a moving rainbow; the trend arrow shows the glucose range color.
class BGDisplayFaceBigTextRainbow : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
    unsigned long getAnimationStepMillis() const override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) const override;
};

// The reading, and at its right the trend over the change since the reading before.
class BGDisplayFaceValueAndDiff : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

#endif
