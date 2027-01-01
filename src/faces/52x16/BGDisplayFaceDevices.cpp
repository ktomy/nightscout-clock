#include "faces/52x16/BGDisplayFaceDevices.h"

#include <math.h>

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/ServerManager.h"
#include "platform/System.h"
#include "utilities/Common.h"

static const int NUMBER_Y = 1;
static const int BAR_Y = MATRIX_HEIGHT - 1;
static const int ICON_SIZE = 15;
// The carbs' orange, which is no glucose color.
static const uint16_t COLOR_CARBS = 0xFD20;

// Letters and % are small beside the digits and signs, on the same line, as in 4d1h or 85%.
static bool isSmall(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           character == '%';
}

static int amountWidth(string text, const ClockFont& digits) {
    int width = 0;
    for (char character : text) {
        width += isSmall(character) ? textFont.widthOf(character) : digits.widthOf(character);
    }
    // The last character needs no room after it.
    if (text.length() > 0) {
        char last = text[text.length() - 1];
        const ClockFont& font = isSmall(last) ? textFont : digits;
        width -= font.widthOf(last) - font.glyphWidth(last);
    }
    return width;
}

// The large digits, or the medium ones where those do not fit.
static const ClockFont& digitsFor(string text, int width) {
    if (amountWidth(text, largeFont) <= width) {
        return largeFont;
    }
    return mediumFont;
}

// An amount whose characters' top is at y where they are as high as the large digits.
static void drawAmount(string text, int x, int y, uint16_t color, const ClockFont& digits) {
    DisplayManager.setTextColor(color);
    int line = y + (largeFont.capitalHeight + digits.capitalHeight) / 2;
    for (char character : text) {
        const ClockFont& font = isSmall(character) ? textFont : digits;
        char one[] = {character, '\0'};
        DisplayManager.setFont(font);
        DisplayManager.printText(x, line, one, TEXT_ALIGNMENT::LEFT, 2);
        x += font.widthOf(character);
    }
}

static void fill(int x, int y, int width, uint16_t color, int coverage = 15) {
    for (int i = 0; i < width; i++) {
        DisplayManager.blendPixel(x + i, y, color, coverage);
    }
}

// In the unit that has at most two digits, for as long as possible: 45m, 23h, 99d.
static string uptimeText() {
    uint64_t minutes = System::uptimeSeconds() / 60;
    if (minutes < 100) {
        return to_string(minutes) + "m";
    }
    uint64_t hours = minutes / 60;
    if (hours < 100) {
        return to_string(hours) + "h";
    }
    return to_string(hours / 24) + "d";
}

void BGDisplayFaceBatteryUptime::showReadings(
    const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) const {
    showNoData();
}

void BGDisplayFaceBatteryUptime::showNoData() const {
    DisplayManager.clearMatrix();
    uint16_t color = getBandColor(BG_LEVEL::NORMAL);
    if (BATTERY_PERCENT < 10) {
        color = getBandColor(BG_LEVEL::URGENT_LOW);
    } else if (BATTERY_PERCENT < 30) {
        color = getBandColor(BG_LEVEL::WARNING_LOW);
    }
    drawAmount(to_string(BATTERY_PERCENT) + "%", 0, NUMBER_Y, color, largeFont);

    // Ten steps, one for each ten percent.
    for (int step = 0; step < 10; step++) {
        if (step < BATTERY_PERCENT / 10) {
            fill(step * 3, BAR_Y, 2, color);
        } else {
            fill(step * 3, BAR_Y, 2, COLOR_GRAY, 5);
        }
    }

    string uptime = uptimeText();
    drawAmount(uptime, MATRIX_WIDTH - amountWidth(uptime, largeFont), NUMBER_Y, COLOR_WHITE, largeFont);
}

// The uptime has minute resolution, so it is drawn again on the per-minute tick.
RenderDecision BGDisplayFaceBatteryUptime::getRenderDecision(const RenderContext& /*ctx*/) const {
    return RenderDecision::FULL;
}

void BGDisplayFaceDevice::drawIcon(char part, uint16_t color, int x, int y) {
    char text[] = {part, '\0'};
    DisplayManager.setFont(deviceIcons);
    DisplayManager.setTextColor(color);
    DisplayManager.printText(x, y + deviceIcons.glyphHeight(part), text, TEXT_ALIGNMENT::LEFT, 2);
}

void BGDisplayFaceDevice::drawDevice(DeviceAge age, DeviceBattery battery, bool old) const {
    int x = ICON_SIZE + 2;
    int width = MATRIX_WIDTH - x;
    string text = ageText(age, ServerManager.getUtcEpoch());
    const ClockFont& digits = digitsFor(text, width);
    uint16_t color = getValueColor(age.level, COLOR_WHITE, old || !age.known);
    drawAmount(text, x + (width - amountWidth(text, digits)) / 2, NUMBER_Y, color, digits);

    if (battery.kind == BatteryKind::NONE) {
        return;
    }
    int lit = batteryBarLength(battery, width);
    // The old-data color can be the gray of the unlit part, which then stays dark.
    if (!old) {
        fill(x + lit, BAR_Y, width - lit, COLOR_GRAY, 5);
    }
    fill(x, BAR_Y, lit, getValueColor(battery.level, getBandColor(BG_LEVEL::NORMAL), old));
}

void BGDisplayFaceSensor::showValues(const DeviceValues& values, bool old) const {
    drawIcon('S', COLOR_WHITE);
    drawIcon('s', COLOR_GREEN);
    drawDevice(values.sensor, values.uploader, old);
}

void BGDisplayFacePump::showValues(const DeviceValues& values, bool old) const {
    drawIcon('P', COLOR_WHITE);
    drawIcon('p', COLOR_CYAN);
    drawDevice(pumpAge(values), values.pump, old);
}

// The amounts of insulin and carbs are drawn in one of these layouts, the first in which both fit:
// in the large digits with two columns after each icon, then with one, then the same in the medium
// digits, and last in the digits of the text, which always fit.
static const int LAST_LAYOUT = 4;
// Between the two amounts, at least.
static const int APART = 2;

static const ClockFont& digitsOf(int layout) {
    if (layout <= 1) {
        return largeFont;
    }
    if (layout <= 3) {
        return mediumFont;
    }
    return textFont;
}

static int iconGapOf(int layout) {
    if (layout == 0 || layout == 2) {
        return 2;
    }
    return 1;
}

// An amount with its icon before it.
static int widthWithIcon(char icon, string text, int layout) {
    return deviceIcons.glyphWidth(icon) + iconGapOf(layout) + amountWidth(text, digitsOf(layout));
}

// Insulin at the left, carbs at the right: each in the middle of its half where both fit there, and
// otherwise spread over the width, as far from the edges as from each other.
void BGDisplayFaceIobCob::showValues(const DeviceValues& values, bool old) const {
    string iob = iobText(values.iob);
    string cob = cobText(values.cob);

    int layout = 0;
    while (layout < LAST_LAYOUT &&
           widthWithIcon('I', iob, layout) + APART + widthWithIcon('C', cob, layout) > MATRIX_WIDTH) {
        layout++;
    }
    int iobWidth = widthWithIcon('I', iob, layout);
    int cobWidth = widthWithIcon('C', cob, layout);

    int half = MATRIX_WIDTH / 2;
    int iobX = (half - iobWidth) / 2;
    int cobX = half + (half - cobWidth) / 2;
    if (iobWidth > half - APART || cobWidth > half - APART) {
        int margin = (MATRIX_WIDTH - iobWidth - APART - cobWidth) / 2;
        if (margin < 0) {
            margin = 0;
        }
        iobX = margin;
        cobX = MATRIX_WIDTH - margin - cobWidth;
    }

    drawIconAndAmount('I', COLOR_CYAN, iob, isnan(values.iob), iobX, layout, old);
    drawIconAndAmount('C', COLOR_CARBS, cob, isnan(values.cob), cobX, layout, old);
}

void BGDisplayFaceIobCob::drawIconAndAmount(
    char icon, uint16_t color, string text, bool missing, int x, int layout, bool old) const {
    drawIcon(icon, color, x, (MATRIX_HEIGHT - deviceIcons.glyphHeight(icon)) / 2);
    drawAmount(
        text, x + deviceIcons.glyphWidth(icon) + iconGapOf(layout),
        (MATRIX_HEIGHT - largeFont.capitalHeight) / 2,
        getValueColor(DeviceLevel::OK, COLOR_WHITE, old || missing), digitsOf(layout));
}
