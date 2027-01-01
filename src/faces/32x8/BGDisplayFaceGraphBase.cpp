#include "faces/32x8/BGDisplayFaceGraphBase.h"

#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "utilities/Common.h"
#include "utilities/Numbers.h"

int getAverageValueForPeriod(
    uint16_t fromSecondsAgo, uint16_t toSecondsAgo, const GlucoseReadings& readings) {
    unsigned long long fromEpoch = System::now() - fromSecondsAgo;
    unsigned long long toEpoch = System::now() - toSecondsAgo;
    // note, toEpoch is older than fromEpoch

    long sum = 0;
    int count = 0;
    for (const GlucoseReading& reading : readings) {
        if (reading.epoch >= toEpoch && reading.epoch < fromEpoch) {
            sum += reading.sgv;
            count++;
        }
    }

    int average = -1;

    if (count > 0) {
        average = sum / count;
    }

#ifdef DEBUG_DISPLAY
    DEBUG_PRINTF(
        "Calculating average between %d (%llu) and %d (%llu). Values found: %d, sum is %ld. Average is "
        "%d\n",
        fromSecondsAgo, fromEpoch, toSecondsAgo, toEpoch, count, sum, average);
#endif

    return average;
}

int getNormalIntervalYPosition(int value, const GlucoseBands& bands) {
    int yForHighestValue = 2;
    int yForLowestValue = 5;

    int out_max = yForLowestValue + 1 - yForHighestValue;
    int relative_y_inverted =
        mapRange(bands.shown(value), bands.shown(bands.low), bands.shown(bands.high), 0, out_max);
    int y = yForLowestValue - relative_y_inverted;

    return y;
}

void BGDisplayFaceGraphBase::showGraph(
    uint8_t x_position, uint8_t length, uint16_t forMinutes, const GlucoseReadings& readings) const {
    auto pixelSizeSeconds = (forMinutes * 60) / length;

    const GlucoseBands& bands = bgDisplayManager.getGlucoseBands();

#ifdef DEBUG_DISPLAY
    string pixels = "Graph pixels (right to left): ";
    DEBUG_PRINTF("Pixel size: %d seconds\n", pixelSizeSeconds);

    string readingsDebug = "Readings: ";
    for (const GlucoseReading& reading : readings) {
        readingsDebug += reading.toString() + " | ";
    }

    DEBUG_PRINTLN(readingsDebug);
    DEBUG_PRINTF(
        "Glucose bands: urgent low %d, low %d, high %d, urgent high %d\n", bands.urgentLow, bands.low,
        bands.high, bands.urgentHigh);
#endif

    for (int i = 0; i < length; i++) {
        auto average =
            getAverageValueForPeriod(i * pixelSizeSeconds, (i + 1) * pixelSizeSeconds, readings);

#ifdef DEBUG_DISPLAY
        if (average < 0) {
            pixels += "_ ";
            continue;
        }
#endif
        if (average < 0) {
            continue;
        }

        int y = -1;
        uint16_t color;

        switch (bands.level(average)) {
            case BG_LEVEL::URGENT_HIGH:
                y = 0;
                color = getBandColor(BG_LEVEL::URGENT_HIGH);
                break;
            case BG_LEVEL::WARNING_HIGH:
                y = 1;
                color = getBandColor(BG_LEVEL::WARNING_HIGH);
                break;
            case BG_LEVEL::NORMAL:
                y = getNormalIntervalYPosition(average, bands);
                color = getBandColor(BG_LEVEL::NORMAL);
                break;
            case BG_LEVEL::WARNING_LOW:
                y = 6;
                color = getBandColor(BG_LEVEL::WARNING_LOW);
                break;
            case BG_LEVEL::URGENT_LOW:
                y = 7;
                color = getBandColor(BG_LEVEL::URGENT_LOW);
                break;
            default:
                y = 7;
                color = COLOR_GRAY;
                break;
        }

#ifdef DEBUG_DISPLAY
        pixels += to_string(y) + "(" + to_string(average) + ")" + " ";
#endif

        DisplayManager.drawPixel(x_position + length - 1 - i, y, color);
    }

#ifdef DEBUG_DISPLAY
    DEBUG_PRINTLN(pixels);
#endif
}
