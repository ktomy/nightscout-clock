#include "SettingsSchedule.h"

#include <Arduino.h>

#include "SettingsMigration.h"
#include "SettingsTime.h"
#include "globals.h"

// The brightness of a glucose band; 0, meaning the row's own brightness, when it is missing or unknown.
static int readBandBrightness(JsonVariantConst value) {
    const int brightness = value | 0;
    return ScheduleBrightness::isKnown(brightness) ? brightness : 0;
}

String readFaceId(JsonVariantConst value) {
    if (value.is<int>()) {
        const char* id = numberedFaceId(value.as<int>());
        if (id != nullptr) {
            return id;
        }
    }
    // Any other value is kept, and an unknown one is ignored like any unknown face.
    return value.as<String>();
}

std::vector<FaceScheduleEntry> readFaceSchedule(JsonVariantConst configured) {
    std::vector<FaceScheduleEntry> entries;
    if (!configured.is<JsonArrayConst>()) {
        return entries;
    }

    for (JsonVariantConst item : configured.as<JsonArrayConst>()) {
        if (entries.size() >= FACE_SCHEDULE_MAX_ENTRIES) {
            break;
        }
        if (!item.is<JsonObjectConst>()) {
            continue;
        }

        FaceScheduleEntry entry;
        entry.startMinutes = parseTimeOfDayMinutes(item["time"].as<String>());
        entry.face = readFaceId(item["face"]);
        entry.brightness.inRange = item["brightness"] | 0;
        entry.brightness.warning = readBandBrightness(item["brightness_warning"]);
        entry.brightness.urgent = readBandBrightness(item["brightness_urgent"]);

        if (entry.startMinutes < 0 || !ScheduleBrightness::isKnown(entry.brightness.inRange)) {
            DEBUG_PRINTLN("Ignoring a schedule row that cannot be applied");
            continue;
        }

        entries.push_back(entry);
    }

    return entries;
}

void writeFaceSchedule(
    JsonDocument& doc, const char* key, const std::vector<FaceScheduleEntry>& entries) {
    doc.remove(key);

    JsonArray configured = doc[key].to<JsonArray>();
    for (const FaceScheduleEntry& entry : entries) {
        JsonObject item = configured.add<JsonObject>();
        item["time"] = minutesAsTimeOfDay(entry.startMinutes);
        item["face"] = entry.face;
        item["brightness"] = entry.brightness.inRange;
        if (entry.brightness.warning != 0) {
            item["brightness_warning"] = entry.brightness.warning;
        }
        if (entry.brightness.urgent != 0) {
            item["brightness_urgent"] = entry.brightness.urgent;
        }
    }
}
