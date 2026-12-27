#ifndef SettingsSchedule_h
#define SettingsSchedule_h

#include <Arduino.h>
#include <ArduinoJson.h>

#include <vector>

#include "ScheduleBrightness.h"

// From this time of day, show this face at this brightness, which can differ between glucose bands.
struct FaceScheduleEntry {
    int startMinutes = 0;  // minutes since midnight, 0-1439
    String face;
    ScheduleBrightness brightness;
};

#define FACE_SCHEDULE_MAX_ENTRIES 8

// A face ID from the config. Clocks set up on 1.0.0 or earlier stored faces as numbers; those
// are read as the string ID of the face that had that number.
String readFaceId(JsonVariantConst value);
std::vector<FaceScheduleEntry> readFaceSchedule(JsonVariantConst configured);
void writeFaceSchedule(
    JsonDocument& doc, const char* key, const std::vector<FaceScheduleEntry>& entries);

#endif
