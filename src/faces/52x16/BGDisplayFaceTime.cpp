#include "faces/52x16/BGDisplayFaceTime.h"

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/ServerManager.h"

namespace {
bool showsAmPm() { return SettingsManager.settings.time_format == TIME_FORMAT::HOURS_12; }

int shownHour(const tm& time) {
    return !showsAmPm() ? time.tm_hour : time.tm_hour % 12 == 0 ? 12 : time.tm_hour % 12;
}

// Two digits, each in a place of its own width, so that a 1 does not move the others.
struct Digits {
    std::string text[2];
    int x[2];
    int end;
};
Digits place(int number, bool leadingZero, int x, const TextStyle& style) {
    const int cell = style.font->widthOf('0') + style.tracking;
    Digits digits;
    for (int i = 0; i < 2; i++) {
        const int digit = i == 0 ? number / 10 : number % 10;
        const char character = static_cast<char>('0' + digit);
        digits.text[i] = i == 0 && digit == 0 && !leadingZero ? "" : std::string(1, character);
        digits.x[i] = x + i * cell + (cell - style.font->widthOf(character) + 1) / 2;
    }
    digits.end = x + 2 * cell;
    return digits;
}

// The hours and minutes, with the seconds at their right, under AM or PM.
const TextStyle TIME_STYLE = {&largeFont, -1};
}  // namespace

void BGDisplayFaceTimeOnly::drawTime(bool rainbow) const {
    const tm time = ServerManager.getTimezonedTime();
    const auto draw = [&](const std::string& text, int x, int y, const TextStyle& style) {
        if (rainbow) {
            drawRainbowText(text, x, y, style);
        } else {
            drawText(text, x, y, style, COLOR_WHITE);
        }
    };
    const auto drawNumber = [&](int number, bool leadingZero, int x, int y, const TextStyle& style) {
        const Digits digits = place(number, leadingZero, x, style);
        draw(digits.text[0], digits.x[0], y, style);
        draw(digits.text[1], digits.x[1], y, style);
        return digits.end;
    };

    const int cell = TIME_STYLE.font->widthOf('0') + TIME_STYLE.tracking;
    const int colon = TIME_STYLE.font->widthOf(':') + TIME_STYLE.tracking;
    const int secondsWidth = 2 * (textFont.widthOf('0'));
    const int width = 4 * cell + colon + 1 + secondsWidth - 1;
    const int y = (MATRIX_HEIGHT - TIME_STYLE.font->capitalHeight) / 2;
    int x = drawNumber(shownHour(time), !showsAmPm(), (MATRIX_WIDTH - width) / 2, y, TIME_STYLE);
    draw(":", x, y, TIME_STYLE);
    x = drawNumber(time.tm_min, true, x + colon, y, TIME_STYLE) + 1;
    // The seconds stand on the line of the digits; with AM or PM over them, both move to the edges.
    const int bottom = y + TIME_STYLE.font->capitalHeight;
    const int secondsY =
        showsAmPm() ? MATRIX_HEIGHT - 1 - textFont.capitalHeight : bottom - textFont.capitalHeight;
    drawNumber(time.tm_sec, true, x, secondsY, {&textFont});
    if (showsAmPm()) {
        draw(time.tm_hour < 12 ? "AM" : "PM", x, 0, {&textFont});
    }
}

void BGDisplayFaceTimeOnly::showReadings(const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) const {
    drawTime(false);
}

void BGDisplayFaceTimeOnly::showNoData() const {
    DisplayManager.clearMatrix();
    drawTime(false);
}

// Seconds change on every tick, so every render redraws the whole face.
RenderDecision BGDisplayFaceTimeOnly::getRenderDecision(const RenderContext& /*ctx*/) const {
    return RenderDecision::FULL;
}

void BGDisplayFaceRainbowClock::showReadings(
    const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) const {
    drawTime(true);
}

void BGDisplayFaceRainbowClock::showNoData() const {
    DisplayManager.clearMatrix();
    drawTime(true);
}

unsigned long BGDisplayFaceRainbowClock::getAnimationStepMillis() const { return 60; }

void BGDisplayFaceRainbowClock::showAnimationFrame(
    const GlucoseReadings& /*readings*/, unsigned long /*frame*/) const {
    DisplayManager.clearMatrix();
    drawTime(true);
}

namespace {
// The time at the top left, over the arrow and the age dots, and the reading at the right.
int clockWidth() { return 4 * textFont.widthOf('0') + textFont.widthOf(':') - 1; }
}  // namespace

void BGDisplayFaceClock::drawClock() const {
    const tm time = ServerManager.getTimezonedTime();
    const auto drawNumber = [](int number, int x) {
        const Digits digits = place(number, true, x, {&textFont});
        drawText(digits.text[0], digits.x[0], 0, textFont, COLOR_WHITE);
        drawText(digits.text[1], digits.x[1], 0, textFont, COLOR_WHITE);
        return digits.end;
    };
    const int x = drawNumber(shownHour(time), 0);
    drawText(":", x, 0, textFont, COLOR_WHITE);
    drawNumber(time.tm_min, x + textFont.widthOf(':'));
    if (showsAmPm()) {
        // Light blue before noon, and blue after it.
        for (int column = 0; column < clockWidth(); column++) {
            DisplayManager.drawPixel(
                column, textFont.capitalHeight, time.tm_hour < 12 ? COLOR_CYAN : COLOR_BLUE);
        }
    }
}

void BGDisplayFaceClock::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    drawClock();
    const int arrowY = MATRIX_HEIGHT - trendArrows7.capitalHeight;
    drawArrow(reading, 0, arrowY, trendArrows7, dataIsOld);
    drawAgeDots(reading, trendArrows7.capitalHeight + 2);
    const int from = clockWidth() + 2;
    const TextStyle style = fitting(text, MATRIX_WIDTH - from, FROM_LARGE);
    drawText(
        text, centered(widthOf(text, style), from, MATRIX_WIDTH),
        (MATRIX_HEIGHT - style.font->capitalHeight) / 2, style, colorOf(reading, dataIsOld));
}

// The time changes every minute, also without readings.
RenderDecision BGDisplayFaceClock::getRenderDecision(const RenderContext& /*ctx*/) const {
    return RenderDecision::FULL;
}

void BGDisplayFaceClock::showNoData() const {
    DisplayManager.clearMatrix();
    drawClock();
    const std::string text = SettingsManager.settings.bg_units == BG_UNIT::MMOLL ? "-.-" : "---";
    const int from = clockWidth() + 2;
    const TextStyle style = fitting(text, MATRIX_WIDTH - from, FROM_LARGE);
    drawText(
        text, centered(widthOf(text, style), from, MATRIX_WIDTH),
        (MATRIX_HEIGHT - style.font->capitalHeight) / 2, style, getDataOldColor());
}
