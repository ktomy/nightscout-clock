#include "faces/52x16/BGDisplayFaceTime.h"

#include "fonts/SmoothFonts.h"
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
Digits place(int number, bool leadingZero, int x, const ClockFont& font) {
    const int cell = font.widthOf('0');
    Digits digits;
    for (int i = 0; i < 2; i++) {
        const int digit = i == 0 ? number / 10 : number % 10;
        const char character = static_cast<char>('0' + digit);
        digits.text[i] = i == 0 && digit == 0 && !leadingZero ? "" : std::string(1, character);
        digits.x[i] = x + i * cell + (cell - font.widthOf(character) + 1) / 2;
    }
    digits.end = x + 2 * cell;
    return digits;
}
}  // namespace

void BGDisplayFaceTimeOnly::drawTime(bool rainbow) const {
    const tm time = ServerManager.getTimezonedTime();
    const auto draw = [&](const std::string& text, int x, int y, const ClockFont& font) {
        if (rainbow) {
            drawRainbowText(text, x, y, font);
        } else {
            drawText(text, x, y, font, COLOR_WHITE);
        }
    };
    const auto drawNumber = [&](int number, bool leadingZero, int x, int y, const ClockFont& font) {
        const Digits digits = place(number, leadingZero, x, font);
        draw(digits.text[0], digits.x[0], y, font);
        draw(digits.text[1], digits.x[1], y, font);
        return digits.end;
    };

    int x = drawNumber(shownHour(time), !showsAmPm(), 0, 1, smoothTime);
    draw(":", x, 1, smoothTime);
    x = drawNumber(time.tm_min, true, x + smoothTime.widthOf(':'), 1, smoothTime) + 1;
    drawNumber(time.tm_sec, true, x, 8, smoothSmall);
    if (showsAmPm()) {
        draw(time.tm_hour < 12 ? "AM" : "PM", x, 0, smoothSmall);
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
constexpr int CLOCK_WIDTH = 24;
constexpr int VALUE_X = CLOCK_WIDTH + 2;
constexpr int VALUE_Y = 2;
constexpr int ARROW_SIZE = 7;
}  // namespace

void BGDisplayFaceClock::drawClock() const {
    const tm time = ServerManager.getTimezonedTime();
    const auto drawNumber = [](int number, int x) {
        const Digits digits = place(number, true, x, smoothSmall);
        drawText(digits.text[0], digits.x[0], 0, smoothSmall, COLOR_WHITE);
        drawText(digits.text[1], digits.x[1], 0, smoothSmall, COLOR_WHITE);
        return digits.end;
    };
    const int x = drawNumber(shownHour(time), 0);
    drawText(":", x, 0, smoothSmall, COLOR_WHITE);
    drawNumber(time.tm_min, x + smoothSmall.widthOf(':'));
    if (showsAmPm()) {
        // Light blue before noon, and blue after it.
        for (int column = 0; column < CLOCK_WIDTH + 1; column++) {
            DisplayManager.drawPixel(column, 8, time.tm_hour < 12 ? COLOR_CYAN : COLOR_BLUE);
        }
    }
}

void BGDisplayFaceClock::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    drawClock();
    const int y = MATRIX_HEIGHT - ARROW_SIZE + (showsAmPm() ? 0 : -1);
    drawArrow(reading, 0, y, trendArrows7, dataIsOld);
    drawTimerBlocks(reading, CLOCK_WIDTH - ARROW_SIZE, ARROW_SIZE + 1, y + 3, 2);
    drawText(
        text, centered(widthOf(text, smoothMedium), VALUE_X, MATRIX_WIDTH), VALUE_Y, smoothMedium,
        colorOf(reading, dataIsOld));
}

// The time changes every minute, also without readings.
RenderDecision BGDisplayFaceClock::getRenderDecision(const RenderContext& /*ctx*/) const {
    return RenderDecision::FULL;
}

void BGDisplayFaceClock::showNoData() const {
    DisplayManager.clearMatrix();
    drawClock();
    const std::string text = SettingsManager.settings.bg_units == BG_UNIT::MMOLL ? "-.-" : "---";
    drawText(
        text, centered(widthOf(text, smoothMedium), VALUE_X, MATRIX_WIDTH), VALUE_Y, smoothMedium,
        getDataOldColor());
}
