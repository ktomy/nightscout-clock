#include "faces/BGDisplayFaceBatteryUptime.h"
#include "faces/BGDisplayFaceBigText.h"
#include "faces/BGDisplayFaceBigTextDark.h"
#include "faces/BGDisplayFaceBigTextRainbow.h"
#include "faces/BGDisplayFaceClock.h"
#include "faces/BGDisplayFaceDragon.h"
#include "faces/BGDisplayFaceGraph.h"
#include "faces/BGDisplayFaceGraphAndBG.h"
#include "faces/BGDisplayFaceIobCob.h"
#include "faces/BGDisplayFaceNyanUnicorn.h"
#include "faces/BGDisplayFacePump.h"
#include "faces/BGDisplayFaceRaceCar.h"
#include "faces/BGDisplayFaceRainbowClock.h"
#include "faces/BGDisplayFaceRainbowMood.h"
#include "faces/BGDisplayFaceSensor.h"
#include "faces/BGDisplayFaceSimple.h"
#include "faces/BGDisplayFaceSimpleDark.h"
#include "faces/BGDisplayFaceTimeOnly.h"
#include "faces/BGDisplayFaceUnicorn.h"
#include "faces/BGDisplayFaceValueAndDiff.h"
#include "faces/FaceSet.h"

static_assert(MATRIX_WIDTH == 32 && MATRIX_HEIGHT == 8, "These faces are drawn for 32x8 pixels.");

std::vector<RegisteredClockFace> FaceSet::create() {
    return {
        {"simple", "Simple", new BGDisplayFaceSimple()},
        {"graph", "Full graph", new BGDisplayFaceGraph()},
        {"graph_and_bg", "Graph and BG", new BGDisplayFaceGraphAndBG()},
        {"big_text", "Big text", new BGDisplayFaceBigText()},
        {"value_and_diff", "Value and diff", new BGDisplayFaceValueAndDiff()},
        {"clock", "Clock and value", new BGDisplayFaceClock()},
        {"unicorn", "Unicorn", new BGDisplayFaceUnicorn()},
        {"time_only", "Time only", new BGDisplayFaceTimeOnly()},
        {"simple_dark", "Simple (dark)", new BGDisplayFaceSimpleDark()},
        {"race_car", "Race car", new BGDisplayFaceRaceCar()},
        {"dragon", "Dragon", new BGDisplayFaceDragon()},
        {"big_text_dark", "Big text (dark)", new BGDisplayFaceBigTextDark()},
        {"rainbow_clock", "Rainbow clock", new BGDisplayFaceRainbowClock()},
        {"big_text_rainbow", "Rainbow big text", new BGDisplayFaceBigTextRainbow()},
        {"rainbow_mood", "Rainbow mood", new BGDisplayFaceRainbowMood()},
        {"battery_uptime", "Battery and uptime", new BGDisplayFaceBatteryUptime()},
        {"sensor", "Sensor age and uploader battery", new BGDisplayFaceSensor()},
        {"pump", "Pump age and battery", new BGDisplayFacePump()},
        {"iob_cob", "IoB and CoB", new BGDisplayFaceIobCob()},
    };
}

BGDisplayFace& FaceSet::surprise() {
    static BGDisplayFaceNyanUnicorn face;
    return face;
}
