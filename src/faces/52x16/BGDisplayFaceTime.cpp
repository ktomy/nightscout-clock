#include "faces/52x16/BGDisplayFaceTime.h"

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/ServerManager.h"
#include "utilities/Common.h"

static bool showsAmPm() { return SettingsManager.settings.time_format == TIME_FORMAT::HOURS_12; }

static int shownHour(tm time) {
    if (!showsAmPm()) {
        return time.tm_hour;
    }
    if (time.tm_hour % 12 == 0) {
        return 12;
    }
    return time.tm_hour % 12;
}

namespace {
// Two digits, each in a place of its own width, so that a 1 does not move the others.
struct Digits {
    string text[2];
    int x[2];
    int end;
};
}  // namespace

static Digits place(int number, bool leadingZero, int x, TextStyle style) {
    int cell = style.font->widthOf('0') + style.tracking;
    Digits digits;
    for (int i = 0; i < 2; i++) {
        int digit = i == 0 ? number / 10 : number % 10;
        char character = static_cast<char>('0' + digit);
        if (i == 0 && digit == 0 && !leadingZero) {
            digits.text[i] = "";
        } else {
            digits.text[i] = string(1, character);
        }
        digits.x[i] = x + i * cell + (cell - style.font->widthOf(character) + 1) / 2;
    }
    digits.end = x + 2 * cell;
    return digits;
}

// The hours and minutes, with the seconds at their right, under AM or PM.
static const TextStyle TIME_STYLE = {&largeFont, -1};

void BGDisplayFaceTimeOnly::drawTimeText(string text, int x, int y, TextStyle style, bool rainbow) {
    if (rainbow) {
        drawRainbowText(text, x, y, style);
    } else {
        drawText(text, x, y, style, COLOR_WHITE);
    }
}

// Returns where the number ends.
int BGDisplayFaceTimeOnly::drawTimeNumber(
    int number, bool leadingZero, int x, int y, TextStyle style, bool rainbow) {
    Digits digits = place(number, leadingZero, x, style);
    drawTimeText(digits.text[0], digits.x[0], y, style, rainbow);
    drawTimeText(digits.text[1], digits.x[1], y, style, rainbow);
    return digits.end;
}

void BGDisplayFaceTimeOnly::drawTime(bool rainbow) {
    tm time = ServerManager.getTimezonedTime();

    int cell = TIME_STYLE.font->widthOf('0') + TIME_STYLE.tracking;
    int colon = TIME_STYLE.font->widthOf(':') + TIME_STYLE.tracking;
    int secondsWidth = 2 * (textFont.widthOf('0'));
    int width = 4 * cell + colon + 1 + secondsWidth - 1;
    int y = (MATRIX_HEIGHT - TIME_STYLE.font->capitalHeight) / 2;
    int x = drawTimeNumber(
        shownHour(time), !showsAmPm(), (MATRIX_WIDTH - width) / 2, y, TIME_STYLE, rainbow);
    drawTimeText(":", x, y, TIME_STYLE, rainbow);
    x = drawTimeNumber(time.tm_min, true, x + colon, y, TIME_STYLE, rainbow) + 1;
    // The seconds stand on the line of the digits; with AM or PM over them, both move to the edges.
    int bottom = y + TIME_STYLE.font->capitalHeight;
    int secondsY = bottom - textFont.capitalHeight;
    if (showsAmPm()) {
        secondsY = MATRIX_HEIGHT - 1 - textFont.capitalHeight;
    }
    drawTimeNumber(time.tm_sec, true, x, secondsY, {&textFont}, rainbow);
    if (showsAmPm()) {
        drawTimeText(time.tm_hour < 12 ? "AM" : "PM", x, 0, {&textFont}, rainbow);
    }
}

void BGDisplayFaceTimeOnly::showReadings(const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) {
    drawTime(false);
}

void BGDisplayFaceTimeOnly::showNoData() {
    DisplayManager.clearMatrix();
    drawTime(false);
}

// Seconds change on every tick, so every render redraws the whole face.
RenderDecision BGDisplayFaceTimeOnly::getRenderDecision(RenderContext /*ctx*/) {
    return RenderDecision::FULL;
}

void BGDisplayFaceRainbowClock::showReadings(const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) {
    drawTime(true);
}

void BGDisplayFaceRainbowClock::showNoData() {
    DisplayManager.clearMatrix();
    drawTime(true);
}

unsigned long BGDisplayFaceRainbowClock::getAnimationStepMillis() { return 60; }

void BGDisplayFaceRainbowClock::showAnimationFrame(
    const GlucoseReadings& /*readings*/, unsigned long /*frame*/) {
    DisplayManager.clearMatrix();
    drawTime(true);
}

// The time at the top left, over the arrow, and the reading at the right, over the age bar.
static int clockWidth() { return 4 * textFont.widthOf('0') + textFont.widthOf(':') - 1; }

// Returns where the number ends.
int BGDisplayFaceClock::drawClockNumber(int number, int x) {
    Digits digits = place(number, true, x, {&textFont});
    drawText(digits.text[0], digits.x[0], 0, textFont, COLOR_WHITE);
    drawText(digits.text[1], digits.x[1], 0, textFont, COLOR_WHITE);
    return digits.end;
}

void BGDisplayFaceClock::drawClock() {
    tm time = ServerManager.getTimezonedTime();
    int x = drawClockNumber(shownHour(time), 0);
    drawText(":", x, 0, textFont, COLOR_WHITE);
    drawClockNumber(time.tm_min, x + textFont.widthOf(':'));
    if (showsAmPm()) {
        // Light blue before noon, and blue after it.
        for (int column = 0; column < clockWidth(); column++) {
            DisplayManager.drawPixel(
                column, textFont.capitalHeight, time.tm_hour < 12 ? COLOR_CYAN : COLOR_BLUE);
        }
    }
}

void BGDisplayFaceClock::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    GlucoseReading reading = readings.back();
    string text = textOf(reading);
    drawClock();
    int arrowY = MATRIX_HEIGHT - trendArrows7.capitalHeight;
    drawArrow(reading, 0, arrowY, trendArrows7, dataIsOld);
    int from = clockWidth() + 2;
    drawAgeBar(reading, from, MATRIX_WIDTH);
    TextStyle style = fitting(text, MATRIX_WIDTH - from, FROM_LARGE);
    drawText(
        text, centered(widthOf(text, style), from, MATRIX_WIDTH),
        (MATRIX_HEIGHT - style.font->capitalHeight) / 2, style, colorOf(reading, dataIsOld));
}

// The time changes every minute, also without readings.
RenderDecision BGDisplayFaceClock::getRenderDecision(RenderContext /*ctx*/) {
    return RenderDecision::FULL;
}

void BGDisplayFaceClock::showNoData() {
    DisplayManager.clearMatrix();
    drawClock();
    string text = SettingsManager.settings.bg_units == BG_UNIT::MMOLL ? "-.-" : "---";
    int from = clockWidth() + 2;
    TextStyle style = fitting(text, MATRIX_WIDTH - from, FROM_LARGE);
    drawText(
        text, centered(widthOf(text, style), from, MATRIX_WIDTH),
        (MATRIX_HEIGHT - style.font->capitalHeight) / 2, style, getDataOldColor());
}
