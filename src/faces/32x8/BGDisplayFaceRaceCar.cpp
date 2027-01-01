#include "faces/32x8/BGDisplayFaceRaceCar.h"

#include "globals.h"
#include "managers/BGDisplayManager.h"

static const int AREA_WIDTH = 17;
static const int AREA_HEIGHT = 8;
static const int CAR_X = 7;
static const int CAR_Y = 2;

// No green, yellow or red in the car or the road: those are glucose colors.
static const uint16_t BODY = COLOR_WHITE;
static const uint16_t HELMET = COLOR_MAGENTA;
static const uint16_t WHEEL = COLOR_BLUE;
static const uint16_t SPOKE = COLOR_CYAN;
static const uint16_t ROAD = COLOR_BLUE;

// B body, H the driver's helmet; the nose points at the reading.
static const char* const CAR_ART[] = {
    "....HH...",  //
    "BBBBBBB..",  //
    "BBBBBBBBB",  //
};
static const int SPEED_LINE_OFFSETS[] = {0, 4, 2, 5};
static const int WHEELS[] = {CAR_X + 1, CAR_X + 6};

// Old data draws every other pixel of the race in the old-data color, so it looks faded in any of them.
void BGDisplayFaceRaceCar::putRacePixel(int x, int y, uint16_t color, bool dataIsOld) {
    if (!dataIsOld) {
        DisplayManager.drawPixel(x, y, color);
    } else if ((x + y) % 2 == 0) {
        DisplayManager.drawPixel(x, y, getDataOldColor());
    }
}

unsigned long BGDisplayFaceRaceCar::getAnimationStepMillis() {
    return getStepMillis(SettingsManager.settings.face_race_car.speed);
}

void BGDisplayFaceRaceCar::drawRace(int sgv, bool dataIsOld, unsigned long frame) {
    BG_LEVEL level = dataIsOld ? BG_LEVEL::INVALID : bgDisplayManager.getGlucoseBands().level(sgv);
    int quarter = dataIsOld ? 0 : getWarningQuarter(sgv, level);

    DisplayManager.clearMatrixPart(0, 0, AREA_WIDTH, AREA_HEIGHT);
    // Dashes stream away from the car while the glucose stripes run toward it.
    for (int line = 0; line < 4; line++) {
        for (int x = 0; x < CAR_X; x++) {
            if ((x + frame + SPEED_LINE_OFFSETS[line]) % 7 >= 3) {
                continue;
            }
            putRacePixel(
                x, CAR_Y + line, getMotionColor(level, quarter, CAR_X - 1 - x + line, frame), dataIsOld);
        }
    }

    for (int x = 0; x < AREA_WIDTH - 1; x++) {
        if ((x + frame) % 4 < 2) {
            putRacePixel(x, AREA_HEIGHT - 1, ROAD, dataIsOld);
        }
    }

    for (int row = 0; row < 3; row++) {
        for (int col = 0; CAR_ART[row][col] != '\0'; col++) {
            char cell = CAR_ART[row][col];
            if (cell == '.') {
                continue;
            }
            putRacePixel(CAR_X + col, CAR_Y + row, cell == 'H' ? HELMET : BODY, dataIsOld);
        }
    }

    bool spin = frame % 2 == 1;
    for (int wheel : WHEELS) {
        putRacePixel(wheel, CAR_Y + 3, spin ? SPOKE : WHEEL, dataIsOld);
        putRacePixel(wheel + 1, CAR_Y + 3, spin ? WHEEL : SPOKE, dataIsOld);
    }
}

void BGDisplayFaceRaceCar::showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) {
    drawRace(readings.back().sgv, false, frame);
}

void BGDisplayFaceRaceCar::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    GlucoseReading lastReading = readings.back();

    // A fresh race is drawn at its current step by the display manager right after this.
    drawRace(lastReading.sgv, dataIsOld, 0);

    showReading(lastReading, MATRIX_WIDTH - 1, 6, TEXT_ALIGNMENT::RIGHT, FONT_TYPE::MEDIUM, dataIsOld);

    // Age indicator lives to the right of the race.
    drawTimerBlocks(lastReading, 16, 16, 7);
}
