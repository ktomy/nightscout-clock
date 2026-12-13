#include "faces/BGDisplayFace.h"

#include <algorithm>

#include "globals.h"
#include "managers/BGDisplayManager.h"

const uint16_t BGDisplayFace::IN_RANGE_COLORS[6] = {0xF81F, 0xE01F, 0xB19F, 0x781F, 0x401F, 0x1C9F};

uint16_t BGDisplayFace::lighten(uint16_t color) {
    const uint16_t r = (color >> 11) & 0x1F;
    const uint16_t g = (color >> 5) & 0x3F;
    const uint16_t b = color & 0x1F;
    return ((r + 7 * 0x1F) / 8 << 11) | ((g + 7 * 0x3F) / 8 << 5) | ((b + 7 * 0x1F) / 8);
}

void BGDisplayFace::showNoData() const {
    DisplayManager.clearMatrix();
    // Reset the font because the previous face may have left LARGE selected,
    // which makes "No data" too wide for the panel.
    DisplayManager.setFont(FONT_TYPE::MEDIUM);
    DisplayManager.setTextColor(getDataOldColor());
    DisplayManager.printText(0, 6, "No data", TEXT_ALIGNMENT::CENTER, 0);
}

bool BGDisplayFace::needsFrequentRefresh() const { return false; }

unsigned long BGDisplayFace::getFrequentRefreshIntervalMs() const { return 5000; }

void BGDisplayFace::onActivate() const {}

uint16_t BGDisplayFace::getDataOldColor() const {
    return static_cast<uint16_t>(SettingsManager.settings.data_old_color);
}

uint16_t BGDisplayFace::getBandColor(BG_LEVEL level) const {
    const auto& settings = SettingsManager.settings;
    switch (level) {
        case BG_LEVEL::URGENT_LOW:
            return static_cast<uint16_t>(settings.bg_color_urgent_low);
        case BG_LEVEL::WARNING_LOW:
            return static_cast<uint16_t>(settings.bg_color_low);
        case BG_LEVEL::NORMAL:
            return static_cast<uint16_t>(settings.bg_color_normal);
        case BG_LEVEL::WARNING_HIGH:
            return static_cast<uint16_t>(settings.bg_color_high);
        case BG_LEVEL::URGENT_HIGH:
            return static_cast<uint16_t>(settings.bg_color_urgent_high);
        default:
            return static_cast<uint16_t>(DISPLAY_COLOR::GRAY);
    }
}

int BGDisplayFace::getWarningQuarter(int sgv, BG_LEVEL level) {
    const GlucoseBands& bands = bgDisplayManager.getGlucoseBands();
    const bool low = level == BG_LEVEL::WARNING_LOW;
    const int value = bands.shown(sgv);
    const int distance = low ? bands.shown(bands.low) - value : value - bands.shown(bands.high);
    const int width = low ? bands.shown(bands.low) - bands.shown(bands.urgentLow)
                          : bands.shown(bands.urgentHigh) - bands.shown(bands.high);
    return width > 0 ? std::min(3, std::max(0, 4 * distance / width)) : 1;
}

bool BGDisplayFace::isUrgent(BG_LEVEL level) {
    return level == BG_LEVEL::URGENT_LOW || level == BG_LEVEL::URGENT_HIGH;
}

uint16_t BGDisplayFace::getMotionColor(
    BG_LEVEL level, int quarter, int index, unsigned long frame) const {
    const unsigned long position = index + frame;
    const bool third = position % 3 == 0;
    BG_LEVEL shown = level;
    bool light = false;
    if (isUrgent(level)) {
        if (third) {
            return 0;
        }
    } else if (level == BG_LEVEL::WARNING_LOW || level == BG_LEVEL::WARNING_HIGH) {
        const BG_LEVEL urgent =
            level == BG_LEVEL::WARNING_LOW ? BG_LEVEL::URGENT_LOW : BG_LEVEL::URGENT_HIGH;
        if (quarter <= 1) {
            light = third;
        } else if (quarter == 2) {
            shown = third ? urgent : level;
        } else {
            shown = position % 2 == 0 ? urgent : level;
        }
    }

    const uint16_t color = getBandColor(shown);
    if (!light) {
        return color;
    }
    // The fleck is the band at 80%, so the motion shows without white; darker, yellow drifts toward
    // green on the LEDs. Below an eighth of the brightness range that lights the same LEDs as the band,
    // so only a lighter fleck still moves.
    const int rich = MIN_BRIGHTNESS + (MAX_BRIGHTNESS - MIN_BRIGHTNESS) / 8;
    if (DisplayManager.getBrightness() < rich) {
        return lighten(color);
    }
    const uint16_t r = static_cast<uint16_t>(((color >> 11) & 0x1F) * 0.8f);
    const uint16_t g = static_cast<uint16_t>(((color >> 5) & 0x3F) * 0.8f);
    const uint16_t b = static_cast<uint16_t>((color & 0x1F) * 0.8f);
    return (r << 11) | (g << 5) | b;
}

uint16_t BGDisplayFace::getRainbowColor(uint8_t hue) {
    static const uint16_t DIM_COLORS[6] = {
        static_cast<uint16_t>(DISPLAY_COLOR::RED),   static_cast<uint16_t>(DISPLAY_COLOR::YELLOW),
        static_cast<uint16_t>(DISPLAY_COLOR::GREEN), static_cast<uint16_t>(DISPLAY_COLOR::CYAN),
        static_cast<uint16_t>(DISPLAY_COLOR::BLUE),  static_cast<uint16_t>(DISPLAY_COLOR::MAGENTA),
    };
    const int rich = MIN_BRIGHTNESS + (MAX_BRIGHTNESS - MIN_BRIGHTNESS) / 8;
    if (DisplayManager.getBrightness() < rich) {
        return DIM_COLORS[hue * 6 / 256];
    }
    return hsvToRgb565(hue, 255, 255);
}

unsigned long BGDisplayFace::getStepMillis(ANIMATION_SPEED speed) {
    switch (speed) {
        case ANIMATION_SPEED::CALM:
            return 180;
        case ANIMATION_SPEED::LIVELY:
            return 50;
        default:
            return 110;
    }
}

RenderDecision BGDisplayFace::getRenderDecision(const RenderContext& ctx) const {
    if (ctx.reason == RenderReason::TIME_TICK) {
        if (ctx.dataIsOld != ctx.wasDataOld) {
            return RenderDecision::FULL;
        }
        return RenderDecision::NONE;
    }

    return RenderDecision::FULL;
}

void BGDisplayFace::renderPartial(const RenderContext& ctx) const {}

bool BGDisplayFace::ticksEverySecond() const { return false; }

bool BGDisplayFace::suppressesNewAlarms() const { return false; }
