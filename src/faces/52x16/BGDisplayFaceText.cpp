#include "faces/52x16/BGDisplayFaceText.h"

#include <algorithm>

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/System.h"
#include "readings/BGDisplayValueText.h"
#include "utilities/Common.h"

namespace {
constexpr unsigned long RAINBOW_STEP_MS = 60;

bool showsMmol() { return SettingsManager.settings.bg_units != BG_UNIT::MGDL; }

void drawCharacters(const string& text, int x, int y, const TextStyle& style) {
    DisplayManager.setFont(*style.font);
    for (const char character : text) {
        const char one[] = {character, '\0'};
        DisplayManager.printText(x, y + style.font->capitalHeight, one, TEXT_ALIGNMENT::LEFT, 2);
        x += style.font->widthOf(character) + style.tracking;
    }
}
}  // namespace

// Only the fonts with two columns between their characters are drawn closer, so that they still keep
// one.
const vector<TextStyle> BGDisplayFaceText::FROM_HUGE = {{&hugeFont},      {&hugeFont, -1}, {&largeFont},
                                                        {&largeFont, -1}, {&mediumFont},   {&textFont}};
const vector<TextStyle> BGDisplayFaceText::FROM_LARGE = {
    {&largeFont}, {&largeFont, -1}, {&mediumFont}, {&textFont}};

string BGDisplayFaceText::textOf(const GlucoseReading& reading) {
    return formatShownReading(reading.sgv, showsMmol(), false);
}

uint16_t BGDisplayFaceText::colorOf(const GlucoseReading& reading) const {
    return getBandColor(bgDisplayManager.getGlucoseBands().level(reading.sgv));
}

uint16_t BGDisplayFaceText::colorOf(const GlucoseReading& reading, bool dataIsOld) const {
    return dataIsOld ? getDataOldColor() : colorOf(reading);
}

int BGDisplayFaceText::widthOf(const string& text, const TextStyle& style) {
    if (text.empty()) {
        return 0;
    }
    int width = 0;
    for (size_t i = 0; i + 1 < text.size(); i++) {
        width += style.font->widthOf(text[i]) + style.tracking;
    }
    const FontGlyph* last = style.font->glyphOf(text.back());
    return width + (last != nullptr ? last->width : 0);
}

void BGDisplayFaceText::drawText(
    const string& text, int x, int y, const TextStyle& style, uint16_t color) {
    DisplayManager.setTextColor(color);
    drawCharacters(text, x, y, style);
}

void BGDisplayFaceText::drawRainbowText(const string& text, int x, int y, const TextStyle& style) {
    const int moved = static_cast<int>(System::millis() / 20 % 256);
    DisplayManager.setTextColors([moved](int column) {
        return getRainbowColor(static_cast<uint8_t>(moved + column * 255 / MATRIX_WIDTH));
    });
    drawCharacters(text, x, y, style);
    DisplayManager.setTextColor(COLOR_WHITE);
}

TextStyle BGDisplayFaceText::fitting(const string& text, int width, const vector<TextStyle>& styles) {
    for (const TextStyle& style : styles) {
        if (widthOf(text, style) <= width) {
            return style;
        }
    }
    return styles.back();
}

const ClockFont& BGDisplayFaceText::arrowsFor(const ClockFont& font) {
    if (font.capitalHeight >= trendArrows11.capitalHeight + 4) {
        return trendArrows11;
    }
    return font.capitalHeight >= trendArrows10.capitalHeight ? trendArrows10 : trendArrows7;
}

void BGDisplayFaceText::drawArrow(
    const GlucoseReading& reading, int x, int y, const ClockFont& arrows, bool dataIsOld,
    uint16_t freshColor) const {
    const char trend = dataIsOld ? 'X' : static_cast<char>('0' + static_cast<int>(reading.trend));
    drawText(string(1, trend), x, y, arrows, dataIsOld ? getDataOldColor() : freshColor);
}

void BGDisplayFaceText::drawAgeBar(const GlucoseReading& reading, int from, int to) const {
    drawTimerBlocks(reading, to - from, from, MATRIX_HEIGHT - 1, 1);
}

BGDisplayFaceText::ValueWithArrow BGDisplayFaceText::placeWithArrow(
    const string& text, int from, int to, const vector<TextStyle>& styles) {
    ValueWithArrow place{};
    int width = 0;
    for (const TextStyle& style : styles) {
        place.style = style;
        place.arrows = &arrowsFor(*style.font);
        width = widthOf(text, style) + ARROW_GAP + place.arrows->capitalHeight;
        if (width <= to - from) {
            break;
        }
    }
    const int height = place.style.font->capitalHeight;
    place.x = centered(width, from, to);
    place.y = (MATRIX_HEIGHT - height) / 2;
    place.arrowX = place.x + widthOf(text, place.style) + ARROW_GAP;
    place.arrowY = place.y + (height - place.arrows->capitalHeight) / 2;
    return place;
}

void BGDisplayFaceText::drawValueWithArrow(
    const GlucoseReading& reading, const ValueWithArrow& place, uint16_t color, bool dataIsOld,
    bool ageDots, uint16_t arrowColor) const {
    drawText(textOf(reading), place.x, place.y, place.style, color);
    drawArrow(reading, place.arrowX, place.arrowY, *place.arrows, dataIsOld, arrowColor);
    if (!ageDots) {
        return;
    }
    if (place.y + place.style.font->capitalHeight < MATRIX_HEIGHT - 1) {
        drawAgeBar(reading, place.x, place.x + widthOf(textOf(reading), place.style));
    } else {
        const int x = place.arrowX + (place.arrows->capitalHeight - 9) / 2;
        drawAgeBar(reading, x, x + 9);
    }
}

void BGDisplayFaceSimple::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const ValueWithArrow place = placeWithArrow(textOf(reading), 0, MATRIX_WIDTH, FROM_LARGE);
    drawValueWithArrow(reading, place, colorOf(reading, dataIsOld), dataIsOld, true);
}

uint16_t BGDisplayFaceSimpleDark::darkColorOf(
    const GlucoseReading& reading, bool dataIsOld, DISPLAY_COLOR color) const {
    const bool urgent = isUrgent(bgDisplayManager.getGlucoseBands().level(reading.sgv));
    return dataIsOld ? getDataOldColor() : urgent ? colorOf(reading) : static_cast<uint16_t>(color);
}

void BGDisplayFaceSimpleDark::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const ValueWithArrow place = placeWithArrow(textOf(reading), 0, MATRIX_WIDTH, FROM_LARGE);
    drawValueWithArrow(
        reading, place,
        darkColorOf(reading, dataIsOld, SettingsManager.settings.face_simple_dark.value_color),
        dataIsOld, false, colorOf(reading));
}

RenderDecision BGDisplayFaceSimpleDark::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

void BGDisplayFaceBigText::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const auto& settings = SettingsManager.settings.face_big_text;
    const GlucoseReading& reading = readings.back();
    const ValueWithArrow place = placeWithArrow(textOf(reading), 0, MATRIX_WIDTH, FROM_HUGE);
    drawValueWithArrow(
        reading, place,
        isEarlyStale(reading, dataIsOld) ? static_cast<uint16_t>(settings.early_stale_color)
                                         : colorOf(reading, dataIsOld),
        dataIsOld, settings.age_dots);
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
    const ValueWithArrow place = placeWithArrow(textOf(reading), 0, MATRIX_WIDTH, FROM_HUGE);
    drawValueWithArrow(
        reading, place, darkColorOf(reading, dataIsOld, settings.value_color), dataIsOld,
        settings.age_dots, colorOf(reading));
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
    const GlucoseReading& reading = readings.back();
    const ValueWithArrow place = placeWithArrow(textOf(reading), 0, MATRIX_WIDTH, FROM_HUGE);
    drawValueWithArrow(reading, place, getDataOldColor(), true, false);
}

RenderDecision BGDisplayFaceBigTextRainbow::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

unsigned long BGDisplayFaceBigTextRainbow::getAnimationStepMillis() const { return RAINBOW_STEP_MS; }

void BGDisplayFaceBigTextRainbow::showAnimationFrame(
    const GlucoseReadings& readings, unsigned long /*frame*/) const {
    const GlucoseReading& reading = readings.back();
    const string text = textOf(reading);
    const ValueWithArrow place = placeWithArrow(text, 0, MATRIX_WIDTH, FROM_HUGE);
    DisplayManager.clearMatrix();
    drawRainbowText(text, place.x, place.y, place.style);
    drawArrow(reading, place.arrowX, place.arrowY, *place.arrows, false, colorOf(reading));
}

// The change is second after the reading, so it is at the top right, over the arrow; the age bar is
// under the reading, as wide as the room it has.
void BGDisplayFaceValueAndDiff::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const string text = textOf(reading);
    const string diff = formatDiff(readings, showsMmol(), ServerManager.getUtcEpoch());
    const int sideWidth = max<int>(widthOf(diff, textFont), trendArrows7.capitalHeight);
    const int sideX = MATRIX_WIDTH - sideWidth;
    const TextStyle style = fitting(text, sideX - ARROW_GAP, FROM_LARGE);
    const int height = style.font->capitalHeight;
    const int x = centered(widthOf(text, style), 0, sideX - ARROW_GAP);
    const int y = (MATRIX_HEIGHT - 1 - height) / 2;
    drawText(text, x, y, style, colorOf(reading, dataIsOld));
    drawText(diff, sideX, 0, textFont, dataIsOld ? getDataOldColor() : COLOR_WHITE);
    drawArrow(
        reading, sideX + (sideWidth - trendArrows7.capitalHeight) / 2, MATRIX_HEIGHT - 7, trendArrows7,
        dataIsOld);
    drawAgeBar(reading, 0, sideX - ARROW_GAP);
}
