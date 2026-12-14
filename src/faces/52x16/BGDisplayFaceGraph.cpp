#include "faces/52x16/BGDisplayFaceGraph.h"

#include <algorithm>
#include <cmath>

#include "fonts/SmoothFonts.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "platform/System.h"

namespace {
constexpr int MINUTES_PER_COLUMN = 5;
// A longer gap between two readings stays empty.
constexpr long LONGEST_GAP_SECONDS = 16 * 60;
constexpr float LINE_WIDTH = 1.8f;

// The sensor's limits, the ends of the scale.
constexpr int LOWEST = 40;
constexpr int HIGHEST = 400;

// The height of a value, as the share of the graph above it. In range gets half of the graph, and the
// other ranges share what is left, so each has its place whatever the limits are.
float depthOf(float value, const GlucoseBands& bands) {
    const float STEPS[][2] = {
        {HIGHEST, 0.04f},
        {static_cast<float>(bands.urgentHigh), 0.15f},
        {static_cast<float>(bands.high), 0.28f},
        {static_cast<float>(bands.low), 0.75f},
        {static_cast<float>(bands.urgentLow), 0.86f},
        {LOWEST, 0.96f}};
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
    int x, int width, int minutes, int height, const GlucoseReadings& readings) const {
    const GlucoseBands& bands = bgDisplayManager.getGlucoseBands();
    const double secondsPerColumn = minutes * 60.0 / width;
    // The right end is the newest reading's time, or now when that is long ago.
    const double now = static_cast<double>(System::now());
    const double age = readings.empty() ? 0 : now - static_cast<double>(readings.back().epoch);
    const double end = age >= 0 && age < LONGEST_GAP_SECONDS ? now - age : now;

    for (const int limit : {bands.low, bands.high}) {
        const int row = static_cast<int>(depthOf(static_cast<float>(limit), bands) * height);
        for (int column = (width - 1) % 4; column < width; column += 4) {
            DisplayManager.blendPixel(x + column, row, COLOR_GRAY, 5);
        }
    }

    const auto draw = [&](int column, float value, float top, float bottom) {
        const uint16_t color = getBandColor(bands.level(static_cast<int>(std::lround(value))));
        top = std::max(0.0f, top - LINE_WIDTH / 2);
        bottom = std::min(static_cast<float>(height), bottom + LINE_WIDTH / 2);
        for (int row = static_cast<int>(top); row < bottom; row++) {
            const float covered = std::min(bottom, row + 1.0f) - std::max(top, static_cast<float>(row));
            DisplayManager.blendPixel(
                x + column, row, color, static_cast<int>(std::lround(15 * covered)));
        }
    };

    for (int column = 0; column < width; column++) {
        // Each column covers the line from its left to its right edge.
        const double right = end - (width - 1 - column) * secondsPerColumn;
        const float values[] = {
            valueAt(right - secondsPerColumn, readings), valueAt(right - secondsPerColumn / 2, readings),
            valueAt(right, readings)};
        float top = static_cast<float>(height), bottom = 0, shown = -1;
        for (const float value : values) {
            if (value >= 0) {
                const float y = depthOf(value, bands) * height;
                top = std::min(top, y);
                bottom = std::max(bottom, y);
                shown = shown < 0 || value == values[1] ? value : shown;
            }
        }
        // A reading alone, without a line to it, is a dot.
        for (const GlucoseReading& reading : readings) {
            const double epoch = static_cast<double>(reading.epoch);
            if (shown < 0 && epoch > right - secondsPerColumn && epoch <= right) {
                shown = static_cast<float>(reading.sgv);
                top = bottom = depthOf(shown, bands) * height;
            }
        }
        if (shown >= 0) {
            draw(column, shown, top, bottom);
        }
    }
}

void BGDisplayFaceGraph::showReadings(const GlucoseReadings& readings, bool /*dataIsOld*/) const {
    drawGraph(0, MATRIX_WIDTH, 180, MATRIX_HEIGHT, readings);
}

RenderDecision BGDisplayFaceGraph::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFace::getRenderDecision(ctx);
}

void BGDisplayFaceGraphAndBG::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    const GlucoseReading& reading = readings.back();
    const std::string text = textOf(reading);
    constexpr int ARROW_X = MATRIX_WIDTH - 7;
    const int textX = ARROW_X - 1 - widthOf(text, smoothMedium);
    const int graphWidth = textX - 2;
    drawGraph(0, graphWidth, graphWidth * MINUTES_PER_COLUMN, MATRIX_HEIGHT, readings);
    drawText(text, textX, 0, smoothMedium, colorOf(reading, dataIsOld));
    drawArrow(reading, ARROW_X, 2, trendArrows7, dataIsOld);
    drawTimerBlocks(reading, MATRIX_WIDTH - textX, textX, MATRIX_HEIGHT - 2, 2);
}

RenderDecision BGDisplayFaceGraphAndBG::getRenderDecision(const RenderContext& ctx) const {
    return BGDisplayFaceWithAge::getRenderDecision(ctx);
}
