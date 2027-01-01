#include "faces/FaceSet.h"

#include "faces/32x8/BGDisplayFaceBatteryUptime.h"
#include "faces/32x8/BGDisplayFaceBigText.h"
#include "faces/32x8/BGDisplayFaceBigTextDark.h"
#include "faces/32x8/BGDisplayFaceBigTextRainbow.h"
#include "faces/32x8/BGDisplayFaceClock.h"
#include "faces/32x8/BGDisplayFaceDragon.h"
#include "faces/32x8/BGDisplayFaceGraph.h"
#include "faces/32x8/BGDisplayFaceGraphAndBG.h"
#include "faces/32x8/BGDisplayFaceIobCob.h"
#include "faces/32x8/BGDisplayFaceNyanUnicorn.h"
#include "faces/32x8/BGDisplayFacePump.h"
#include "faces/32x8/BGDisplayFaceRaceCar.h"
#include "faces/32x8/BGDisplayFaceRainbowClock.h"
#include "faces/32x8/BGDisplayFaceRainbowMood.h"
#include "faces/32x8/BGDisplayFaceSensor.h"
#include "faces/32x8/BGDisplayFaceSimple.h"
#include "faces/32x8/BGDisplayFaceSimpleDark.h"
#include "faces/32x8/BGDisplayFaceTimeOnly.h"
#include "faces/32x8/BGDisplayFaceUnicorn.h"
#include "faces/32x8/BGDisplayFaceValueAndDiff.h"
#include "utilities/Common.h"

static_assert(MATRIX_WIDTH == 32 && MATRIX_HEIGHT == 8, "These faces are drawn for 32x8 pixels.");

vector<RegisteredClockFace> FaceSet::create() {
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
