#include "faces/52x16/BGDisplayFaceGraph.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/System.h"
#include "readings/BGDisplayValueText.h"
#include "utilities/Common.h"

namespace {
constexpr int GRAPH_MINUTES = 180;
// A longer gap between two readings stays empty.
constexpr long LONGEST_GAP_SECONDS = 16 * 60;

// The sensor's limits, the ends of the scale.
constexpr int LOWEST = 40;
constexpr int HIGHEST = 400;

// How far down a value is, as the share of the graph above it. In range gets five eighths of the
// height, the high ranges a quarter and the low ones an eighth, so each has its place whatever the
// limits are.
float depthOf(float value, const GlucoseBands& bands) {
    const float STEPS[][2] = {
        {HIGHEST, 0.0f},
        {static_cast<float>(bands.urgentHigh), 0.125f},
        {static_cast<float>(bands.high), 0.25f},
        {static_cast<float>(bands.low), 0.875f},
        {static_cast<float>(bands.urgentLow), 0.9375f},
        {LOWEST, 1.0f}};
    if (value >= STEPS[0][0]) {
        return STEPS[0][1];
    }
    for (int i = 1; i < 6; i++) {
        const auto& above = STEPS[i - 1];
        const auto& below = STEPS[i];
        if (value >= below[0] && above[0] > below[0]) {
            return below[1] + (above[1] - below[1]) * (value - below[0]) / (above[0] - below[0]);
        }
    }
    return STEPS[5][1];
}

int rowOf(float value, const GlucoseBands& bands, int height) {
    return std::clamp(static_cast<int>(depthOf(value, bands) * height), 0, height - 1);
}

// The glucose at a time between two readings; below zero where there is none.
float valueAt(double epoch, const GlucoseReadings& readings) {
    const GlucoseReading* before = nullptr;
    for (const GlucoseReading& reading : readings) {
        if (static_cast<double>(reading.epoch) <= epoch) {
            before = &reading;
            continue;
        }
        if (before == nullptr ||
            static_cast<double>(reading.epoch) - static_cast<double>(before->epoch) >
                LONGEST_GAP_SECONDS) {
            return -1;
        }
        const double share = (epoch - static_cast<double>(before->epoch)) /
                             (static_cast<double>(reading.epoch) - static_cast<double>(before->epoch));
        return static_cast<float>(before->sgv + (reading.sgv - before->sgv) * share);
    }
    return -1;
}
}  // namespace

void BGDisplayFaceGraph::drawGraph(
    int x, int y, int width, int height, int minutes, const GlucoseReadings& readings) const {
    const GlucoseBands& bands = bgDisplayManager.getGlucoseBands();
    const double secondsPerColumn = minutes * 60.0 / width;
    // The right end is the newest reading's time, or now when that is long ago.
    const double now = static_cast<double>(System::now());
    const double age = readings.empty() ? 0 : now - static_cast<double>(readings.back().epoch);
    const double end = age >= 0 && age < LONGEST_GAP_SECONDS ? now - age : now;

    for (const int limit : {bands.low, bands.high}) {
        const int row = rowOf(static_cast<float>(limit), bands, height);
        for (int column = (width - 1) % 4; column < width; column += 4) {
            DisplayManager.blendPixel(x + column, y + row, COLOR_GRAY, 5);
        }
    }

    // One pixel in each column; where the line jumps, the column fills the rows between, half of them
    // on each side of the jump.
    int previous = -1;
    for (int column = 0; column < width; column++) {
        const double middle = end - (width - 1 - column + 0.5) * secondsPerColumn;
        float value = valueAt(middle, readings);
        if (value < 0 && column == width - 1 && !readings.empty() &&
            static_cast<double>(readings.back().epoch) > middle) {
            value = static_cast<float>(readings.back().sgv);
        }
        // A reading alone, without a line to it, is a dot.
        for (const GlucoseReading& reading : readings) {
            const double epoch = static_cast<double>(reading.epoch);
            if (value < 0 && epoch > middle - secondsPerColumn / 2 &&
                epoch <= middle + secondsPerColumn / 2) {
                value = static_cast<float>(reading.sgv);
            }
        }
        if (value < 0) {
            previous = -1;
            continue;
        }
        const int row = rowOf(value, bands, height);
        const uint16_t color = getBandColor(bands.level(static_cast<int>(std::lround(value))));
        int from = row;
        if (previous >= 0 && std::abs(row - previous) > 1) {
            from = row > previous ? previous + 1 + (row - previous) / 2
                                  : previous - 1 - (previous - row) / 2;
            // The previous column's half.
            const int step = row > previous ? 1 : -1;
            for (int fill = previous + step; fill != from; fill += step) {
                DisplayManager.drawPixel(x + column - 1, y + fill, color);
            }
        }
        for (int fill = min(from, row); fill <= max(from, row); fill++) {
            DisplayManager.drawPixel(x + column, y + fill, color);
        }
        previous = row;
    }
}

void BGDisplayFaceGraph::showReadings(const GlucoseReadings& readings, bool /*dataIsOld*/) const {
    drawGraph(0, 0, MATRIX_WIDTH, MATRIX_HEIGHT, GRAPH_MINUTES, readings);
}

RenderDecision BGDisplayFaceGraph::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

// The reading at the left, the change at the right and the arrow between them, in the text font, and
// the age bar in the row between the text and the graph, under the reading.
void BGDisplayFaceGraphAndBG::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    constexpr int ROW = MATRIX_HEIGHT / 2;
    const GlucoseReading& reading = readings.back();
    const string text = textOf(reading);
    const string diff = formatDiff(
        readings, SettingsManager.settings.bg_units != BG_UNIT::MGDL, ServerManager.getUtcEpoch());
    drawGraph(0, ROW, MATRIX_WIDTH, MATRIX_HEIGHT - ROW, GRAPH_MINUTES, readings);
    const int textWidth = widthOf(text, textFont);
    const int diffX = MATRIX_WIDTH - widthOf(diff, textFont);
    drawText(text, 0, 0, textFont, colorOf(reading, dataIsOld));
    drawArrow(
        reading, centered(trendArrows7.capitalHeight, textWidth, diffX), 0, trendArrows7, dataIsOld);
    drawText(diff, diffX, 0, textFont, dataIsOld ? getDataOldColor() : COLOR_WHITE);
    drawTimerBlocks(reading, textWidth, 0, ROW - 1, 1);
}

RenderDecision BGDisplayFaceGraphAndBG::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFaceWithAge::getRenderDecision(ctx);
}
