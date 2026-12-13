#ifndef NightscoutProperties_h
#define NightscoutProperties_h

#include <ArduinoJson.h>

#include <utility>

#include "readings/DeviceValues.h"

// This header needs only ArduinoJson, not Arduino, so that test/ can compile it on the host.
//
// Nightscout calculates these values itself, with the limits set there, and leaves out each one whose
// plugin is not enabled.
const char* const NIGHTSCOUT_PROPERTIES_PATH = "api/v2/properties/iob,cob,upbat,pump,sage,cage,iage";

inline float readNightscoutNumber(JsonVariantConst value) {
    return value.is<float>() ? value.as<float>() : NAN;
}

// One of the ages: {"found": true, "treatmentDate": <ms>, "level": <level>}.
inline DeviceAge readNightscoutAge(JsonVariantConst source) {
    DeviceAge age;
    const unsigned long long changedMillis = source["treatmentDate"] | 0ULL;
    age.known = (source["found"] | false) && changedMillis > 0;
    if (age.known) {
        age.changedEpoch = changedMillis / 1000;
        age.level = deviceLevel(source["level"] | 0);
    }
    return age;
}

inline DeviceBattery readNightscoutBattery(
    JsonVariantConst value, JsonVariantConst level, bool isPercent) {
    DeviceBattery battery;
    if (!value.is<float>()) {
        return battery;
    }
    battery.kind = isPercent ? BatteryKind::PERCENT : BatteryKind::VOLTS;
    battery.level = deviceLevel(level | 0);
    if (isPercent) {
        const float percent = value.as<float>();
        battery.percent = percent <= 0 ? 0 : percent >= 100 ? 100 : static_cast<uint8_t>(percent + 0.5f);
    }
    return battery;
}

// Reads a properties answer from text or a stream. On success replaces all of `values`, so what
// Nightscout no longer has is missing again, and returns true. Returns false for an answer that is not
// JSON or is cut off, and leaves `values` alone.
template <typename TInput>
bool readNightscoutProperties(TInput&& input, unsigned long long nowEpoch, DeviceValues& values) {
    // "pump" carries the whole device status, with the predictions of a looping app, and "upbat" half an
    // hour of statuses, so only the fields used are kept.
    JsonDocument filter;
    filter["iob"]["iob"] = true;
    filter["cob"]["cob"] = true;
    filter["upbat"]["min"]["battery"] = true;
    filter["upbat"]["min"]["notification"] = true;
    filter["pump"]["data"]["battery"] = true;
    for (const char* event : {"Sensor Start", "Sensor Change"}) {
        filter["sage"][event] = true;
    }
    filter["sage"]["min"] = true;
    filter["cage"] = true;
    filter["iage"] = true;

    // What the filter leaves out still counts as nesting, and device statuses can be deeper than the
    // default limit of 10.
    JsonDocument doc;
    DeserializationError error = deserializeJson(
        doc, std::forward<TInput>(input), DeserializationOption::Filter(filter),
        DeserializationOption::NestingLimit(20));
    if (error || !doc.is<JsonObject>()) {
        return false;
    }

    DeviceValues read;
    read.iob = readNightscoutNumber(doc["iob"]["iob"]);
    read.cob = readNightscoutNumber(doc["cob"]["cob"]);
    JsonVariantConst uploader = doc["upbat"]["min"];
    read.uploader = readNightscoutBattery(uploader["battery"], uploader["notification"], true);
    JsonVariantConst pump = doc["pump"]["data"]["battery"];
    read.pump = readNightscoutBattery(pump["value"], pump["level"], pump["unit"] == "percent");
    // "min" names the later of the two events that begin a sensor.
    read.sensor = readNightscoutAge(doc["sage"][doc["sage"]["min"] | "Sensor Start"]);
    read.cannula = readNightscoutAge(doc["cage"]);
    read.insulin = readNightscoutAge(doc["iage"]);
    read.updatedEpoch = nowEpoch;
    values = read;
    return true;
}

#endif
