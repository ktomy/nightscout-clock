#include "faces/52x16/BGDisplayFaceDevices.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/ServerManager.h"
#include "platform/System.h"

namespace {
constexpr int NUMBER_Y = 1;
constexpr int BAR_Y = MATRIX_HEIGHT - 1;
constexpr int ICON_SIZE = 15;

// Digits and signs are big, and letters, the units, small beside them on the same line.
const ClockFont& fontOf(char character, const ClockFont& digits) {
    return std::isalpha(static_cast<unsigned char>(character)) || character == '%' ? textFont : digits;
}

int amountWidth(const std::string& text, const ClockFont& digits) {
    int width = 0;
    for (const char character : text) {
        width += fontOf(character, digits).widthOf(character);
    }
    if (!text.empty()) {
        const ClockFont& last = fontOf(text.back(), digits);
        width -= last.widthOf(text.back()) - last.glyphOf(text.back())->width;
    }
    return width;
}

// The large digits, or the medium ones where those do not fit.
const ClockFont& digitsFor(const std::string& text, int width) {
    return amountWidth(text, largeFont) <= width ? largeFont : mediumFont;
}

// Such as 4d1h or 85%, from the top of the large digits.
void drawAmount(const std::string& text, int x, int y, uint16_t color, const ClockFont& digits) {
    DisplayManager.setTextColor(color);
    const int line = y + (largeFont.capitalHeight + digits.capitalHeight) / 2;
    for (const char character : text) {
        const ClockFont& font = fontOf(character, digits);
        const char one[] = {character, '\0'};
        DisplayManager.setFont(font);
        DisplayManager.printText(x, line, one, TEXT_ALIGNMENT::LEFT, 2);
        x += font.widthOf(character);
    }
}

void fill(int x, int y, int width, uint16_t color, int coverage = 15) {
    for (int i = 0; i < width; i++) {
        DisplayManager.blendPixel(x + i, y, color, coverage);
    }
}

// In the unit that has at most two digits, for as long as possible: 45m, 23h, 99d.
std::string uptimeText() {
    const uint64_t minutes = System::uptimeSeconds() / 60;
    if (minutes < 100) {
        return std::to_string(minutes) + "m";
    }
    const uint64_t hours = minutes / 60;
    return hours < 100 ? std::to_string(hours) + "h" : std::to_string(hours / 24) + "d";
}
}  // namespace

void BGDisplayFaceBatteryUptime::showReadings(
    const GlucoseReadings& /*readings*/, bool /*dataIsOld*/) const {
    showNoData();
}

void BGDisplayFaceBatteryUptime::showNoData() const {
    DisplayManager.clearMatrix();
    const uint16_t color = getBandColor(
        BATTERY_PERCENT < 10   ? BG_LEVEL::URGENT_LOW
        : BATTERY_PERCENT < 30 ? BG_LEVEL::WARNING_LOW
                               : BG_LEVEL::NORMAL);
    const std::string battery = std::to_string(BATTERY_PERCENT) + "%";
    drawAmount(battery, 0, NUMBER_Y, color, largeFont);

    constexpr int STEPS = 10;
    for (int step = 0; step < STEPS; step++) {
        const bool lit = step < BATTERY_PERCENT / 10;
        fill(step * 3, BAR_Y, 2, lit ? color : COLOR_GRAY, lit ? 15 : 5);
    }

    const std::string uptime = uptimeText();
    drawAmount(uptime, MATRIX_WIDTH - amountWidth(uptime, largeFont), NUMBER_Y, COLOR_WHITE, largeFont);
}

// The uptime has minute resolution, so it is drawn again on the per-minute tick.
RenderDecision BGDisplayFaceBatteryUptime::getRenderDecision(const RenderContext& /*ctx*/) const {
    return RenderDecision::FULL;
}

void BGDisplayFaceDevice::drawIcon(char part, uint16_t color, int x, int y) {
    const FontGlyph* glyph = deviceIcons.glyphOf(part);
    DisplayManager.setFont(deviceIcons);
    DisplayManager.setTextColor(color);
    const char text[] = {part, '\0'};
    DisplayManager.printText(x, y + glyph->height, text, TEXT_ALIGNMENT::LEFT, 2);
}

void BGDisplayFaceDevice::drawDevice(
    const DeviceAge& age, const DeviceBattery& battery, bool old) const {
    constexpr int X = ICON_SIZE + 2;
    constexpr int WIDTH = MATRIX_WIDTH - X;
    const std::string text = ageText(age, ServerManager.getUtcEpoch());
    const ClockFont& digits = digitsFor(text, WIDTH);
    drawAmount(
        text, X + (WIDTH - amountWidth(text, digits)) / 2, NUMBER_Y,
        getValueColor(age.level, COLOR_WHITE, old || !age.known), digits);

    if (battery.kind == BatteryKind::NONE) {
        return;
    }
    const int lit = batteryBarLength(battery, WIDTH);
    // The old-data color can be the gray of the unlit part, which then stays dark.
    if (!old) {
        fill(X + lit, BAR_Y, WIDTH - lit, COLOR_GRAY, 5);
    }
    fill(X, BAR_Y, lit, getValueColor(battery.level, getBandColor(BG_LEVEL::NORMAL), old));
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

// Both amounts in the largest digits that fit, each after its icon, at least two columns apart: in its
// half where both fit there, and otherwise spread over the width.
void BGDisplayFaceIobCob::showValues(const DeviceValues& values, bool old) const {
    constexpr int HALF = MATRIX_WIDTH / 2;
    constexpr int APART = 2;
    struct Layout {
        const ClockFont* digits;
        int iconGap;
    };
    // The text digits are smaller than the icons, and fit what the others do not.
    constexpr Layout LAYOUTS[] = {
        {&largeFont, 2}, {&largeFont, 1}, {&mediumFont, 2}, {&mediumFont, 1}, {&textFont, 1}};
    const std::string iob = iobText(values.iob);
    const std::string cob = cobText(values.cob);
    const auto widthOf = [](const std::string& text, char icon, const Layout& layout) {
        return deviceIcons.glyphOf(icon)->width + layout.iconGap + amountWidth(text, *layout.digits);
    };
    const Layout* layout = &LAYOUTS[0];
    while (layout != std::end(LAYOUTS) - 1 &&
           widthOf(iob, 'I', *layout) + widthOf(cob, 'C', *layout) + APART > MATRIX_WIDTH) {
        layout++;
    }
    const int iobWidth = widthOf(iob, 'I', *layout);
    const int cobWidth = widthOf(cob, 'C', *layout);
    int iobX = (HALF - iobWidth) / 2;
    int cobX = HALF + (HALF - cobWidth) / 2;
    if (iobWidth > HALF - APART || cobWidth > HALF - APART) {
        const int margin = std::max(0, MATRIX_WIDTH - iobWidth - cobWidth - APART) / 2;
        iobX = margin;
        cobX = MATRIX_WIDTH - margin - cobWidth;
    }
    const auto draw = [&](const std::string& text, bool missing, char icon, uint16_t color, int x) {
        const FontGlyph* glyph = deviceIcons.glyphOf(icon);
        drawIcon(icon, color, x, (MATRIX_HEIGHT - glyph->height) / 2);
        drawAmount(
            text, x + glyph->width + layout->iconGap, (MATRIX_HEIGHT - largeFont.capitalHeight) / 2,
            getValueColor(DeviceLevel::OK, COLOR_WHITE, old || missing), *layout->digits);
    };
    // Orange, which is no glucose color.
    draw(iob, std::isnan(values.iob), 'I', COLOR_CYAN, iobX);
    draw(cob, std::isnan(values.cob), 'C', 0xFD20, cobX);
}
