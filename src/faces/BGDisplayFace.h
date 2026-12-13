#ifndef BGDISPLAYFACE_H
#define BGDISPLAYFACE_H

#include "enums.h"
#include "managers/DisplayManager.h"
#include "managers/SettingsManager.h"
#include "sources/BGSource.h"

enum class RenderReason {
    NEW_DATA,
    TIME_TICK,
    FACE_CHANGE,
    FORCED,
};

enum class RenderDecision {
    NONE,
    PARTIAL,
    FULL,
};

struct RenderContext {
    RenderReason reason;
    tm currentTime;
    bool dataIsOld;
    bool wasDataOld;
    const GlucoseReadings& readings;
};

class BGDisplayFace {
public:
    virtual void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const = 0;
    virtual void showNoData() const;
    virtual bool needsFrequentRefresh() const;
    virtual unsigned long getFrequentRefreshIntervalMs() const;
    // Called when this face becomes the active one. Faces are constructed once
    // and reused, so any per-view state that would otherwise leak across a
    // switch (e.g. a cached "content fits / is scrolling" flag) is reset here.
    virtual void onActivate() const;
    virtual RenderDecision getRenderDecision(const RenderContext& ctx) const;
    virtual void renderPartial(const RenderContext& ctx) const;
    // How often a moving face redraws its moving part; 0 for a still face.
    virtual unsigned long getAnimationStepMillis() const { return 0; }
    // Redraws only the moving part of the face for animation step `frame`.
    virtual void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) const {}
    // Faces that show no glucose keep animating when the readings are old or missing.
    virtual bool animatesWithoutFreshData() const { return false; }
    // Faces that change every second get a TIME_TICK every second instead of every minute.
    virtual bool ticksEverySecond() const;
    // Suppress new alarms while this face is selected; existing alarms continue normally.
    virtual bool suppressesNewAlarms() const;
    // Whether the face shows the data source's DeviceValues, requested only while such a face is in use.
    virtual bool showsDeviceValues() const { return false; }

protected:
    // Configurable color for old readings and no-data screens;
    // gray can be invisible at minimum brightness.
    uint16_t getDataOldColor() const;
    // The display color of a glucose range.
    uint16_t getBandColor(BG_LEVEL level) const;
    static bool isUrgent(BG_LEVEL level);
    // Which quarter of the low or high range a reading is in: 0 next to in range, 3 next to urgent.
    static int getWarningQuarter(int sgv, BG_LEVEL level);
    // Seven eighths of the way to white: the lighter stripe of a moving part, lit at the lowest
    // brightness.
    static uint16_t lighten(uint16_t color);
    // The Unicorn's in-range colors: magenta, orchid, purple, violet, indigo and blue. No glucose
    // color, no data-old cyan, no white, and after the LED gamma none leans red at any brightness;
    // the lowest brightness shows them as magenta and blue.
    static const uint16_t IN_RANGE_COLORS[6];
    // The glucose color of pixel `index` of a moving part at step `frame`: a lighter stripe in low or
    // high, urgent color near the urgent limit, and every third pixel dark past an urgent limit.
    uint16_t getMotionColor(BG_LEVEL level, int quarter, int index, unsigned long frame) const;
    static unsigned long getStepMillis(ANIMATION_SPEED speed);
    // A full-saturation rainbow color for `hue`. Below an eighth of the brightness range, a channel
    // below full strength goes dark, so the hue steps through six colors of fully lit channels instead.
    static uint16_t getRainbowColor(uint8_t hue);
};

#endif
