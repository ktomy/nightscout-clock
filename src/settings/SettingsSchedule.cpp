#include "settings/SettingsSchedule.h"

#include "globals.h"
#include "settings/SettingsMigration.h"
#include "settings/SettingsTime.h"
#include "utilities/Common.h"

string readFaceId(JsonVariantConst value) {
    if (value.is<int>()) {
        const char* id = numberedFaceId(value.as<int>());
        if (id != nullptr) {
            return id;
        }
    }
    // Any other value is kept, and an unknown one is ignored like any unknown face.
    return value.as<string>();
}

vector<FaceScheduleEntry> readFaceSchedule(JsonVariantConst configured) {
    vector<FaceScheduleEntry> entries;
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
        entry.startMinutes = parseTimeOfDayMinutes(item["time"].as<string>());
        entry.face = readFaceId(item["face"]);
        entry.brightness = item["brightness"] | 0;

        const bool brightnessIsKnown = (entry.brightness >= 1 && entry.brightness <= 10) ||
                                       (entry.brightness >= 100 && entry.brightness <= 102);
        if (entry.startMinutes < 0 || !brightnessIsKnown) {
            DEBUG_PRINTLN("Ignoring a schedule row that cannot be applied");
            continue;
        }

        entries.push_back(entry);
    }

    return entries;
}

void writeFaceSchedule(JsonDocument& doc, const char* key, const vector<FaceScheduleEntry>& entries) {
    doc.remove(key);

    JsonArray configured = doc[key].to<JsonArray>();
    for (const FaceScheduleEntry& entry : entries) {
        JsonObject item = configured.add<JsonObject>();
        item["time"] = minutesAsTimeOfDay(entry.startMinutes);
        item["face"] = entry.face;
        item["brightness"] = entry.brightness;
    }
}
