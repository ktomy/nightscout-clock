#include "faces/52x16/BGDisplayFaceAnimals.h"

#include <algorithm>
#include <cmath>

#include "faces/52x16/Sprites.h"
#include "fonts/PixelFonts.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "platform/System.h"
#include "utilities/Common.h"

static const float PI = 3.14159265f;

// One of the red, green and blue parts of a color between two colors, where it is `mask` at `shift`.
static uint16_t mixChannel(uint16_t from, uint16_t to, float share, int shift, int mask) {
    int a = from >> shift & mask;
    int b = to >> shift & mask;
    return static_cast<uint16_t>(static_cast<int>(std::lround(a + (b - a) * share)) << shift);
}

// Between two colors; `share` of the second one, 0 to 1.
static uint16_t mix(uint16_t from, uint16_t to, float share) {
    return mixChannel(from, to, share, 11, 0x1F) | mixChannel(from, to, share, 5, 0x3F) |
           mixChannel(from, to, share, 0, 0x1F);
}

static uint16_t darker(uint16_t color, float share) { return mix(0, color, share); }

// Below an eighth of the brightness range the LEDs have too few steps for shades.
static bool showsShades() {
    return DisplayManager.getBrightness() >= MIN_BRIGHTNESS + (MAX_BRIGHTNESS - MIN_BRIGHTNESS) / 8;
}

// A place in an endless row of colors that runs through them in turn and comes around.
static uint16_t colorAlong(const uint16_t* colors, int count, float position) {
    position = std::fmod(std::fmod(position, count) + count, count);
    int index = static_cast<int>(position) % count;
    float share = position - std::floor(position);
    if (!showsShades()) {
        return colors[share < 0.5f ? index : (index + 1) % count];
    }
    return mix(colors[index], colors[(index + 1) % count], share);
}

static const uint16_t HORN = 0xFE49;   // gold
static const uint16_t CREAM = 0xF79D;  // white with a little yellow
static const uint16_t PINK = 0xFB56;

void BGDisplayFaceWithPicture::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    GlucoseReading reading = readings.back();
    string text = textOf(reading);
    // A fresh picture is drawn at its current step by the display manager right after this.
    drawPicture(reading, dataIsOld, 0);
    constexpr int X = PICTURE_WIDTH + 1;
    TextStyle style = fitting(text, MATRIX_WIDTH - X, FROM_LARGE);
    int width = widthOf(text, style);
    int x = centered(width, X, MATRIX_WIDTH);
    drawText(
        text, x, (MATRIX_HEIGHT - 1 - style.font->capitalHeight) / 2, style,
        colorOf(reading, dataIsOld));
    drawAgeBar(reading, X, MATRIX_WIDTH);
}

void BGDisplayFaceWithPicture::showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) {
    DisplayManager.clearMatrixPart(0, 0, PICTURE_WIDTH, MATRIX_HEIGHT);
    drawPicture(readings.back(), false, frame);
}

unsigned long BGDisplayFaceUnicorn::getAnimationStepMillis() {
    auto unicorn = SettingsManager.settings.face_unicorn;
    return unicorn.mane_moving ? getStepMillis(unicorn.speed) : 0;
}

uint16_t BGDisplayFaceUnicorn::maneColor(
    GlucoseReading reading, int band, int column, unsigned long frame) {
    BG_LEVEL level = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    bool moving = SettingsManager.settings.face_unicorn.mane_moving;
    MANE_FLOW flow = SettingsManager.settings.face_unicorn.flow;

    // The colors in the order they follow each other.
    uint16_t colors[6];
    if (level == BG_LEVEL::NORMAL || level == BG_LEVEL::INVALID) {
        std::copy(std::begin(IN_RANGE_COLORS), std::end(IN_RANGE_COLORS), colors);
    } else {
        // Shades of the range's color, so the mane keeps its strands; near urgent that color comes in.
        uint16_t color = getBandColor(level);
        bool low = level == BG_LEVEL::WARNING_LOW;
        bool nearUrgent = !isUrgent(level) && getWarningQuarter(reading.sgv, level) >= 2;
        uint16_t second = nearUrgent ? getBandColor(low ? BG_LEVEL::URGENT_LOW : BG_LEVEL::URGENT_HIGH)
                                     : darker(color, isUrgent(level) ? 0.35f : 0.6f);
        for (int i = 0; i < 6; i++) {
            colors[i] = i % 2 == 0 ? color : second;
        }
    }

    if (!moving) {
        return colors[band];
    }
    float step = static_cast<float>(frame % 1200);
    switch (flow) {
        case MANE_FLOW::BACK:
            // From the crest out to the tips.
            return colorAlong(colors, 6, (static_cast<float>(column) - step) / 4 + band * 0.5f);
        case MANE_FLOW::RUN: {
            // The strands keep their colors while a light runs along each, at its own times.
            float place = std::fmod(step * (0.8f + 0.1f * (band * 2 % 3)) + band * 11, 30.0f);
            float distance = static_cast<float>(column) - 8 - place;
            float light = distance > 0 ? 1 - distance : 1 + distance / 5;  // with a tail behind it
            return light > 0 ? mix(colors[band], lighten(colors[band]), light * 0.8f) : colors[band];
        }
        default:
            return colorAlong(colors, 6, static_cast<float>(band) - step / 4);
    }
}

uint16_t BGDisplayFaceUnicorn::partColor(
    char part, int column, GlucoseReading reading, bool dataIsOld, unsigned long frame) {
    if (part == 'E') {
        return 0;
    }
    if (dataIsOld) {
        // The strands stay visible in one color.
        bool shaded = part >= '0' && part <= '5' && part % 2 == 1 && showsShades();
        return shaded ? darker(getDataOldColor(), 0.6f) : getDataOldColor();
    }
    switch (part) {
        case 'H':
            return HORN;
        case 'B':
            return CREAM;
        case 'N':
            return PINK;
        default:
            return maneColor(reading, part - '0', column, frame);
    }
}

void BGDisplayFaceUnicorn::drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) {
    // The mane's colors change along it, so each pixel is colored here.
    for (int row = 0; row < unicornSprite.height; row++) {
        for (int column = 0; column < unicornSprite.width; column++) {
            char part = unicornSprite.partAt(column, row);
            if (part != 0) {
                DisplayManager.blendPixel(
                    1 + column, row, partColor(part, column, reading, dataIsOld, frame),
                    unicornSprite.coverageAt(column, row));
            }
        }
    }
}

unsigned long BGDisplayFaceDragon::getAnimationStepMillis() {
    return getStepMillis(SettingsManager.settings.face_dragon.speed);
}

// Different hues, since shades of one hue look alike on the LEDs; none of them is a glucose color.
static uint16_t dragonColor(char part) {
    switch (part) {
        case 'S':
            return 0x023F;  // blue
        case 'D':
            return 0xA79F;  // pale cyan
        case 'W':
            return 0x073F;  // cyan
        case 'E':
            return 0;
        default:
            return COLOR_WHITE;
    }
}

void BGDisplayFaceDragon::drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) {
    if (dataIsOld) {
        // Every other pixel, so a stale dragon looks faded in any old-data color.
        dragonSprite.drawFaded(0, 0, getDataOldColor());
        return;
    }
    drawFlame(reading, frame);
    dragonSprite.draw(0, 0, dragonColor);
}

void BGDisplayFaceDragon::drawFlame(GlucoseReading reading, unsigned long frame) {
    BG_LEVEL level = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    int quarter = getWarningQuarter(reading.sgv, level);
    bool inRange = level == BG_LEVEL::NORMAL || level == BG_LEVEL::INVALID;
    constexpr int MOUTH_X = 13;
    constexpr float AXIS = 6.5f;
    constexpr float LENGTH = PICTURE_WIDTH - MOUTH_X;
    // The fire flickers over twelve steps.
    float phase = static_cast<float>(frame % 12) * (2 * PI / 12);

    for (int column = MOUTH_X; column < PICTURE_WIDTH; column++) {
        float along = (static_cast<float>(column - MOUTH_X) + 0.5f) / LENGTH;
        // It opens from the mouth, and its end licks up and down.
        float axis = AXIS + std::sin(phase - along * 4) * 1.3f * along;
        float length = 1 - along * (0.86f + 0.14f * std::sin(phase * 2 + 1));
        float half = (0.7f + 4.6f * along) * min(1.0f, 2.2f * length);
        for (int row = 0; row < MATRIX_HEIGHT; row++) {
            float off = std::fabs(static_cast<float>(row) + 0.5f - axis);
            // A pixel is lit when the fire covers most of it.
            if (half - off + 0.5f < 0.5f) {
                continue;
            }
            float flicker = 0.5f * std::sin(phase - column * 0.9f + row * 1.3f);
            // 0 is the hot core, and 3 the edge and the end.
            float heat = std::clamp(2.4f * off / max(half, 0.5f) + 1.6f * along + flicker, 0.0f, 3.0f);
            uint16_t color = inRange
                                 ? colorAlong(IN_RANGE_COLORS, 6, heat)
                                 : getMotionColor(level, quarter, (PICTURE_WIDTH - column) / 2, frame);
            DisplayManager.drawPixel(column, row, color);
        }
    }
}

unsigned long BGDisplayFaceRaceCar::getAnimationStepMillis() {
    return getStepMillis(SettingsManager.settings.face_race_car.speed);
}

// No green, yellow or red in the car or the road: those are glucose colors.
static uint16_t raceCarColor(char part) {
    switch (part) {
        case 'H':
            return COLOR_MAGENTA;
        case 'S':
            return COLOR_BLUE;
        case 'W':
        case 'V':
            return COLOR_CYAN;
        default:
            return COLOR_WHITE;
    }
}

// Old data draws every other pixel of the race in the old-data color, so it looks faded in any.
void BGDisplayFaceRaceCar::putRacePixel(int x, int y, uint16_t color, bool dataIsOld) {
    if (dataIsOld) {
        color = (x + y) % 2 == 0 ? getDataOldColor() : 0;
    }
    DisplayManager.drawPixel(x, y, color);
}

void BGDisplayFaceRaceCar::drawPicture(GlucoseReading reading, bool dataIsOld, unsigned long frame) {
    // CAR_X + CAR_Y is even, so a faded car's pixels follow the same pattern as the race around it.
    const int CAR_X = 0;
    const int CAR_Y = 2;
    const int ROAD_Y = 15;
    BG_LEVEL level =
        dataIsOld ? BG_LEVEL::INVALID : bgDisplayManager.getGlucoseBands().level(reading.sgv);
    int quarter = dataIsOld ? 0 : getWarningQuarter(reading.sgv, level);

    // Dashes stream away over and behind the car, while the glucose stripes run toward it.
    // Each line: its row, and how far its dashes are ahead.
    const int LINES[3][2] = {{0, 0}, {4, 9}, {8, 4}};
    for (int i = 0; i < 3; i++) {
        int row = LINES[i][0];
        int ahead = LINES[i][1];
        for (int x = 0; x < PICTURE_WIDTH; x++) {
            int place = static_cast<int>((x + frame + ahead) % 17);
            if (place < 7) {
                putRacePixel(
                    x, row, getMotionColor(level, quarter, PICTURE_WIDTH - x, frame), dataIsOld);
            }
        }
    }
    for (int x = 0; x < PICTURE_WIDTH; x++) {
        if ((x + frame) % 8 < 5) {
            putRacePixel(x, ROAD_Y, COLOR_BLUE, dataIsOld);
        }
    }

    if (dataIsOld) {
        raceCarSprite.drawFaded(CAR_X, CAR_Y, getDataOldColor());
    } else {
        raceCarSprite.draw(CAR_X, CAR_Y, raceCarColor);
    }

    // The wheels: tires with two spokes that turn.
    const char* const TIRE[] = {" ooo ", "o...o", "o...o", "o...o", " ooo "};
    const char* const SPOKES[][5] = {
        {"     ", "  |  ", "  |  ", "  |  ", "     "},
        {"     ", "   | ", "  |  ", " |   ", "     "},
        {"     ", "     ", " ||| ", "     ", "     "},
        {"     ", " |   ", "  |  ", "   | ", "     "}};
    const int WHEELS_X[2] = {CAR_X + 2, CAR_X + 15};
    for (int wheel = 0; wheel < 2; wheel++) {
        for (int row = 0; row < 5; row++) {
            for (int column = 0; column < 5; column++) {
                char tire = TIRE[row][column];
                if (tire == ' ') {
                    continue;
                }
                uint16_t color = 0;
                if (tire == 'o') {
                    color = COLOR_BLUE;
                } else if (SPOKES[frame % 4][row][column] != ' ') {
                    color = COLOR_WHITE;
                }
                putRacePixel(WHEELS_X[wheel] + column, ROAD_Y - 5 + row, color, dataIsOld);
            }
        }
    }
}

static const int SMILEY_WIDTH = 16;

void BGDisplayFaceRainbowMood::drawMood(GlucoseReading reading, bool dataIsOld) {
    BG_LEVEL level = bgDisplayManager.getGlucoseBands().level(reading.sgv);
    // The expression follows the range, and a fall turns the in-range smile to shock. Each expression
    // swaps between its two moments.
    char mood = 'H';
    if (level == BG_LEVEL::URGENT_LOW || level == BG_LEVEL::WARNING_LOW ||
        reading.trend == BG_TREND::DOUBLE_DOWN || reading.trend == BG_TREND::SINGLE_DOWN) {
        mood = 'S';
    }
    if (level == BG_LEVEL::URGENT_HIGH || level == BG_LEVEL::WARNING_HIGH) {
        mood = 'D';
    }
    if (System::millis() / 400 % 2 == 1) {
        mood = static_cast<char>(mood - 'A' + 'a');
    }
    drawText(string(1, mood), 0, 0, smileys, colorOf(reading, dataIsOld));

    string text = textOf(reading);
    ValueWithArrow place = placeWithArrow(text, SMILEY_WIDTH + 1, MATRIX_WIDTH, FROM_LARGE);
    if (dataIsOld) {
        drawText(text, place.x, place.y, place.style, getDataOldColor());
    } else {
        drawRainbowText(text, place.x, place.y, place.style);
    }
    drawArrow(reading, place.arrowX, place.arrowY, *place.arrows, dataIsOld);
}

void BGDisplayFaceRainbowMood::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    drawMood(readings.back(), dataIsOld);
}

RenderDecision BGDisplayFaceRainbowMood::getRenderDecision(RenderContext ctx) {
    return BGDisplayFace::getRenderDecision(ctx);
}

unsigned long BGDisplayFaceRainbowMood::getAnimationStepMillis() { return 60; }

void BGDisplayFaceRainbowMood::showAnimationFrame(
    const GlucoseReadings& readings, unsigned long /*frame*/) {
    DisplayManager.clearMatrix();
    drawMood(readings.back(), false);
}

static uint32_t nyanStartedMs = 0;

static uint16_t nyanUnicornColor(char part) {
    switch (part) {
        case 'B':
            return CREAM;
        case 'H':
            return HORN;
        case 'E':
            return 0;
        default:
            return PINK;
    }
}

void BGDisplayFaceNyanUnicorn::onActivate() { nyanStartedMs = System::millis(); }

void BGDisplayFaceNyanUnicorn::showReadings(const GlucoseReadings& readings, bool dataIsOld) {
    // It runs to the middle, stays there for a while with the reading beside it, and runs on.
    constexpr int STEP_MS = 26;
    constexpr int PAUSE_MS = 3500;
    constexpr int WIDTH = 17;
    constexpr int RAINBOW_LENGTH = 9;
    string text = textOf(readings.back());
    TextStyle style = {&largeFont};
    int textWidth = widthOf(text, style);
    int pauseX = (MATRIX_WIDTH + textWidth + 2 + RAINBOW_LENGTH - WIDTH) / 2;
    int elapsed = static_cast<int>(System::millis() - nyanStartedMs);
    int pauseAt = (pauseX + WIDTH) * STEP_MS;
    int moving = elapsed < pauseAt ? elapsed : max(pauseAt, elapsed - PAUSE_MS);
    int x = moving / STEP_MS - WIDTH;
    int trot = elapsed / 110;

    const uint16_t RAINBOW[] = {0xF806, 0xFC60, 0xFF40, 0x07E7, 0x05FF, 0xA15F};
    int rainbowX = x - RAINBOW_LENGTH + 4;
    for (int column = max(0, rainbowX); column < min(MATRIX_WIDTH, x + 4); column++) {
        // The whole rainbow waves.
        float top = 2.0f + 0.9f * std::sin((column + trot * 2) * 0.8f);
        for (int row = 0; row < MATRIX_HEIGHT; row++) {
            float place = (static_cast<float>(row) + 0.5f - top) / 2;
            int band = static_cast<int>(std::floor(place));
            if (place >= 0 && band < 6) {
                DisplayManager.blendPixel(column, row, RAINBOW[band], 15);
            }
        }
    }
    const Sprite& sprite = trot % 2 == 0 ? nyanUnicornASprite : nyanUnicornBSprite;
    sprite.draw(x, 0, nyanUnicornColor);

    int textX = rainbowX - 2 - textWidth;
    if (dataIsOld) {
        drawText(text, textX, 2, style, getDataOldColor());
    } else {
        drawRainbowText(text, textX, 2, style);
    }
}
