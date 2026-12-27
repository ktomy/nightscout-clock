#ifndef SETTINGSMIGRATION_H
#define SETTINGSMIGRATION_H

#include <ArduinoJson.h>

#include <cstring>

// Brings settings saved by an earlier firmware to the current format, for the changes that laying them
// over the factory settings (SettingsOverlay.h) cannot handle. A new setting, or a new face in `faces`,
// needs no step here, only its factory value.
//
// To add a step, raise CONFIG_VERSION here and in web/src/js/schema.js, whose migrateSettings() does the
// same for settings files. A step only adds keys: it never removes a key or changes what one means, so a
// clock that goes back to an earlier firmware still finds its settings. A step can also run on settings
// it has already migrated, after an earlier firmware saved them.

// The version of the settings format, saved as `config_version`. Settings without it are version 0.
constexpr int CONFIG_VERSION = 1;

// The faces that version 0 knew, all of them active unless `inactive_faces` named them. Never add to it.
// The first 12 are in 1.0.0's order, which was their numeric ID.
inline const char* const VERSION_0_FACES[] = {
    "simple",        "graph",         "graph_and_bg",  "big_text",         "value_and_diff",
    "clock",         "unicorn",       "time_only",     "simple_dark",      "race_car",
    "dragon",        "big_text_dark", "rainbow_clock", "big_text_rainbow", "rainbow_mood",
    "battery_uptime"};
constexpr int NUMBERED_FACE_COUNT = 12;

// The ID of the face that 1.0.0 stored as this number, or nullptr.
inline const char* numberedFaceId(int number) {
    return number >= 0 && number < NUMBERED_FACE_COUNT ? VERSION_0_FACES[number] : nullptr;
}

// Version 1 keeps each face's active flag and settings in `faces`, by face ID. Version 0 had a list of
// the faces switched off, and a top-level block for each face with settings.
inline void migrateToVersion1(JsonObject saved) {
    JsonVariantConst inactiveFaces = saved["inactive_faces"];
    if (inactiveFaces.is<JsonArrayConst>()) {
        JsonArrayConst inactiveIds = inactiveFaces.as<JsonArrayConst>();
        for (const char* faceId : VERSION_0_FACES) {
            bool active = true;
            for (JsonVariantConst entry : inactiveIds) {
                const char* id =
                    entry.is<int>() ? numberedFaceId(entry.as<int>()) : entry.as<const char*>();
                if (id != nullptr && strcmp(id, faceId) == 0) {
                    active = false;
                }
            }
            saved["faces"][faceId]["active"] = active;
        }
    }

    static const struct {
        const char* key;
        const char* faceId;
    } FACE_BLOCKS[] = {
        {"face_big_text", "big_text"},           {"face_unicorn", "unicorn"},
        {"face_race_car", "race_car"},           {"face_simple_dark", "simple_dark"},
        {"face_big_text_dark", "big_text_dark"}, {"face_dragon", "dragon"},
    };
    for (const auto& block : FACE_BLOCKS) {
        JsonObjectConst faceSettings = saved[block.key];
        for (JsonPairConst setting : faceSettings) {
            saved["faces"][block.faceId][setting.key()] = setting.value();
        }
    }

    // Both dark faces used this color.
    JsonVariantConst darkColor = saved["face_simple_dark"]["value_color"];
    if (darkColor.is<const char*>()) {
        saved["faces"]["big_text_dark"]["value_color"] = darkColor;
    }
}

// Settings of the current version, or of a newer one, are left as they are.
inline void migrateSettings(JsonObject saved, int version) {
    if (version < 1) {
        migrateToVersion1(saved);
    }
    if (version < CONFIG_VERSION) {
        saved["config_version"] = CONFIG_VERSION;
    }
}

#endif
