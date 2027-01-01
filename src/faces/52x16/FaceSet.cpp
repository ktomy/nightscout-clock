#include "faces/FaceSet.h"

#include "faces/52x16/BGDisplayFaceAnimals.h"
#include "faces/52x16/BGDisplayFaceDevices.h"
#include "faces/52x16/BGDisplayFaceGraph.h"
#include "faces/52x16/BGDisplayFaceText.h"
#include "faces/52x16/BGDisplayFaceTime.h"
#include "utilities/Common.h"

static_assert(MATRIX_WIDTH == 52 && MATRIX_HEIGHT == 16, "These faces are drawn for 52x16 pixels.");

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
