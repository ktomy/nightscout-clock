// Tests how Nightscout's calculated properties are read. Needs ArduinoJson, which run_tests.sh finds
// once the firmware was built; without it, the test is skipped.

#include <cstdio>

#if __has_include(<ArduinoJson.h>)

#include <cassert>
#include <cmath>
#include <string>

#include "NightscoutProperties.h"

static const unsigned long long NOW = 1800000000ULL;

static const char* FULL = R"({
 "iob":{"iob":2.064,"source":"Loop","mills":1799999900000},
 "cob":{"cob":29.53,"mills":1799999900000},
 "upbat":{"level":25,"display":"18%","status":"urgent","devices":{"a":{"statuses":[{"uploader":{"battery":99}}]}},
          "min":{"battery":18,"notification":2}},
 "pump":{"pump":{"battery":{"percent":64}},"data":{"level":-3,"battery":{"value":64,"unit":"percent","level":1}}},
 "sage":{"Sensor Start":{"found":true,"treatmentDate":1799650800000,"level":-3},
         "Sensor Change":{"found":false},"min":"Sensor Start"},
 "cage":{"found":true,"treatmentDate":1799809200000,"level":1},
 "iage":{"found":false,"treatmentDate":null,"level":-3}})";

static void readsEveryValue() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(v.updatedEpoch == NOW);
    assert(std::fabs(v.iob - 2.064f) < 0.001f && std::fabs(v.cob - 29.53f) < 0.001f);
    assert(v.uploader.kind == BatteryKind::PERCENT && v.uploader.percent == 18);
    assert(v.uploader.level == DeviceLevel::URGENT);
    assert(v.pump.kind == BatteryKind::PERCENT && v.pump.percent == 64);
    assert(v.pump.level == DeviceLevel::WARNING);
    assert(
        v.sensor.known && v.sensor.changedEpoch == 1799650800ULL && v.sensor.level == DeviceLevel::OK);
    assert(v.cannula.known && v.cannula.level == DeviceLevel::WARNING);
    assert(!v.insulin.known);
}

static void anEmptyAnswerClearsTheValues() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(readNightscoutProperties("{}", NOW + 300, v));
    assert(std::isnan(v.iob) && std::isnan(v.cob) && !v.sensor.known && !v.cannula.known);
    assert(v.uploader.kind == BatteryKind::NONE && v.pump.kind == BatteryKind::NONE);
    assert(v.updatedEpoch == NOW + 300);
}

static void missingPartsLeaveTheOthers() {
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"iob":{"iob":1.5},"cob":{"cob":null},"upbat":{"display":"?%","devices":{}},)"
        R"("pump":{"data":{"battery":{"value":1.36,"unit":"volts","level":-3}}},)"
        R"("sage":{"Sensor Start":{"found":false},"min":"Sensor Start"}})",
        NOW, v));
    assert(v.iob == 1.5f && std::isnan(v.cob) && !v.sensor.known);
    assert(v.uploader.kind == BatteryKind::NONE && v.pump.kind == BatteryKind::VOLTS);
}

static void aSensorChangeIsUsedWhenItIsTheLatest() {
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"sage":{"Sensor Start":{"found":true,"treatmentDate":1000000,"level":2},)"
        R"("Sensor Change":{"found":true,"treatmentDate":2000000,"level":0},"min":"Sensor Change"}})",
        NOW, v));
    assert(v.sensor.changedEpoch == 2000 && v.sensor.level == DeviceLevel::OK);
}

static void anUnreadableAnswerKeepsTheValues() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(!readNightscoutProperties("<!DOCTYPE html><html></html>", NOW + 300, v));
    assert(!readNightscoutProperties(std::string(FULL).substr(0, 300), NOW + 300, v));
    assert(v.updatedEpoch == NOW && v.sensor.known);
}

static void deeplyNestedPredictionsAreSkipped() {
    std::string deep = std::string(14, '[') + "1" + std::string(14, ']');
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"pump":{"openaps":{"suggested":)" + deep +
            R"(},"data":{"battery":{"value":50,"unit":"percent","level":-3}}}})",
        NOW, v));
    assert(v.pump.percent == 50);
}

int main() {
    readsEveryValue();
    anEmptyAnswerClearsTheValues();
    missingPartsLeaveTheOthers();
    aSensorChangeIsUsedWhenItIsTheLatest();
    anUnreadableAnswerKeepsTheValues();
    deeplyNestedPredictionsAreSkipped();
    std::puts("test_nightscout_properties: all assertions passed");
    return 0;
}

#else

int main() {
    std::puts("SKIP: ArduinoJson is not installed");
    return 0;
}

#endif
