#include "faces/52x16/BGDisplayFaceText.h"

#include "fonts/SmoothFonts.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/System.h"
#include "readings/BGDisplayValueText.h"

namespace {
constexpr int SMALL_ARROW = 7;
constexpr int MEDIUM_ARROW = 9;
constexpr int BIG_ARROW = 11;
constexpr unsigned long RAINBOW_STEP_MS = 60;

bool showsMmol() { return SettingsManager.settings.bg_units != BG_UNIT::MGDL; }
}  // namespace

std::string BGDisplayFaceText::textOf(const GlucoseReading& reading) {
    return formatShownReading(reading.sgv, showsMmol(), false);
}

uint16_t BGDisplayFaceText::colorOf(const GlucoseReading& reading) const {
    return getBandColor(bgDisplayManager.getGlucoseBands().level(reading.sgv));
}

uint16_t BGDisplayFaceText::colorOf(const GlucoseReading& reading, bool dataIsOld) const {
    return dataIsOld ? getDataOldColor() : colorOf(reading);
}

int BGDisplayFaceText::widthOf(const std::string& text, const ClockFont& font) {
    int width = -1;
    for (const char character : text) {
        width += font.widthOf(character);
    }
    return width;
}

void BGDisplayFaceText::drawText(
    const std::string& text, int x, int y, const ClockFont& font, uint16_t color) {
    DisplayManager.setFont(font);
    DisplayManager.setTextColor(color);
    DisplayManager.printText(x, y + font.capitalHeight, text.c_str(), TEXT_ALIGNMENT::LEFT, 2);
}

void BGDisplayFaceText::drawRainbowText(const std::string& text, int x, int y, const ClockFont& font) {
    const int moved = static_cast<int>(System::millis() / 20 % 256);
    DisplayManager.setFont(font);
    DisplayManager.setTextColors([moved](int column) {
        return getRainbowColor(static_cast<uint8_t>(moved + column * 255 / MATRIX_WIDTH));
    });
    DisplayManager.printText(x, y + font.capitalHeight, text.c_str(), TEXT_ALIGNMENT::LEFT, 2);
    DisplayManager.setTextColor(COLOR_WHITE);
}

void BGDisplayFaceText::drawArrow(
    const GlucoseReading& reading, int x, int y, const ClockFont& font, bool dataIsOld,
    uint16_t freshColor) const {
    const char trend = dataIsOld ? 'X' : static_cast<char>('0' + static_cast<int>(reading.trend));
    drawText(std::string(1, trend), x, y, font, dataIsOld ? getDataOldColor() : freshColor);
}

void BGDisplayFaceSimple::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - MEDIUM_ARROW;
    drawText(
        text, centered(widthOf(text, smoothLarge), 0, ARROW_X), 0, smoothLarge,
        colorOf(reading, dataIsOld));
    drawArrow(reading, ARROW_X, 2, trendArrows9, dataIsOld);
    drawTimerBlocks(reading, MATRIX_WIDTH, 0, MATRIX_HEIGHT - 1);
}

uint16_t BGDisplayFaceSimpleDark::darkColorOf(
    const GlucoseReading& reading, bool dataIsOld, DISPLAY_COLOR color) const {
    const bool urgent = isUrgent(bgDisplayManager.getGlucoseBands().level(reading.sgv));
    return dataIsOld ? getDataOldColor() : urgent ? colorOf(reading) : static_cast<uint16_t>(color);
}

void BGDisplayFaceSimpleDark::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - MEDIUM_ARROW;
    drawText(
        text, centered(widthOf(text, smoothLarge), 0, ARROW_X), 1, smoothLarge,
        darkColorOf(reading, dataIsOld, SettingsManager.settings.face_simple_dark.value_color));
    drawArrow(reading, ARROW_X, 3, trendArrows9, dataIsOld, colorOf(reading));
}

RenderDecision BGDisplayFaceSimpleDark::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

void BGDisplayFaceBigText::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const auto& settings = SettingsManager.settings.face_big_text;
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - BIG_ARROW;
    drawText(
        text, centered(widthOf(text, smoothHuge), 0, ARROW_X - 1), 0, smoothHuge,
        isEarlyStale(reading, dataIsOld) ? static_cast<uint16_t>(settings.early_stale_color)
                                         : colorOf(reading, dataIsOld));
    drawArrow(reading, ARROW_X, settings.age_dots ? 0 : 2, trendArrows11, dataIsOld);
    if (settings.age_dots) {
        drawTimerBlocks(reading, BIG_ARROW, ARROW_X, MATRIX_HEIGHT - 2, 2);
    }
}

// Age dots change every minute; without them, a reading becomes early stale as time passes, so every
// tick inside that window redraws.
RenderDecision BGDisplayFaceBigText::getRenderDecision(const RenderContext& ctx) const {
    if (SettingsManager.settings.face_big_text.age_dots) {
        return BGDisplayFaceWithAge::getRenderDecision(ctx);
    }
    if (ctx.reason == RenderReason::TIME_TICK && !ctx.readings.empty() &&
        isEarlyStale(ctx.readings.back(), ctx.dataIsOld)) {
        return RenderDecision::FULL;
    }
    return BGDisplayFace::getRenderDecision(ctx);
}

// An urgent reading is never shown as late, so it keeps its glucose color.
bool BGDisplayFaceBigText::isEarlyStale(const GlucoseReading& reading, bool dataIsOld) const {
    const auto& settings = SettingsManager.settings.face_big_text;
    const bool urgent = isUrgent(bgDisplayManager.getGlucoseBands().level(reading.sgv));
    return settings.early_stale_enabled && !dataIsOld && !urgent &&
           reading.getSecondsAgo() >= 60 * settings.early_stale_minutes;
}

void BGDisplayFaceBigTextDark::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const auto& settings = SettingsManager.settings.face_big_text_dark;
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - BIG_ARROW;
    drawText(
        text, centered(widthOf(text, smoothHuge), 0, ARROW_X - 1), 0, smoothHuge,
        darkColorOf(reading, dataIsOld, settings.value_color));
    drawArrow(reading, ARROW_X, settings.age_dots ? 0 : 2, trendArrows11, dataIsOld, colorOf(reading));
    if (settings.age_dots) {
        drawTimerBlocks(reading, BIG_ARROW, ARROW_X, MATRIX_HEIGHT - 2, 2);
    }
}

RenderDecision BGDisplayFaceBigTextDark::getRenderDecision(const RenderContext& ctx) const {
    return SettingsManager.settings.face_big_text_dark.age_dots
               ? BGDisplayFaceWithAge::getRenderDecision(ctx)
               : BGDisplayFace::getRenderDecision(ctx);
}

// Old data shows still in the old-data color; fresh data is drawn by the animation frame.
void BGDisplayFaceBigTextRainbow::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    if (!dataIsOld) {
        return;
    }
    const std::string text = textOf(readings.back());
    constexpr int ARROW_X = MATRIX_WIDTH - BIG_ARROW;
    drawText(
        text, centered(widthOf(text, smoothHuge), 0, ARROW_X - 1), 0, smoothHuge, getDataOldColor());
    drawArrow(readings.back(), ARROW_X, 2, trendArrows11, true);
}

RenderDecision BGDisplayFaceBigTextRainbow::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

unsigned long BGDisplayFaceBigTextRainbow::getAnimationStepMillis() const { return RAINBOW_STEP_MS; }

void BGDisplayFaceBigTextRainbow::showAnimationFrame(
    const GlucoseReadings& readings, unsigned long /*frame*/) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - BIG_ARROW;
    DisplayManager.clearMatrix();
    drawRainbowText(text, centered(widthOf(text, smoothHuge), 0, ARROW_X - 1), 0, smoothHuge);
    drawArrow(reading, ARROW_X, 2, trendArrows11, false, colorOf(reading));
}

void BGDisplayFaceValueAndDiff::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    const std::string diff = formatDiff(readings, showsMmol(), ServerManager.getUtcEpoch());
    // +9.9 is the widest change, as wide as this column.
    constexpr int SIDE_WIDTH = 17;
    constexpr int SIDE_X = MATRIX_WIDTH - SIDE_WIDTH;
    drawText(
        text, centered(widthOf(text, smoothLarge), 0, SIDE_X - 1), 0, smoothLarge,
        colorOf(reading, dataIsOld));
    drawArrow(reading, SIDE_X + (SIDE_WIDTH - SMALL_ARROW) / 2, 0, trendArrows7, dataIsOld);
    drawText(
        diff, centered(widthOf(diff, smoothSmall), SIDE_X, MATRIX_WIDTH), 9, smoothSmall,
        dataIsOld ? getDataOldColor() : COLOR_WHITE);
    drawTimerBlocks(reading, SIDE_X - 1, 0, MATRIX_HEIGHT - 1);
}
