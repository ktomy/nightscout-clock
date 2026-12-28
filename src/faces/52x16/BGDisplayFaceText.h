#ifndef BGDISPLAYFACETEXT_H
#define BGDISPLAYFACETEXT_H

#include <string>
#include <vector>

#include "faces/BGDisplayFace.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "fonts/ClockFont.h"

// A font, and how many columns to add to or take from the gap between its characters.
struct TextStyle {
    const ClockFont* font;
    int tracking = 0;
};

// Base of the 52x16 faces that show the reading as text. Positions are the top left corner of what is
// drawn, in pixels.
//
// What matters most is the largest: the reading, then the change or the time, then the trend arrow, and
// the age bar least, at the bottom edge. A reading takes the largest font it fits in, and its arrow the
// size made for that font, so that both have the same middle.
class BGDisplayFaceText : public BGDisplayFaceWithAge {
protected:
    // The reading as shown: LOW or HIGH at the sensor's limits, its value otherwise.
    static std::string textOf(const GlucoseReading& reading);
    uint16_t colorOf(const GlucoseReading& reading) const;
    // The reading's range color, or the old-data color.
    uint16_t colorOf(const GlucoseReading& reading, bool dataIsOld) const;
    // The lit width, without the gap after the last character.
    static int widthOf(const std::string& text, const TextStyle& style);
    static int widthOf(const std::string& text, const ClockFont& font) { return widthOf(text, {&font}); }
    static void drawText(const std::string& text, int x, int y, const TextStyle& style, uint16_t color);
    static void drawText(const std::string& text, int x, int y, const ClockFont& font, uint16_t color) {
        drawText(text, x, y, {&font}, color);
    }
    // In a rainbow that runs across the display and moves.
    static void drawRainbowText(const std::string& text, int x, int y, const TextStyle& style);
    // The first style in which the text is at most `width` wide, or the last one.
    static TextStyle fitting(const std::string& text, int width, const std::vector<TextStyle>& styles);
    // In the middle between two columns, the second one excluded.
    static int centered(int width, int from, int to) { return from + (to - from - width) / 2; }
    // The trend arrows as high as the font's characters, or the nearest smaller ones.
    static const ClockFont& arrowsFor(const ClockFont& font);
    // The trend in an arrow font, or a cross once the data is old.
    void drawArrow(
        const GlucoseReading& reading, int x, int y, const ClockFont& arrows, bool dataIsOld,
        uint16_t freshColor = 0xFFFF) const;
    // Up to five dashes, one for each minute since the reading, along the bottom edge between two
    // columns, the second one excluded; in 9 columns they are dots.
    void drawAgeBar(const GlucoseReading& reading, int from, int to) const;

    // The reading and its arrow side by side, centered together, in the largest of the styles that fits.
    struct ValueWithArrow {
        TextStyle style;
        const ClockFont* arrows;
        int x, y;  // the reading's
        int arrowX, arrowY;
    };
    static ValueWithArrow placeWithArrow(
        const std::string& text, int from, int to, const std::vector<TextStyle>& styles);
    // Draws the reading with its arrow, and when `ageDots` the age bar under the reading, or dots under
    // the arrow where the reading reaches the bottom edge.
    void drawValueWithArrow(
        const GlucoseReading& reading, const ValueWithArrow& place, uint16_t color, bool dataIsOld,
        bool ageDots, uint16_t arrowColor = 0xFFFF) const;

    static constexpr int ARROW_GAP = 3;
    // The styles of a reading, largest first: from the huge font, or from the large one.
    static const std::vector<TextStyle> FROM_HUGE;
    static const std::vector<TextStyle> FROM_LARGE;
};

// The reading beside its trend arrow, with the age bar under it: the simplest face.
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

// The reading, and at its right the change since the reading before over the trend arrow.
class BGDisplayFaceValueAndDiff : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

#endif
