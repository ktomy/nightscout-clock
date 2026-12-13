#include "faces/52x16/BGDisplayFaceDevices.h"

#include <cctype>

#include "fonts/SmoothFonts.h"
#include "globals.h"
#include "managers/ServerManager.h"
#include "platform/System.h"

namespace {
constexpr int NUMBER_Y = 0;
constexpr int BAR_Y = MATRIX_HEIGHT - 3;
constexpr int BAR_HEIGHT = 2;
constexpr int ICON_SIZE = 15;

// Digits and signs are big, and letters, the units, small beside them.
const ClockFont& fontOf(char character) {
    return std::isalpha(static_cast<unsigned char>(character)) ? deviceIcons
           : character == '%'                                  ? smoothSmall
                                                               : smoothMedium;
}

int amountWidth(const std::string& text) {
    int width = -1;
    for (const char character : text) {
        width += fontOf(character).widthOf(character);
    }
    return width;
}

// Such as 4d1h or 85%.
void drawAmount(const std::string& text, int x, int y, uint16_t color) {
    DisplayManager.setTextColor(color);
    for (const char character : text) {
        const ClockFont& font = fontOf(character);
        const char one[] = {character, '\0'};
        DisplayManager.setFont(font);
        DisplayManager.printText(x, y + smoothMedium.capitalHeight, one, TEXT_ALIGNMENT::LEFT, 2);
        x += font.widthOf(character);
    }
}

void fill(int x, int y, int width, int height, uint16_t color, int coverage = 15) {
    for (int i = 0; i < width * height; i++) {
        DisplayManager.blendPixel(x + i % width, y + i / width, color, coverage);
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
    drawAmount(std::to_string(BATTERY_PERCENT) + "%", 0, NUMBER_Y, color);

    constexpr int STEPS = 10;
    for (int step = 0; step < STEPS; step++) {
        const bool lit = step < BATTERY_PERCENT / 10;
        fill(step * 3, BAR_Y, 2, BAR_HEIGHT, lit ? color : COLOR_GRAY, lit ? 15 : 5);
    }

    const std::string uptime = uptimeText();
    drawAmount(uptime, MATRIX_WIDTH - amountWidth(uptime), NUMBER_Y, COLOR_WHITE);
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
    drawAmount(
        text, X + (WIDTH - amountWidth(text)) / 2, NUMBER_Y,
        getValueColor(age.level, COLOR_WHITE, old || !age.known));

    if (battery.kind == BatteryKind::NONE) {
        return;
    }
    const int lit = batteryBarLength(battery, WIDTH);
    // The old-data color can be the gray of the unlit part, which then stays dark.
    if (!old) {
        fill(X + lit, BAR_Y, WIDTH - lit, BAR_HEIGHT, COLOR_GRAY, 5);
    }
    fill(X, BAR_Y, lit, BAR_HEIGHT, getValueColor(battery.level, getBandColor(BG_LEVEL::NORMAL), old));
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

void BGDisplayFaceIobCob::showValues(const DeviceValues& values, bool old) const {
    constexpr int ICON_Y = 3;
    constexpr int TEXT_Y = 2;
    constexpr int HALF = MATRIX_WIDTH / 2;
    const auto draw = [&](const std::string& text, bool missing, char icon, uint16_t color, int from) {
        const int iconWidth = deviceIcons.widthOf(icon);
        const int width = iconWidth + amountWidth(text);
        // Three wide digits take more than their half; they move out to its edge.
        const int x = from + std::max(0, (HALF - width) / 2);
        const int left = std::min(x, MATRIX_WIDTH - width);
        drawIcon(icon, color, left, ICON_Y);
        drawAmount(
            text, left + iconWidth, TEXT_Y, getValueColor(DeviceLevel::OK, COLOR_WHITE, old || missing));
    };
    // Orange, which is no glucose color.
    draw(iobText(values.iob), std::isnan(values.iob), 'I', COLOR_CYAN, 0);
    draw(cobText(values.cob), std::isnan(values.cob), 'C', 0xFD20, HALF);
}
