// Tests how saved settings of earlier firmwares are migrated, and laid over the factory settings after
// it.

#include <ArduinoJson.h>

#include <cassert>
#include <cstdio>

#include "settings/SettingsMigration.h"
#include "settings/SettingsOverlay.h"

// "new_face" stands for a face added after version 0.
static const char* FACTORY = R"({"default_face": "big_text", "faces": {
    "simple": {"active": false}, "graph": {"active": false}, "big_text": {"active": true, "age_dots": "on"},
    "unicorn": {"active": true, "mane": "moving", "speed": "normal"},
    "simple_dark": {"active": false, "value_color": "white"},
    "big_text_dark": {"active": false, "value_color": "white", "age_dots": "off"},
    "new_face": {"active": false}}})";

static JsonDocument parse(const char* json) {
    JsonDocument doc;
    assert(!deserializeJson(doc, json));
    return doc;
}

// The settings a clock starts with, as SettingsManager combines them.
static JsonDocument boot(const char* savedJson) {
    JsonDocument saved = parse(savedJson);
    migrateSettings(saved.as<JsonObject>(), saved["config_version"] | 0);
    JsonDocument doc = parse(FACTORY);
    overlaySettings(doc.as<JsonVariant>(), saved.as<JsonVariantConst>());
    return doc;
}

static void selectionIsKeptAndNewFacesTakeTheFactoryValue() {
    JsonDocument doc = boot(R"({"inactive_faces": ["big_text", "graph"]})");
    assert(doc["faces"]["big_text"]["active"] == false);
    assert(doc["faces"]["graph"]["active"] == false);
    assert(doc["faces"]["simple"]["active"] == true);
    assert(doc["faces"]["new_face"]["active"] == false);
    assert(doc["config_version"] == CONFIG_VERSION);
    assert(doc["inactive_faces"].size() == 2);  // kept for an older firmware
}

static void everyFaceActiveStaysSo() {
    JsonDocument doc = boot(R"({"inactive_faces": []})");
    for (const char* id : VERSION_0_FACES)
        assert(doc["faces"][id]["active"] == true);
    assert(doc["faces"]["new_face"]["active"] == false);
}

static void numericIdsFrom100() {
    JsonDocument doc = boot(R"({"inactive_faces": [3, 11, 99]})");
    assert(doc["faces"]["big_text"]["active"] == false);
    assert(doc["faces"]["big_text_dark"]["active"] == false);
    assert(doc["faces"]["simple"]["active"] == true);
}

static void faceSettingsMoveAndTheDarkColorIsCopiedToBoth() {
    JsonDocument doc =
        boot(R"({"face_unicorn": {"mane": "still"}, "face_big_text_dark": {"age_dots": "on"},
        "face_simple_dark": {"value_color": "cyan"}})");
    assert(doc["faces"]["unicorn"]["mane"] == "still");
    assert(doc["faces"]["unicorn"]["speed"] == "normal");
    assert(doc["faces"]["simple_dark"]["value_color"] == "cyan");
    assert(doc["faces"]["big_text_dark"]["value_color"] == "cyan");
    assert(doc["faces"]["big_text_dark"]["age_dots"] == "on");
    // No inactive_faces: the factory selection applies.
    assert(doc["faces"]["unicorn"]["active"] == true);
    assert(doc["faces"]["simple"]["active"] == false);
}

static void oldKeysOfTheWrongTypeAreSkipped() {
    JsonDocument doc = boot(R"({"inactive_faces": "graph", "face_unicorn": 3, "face_simple_dark": []})");
    assert(doc["faces"]["big_text"]["active"] == true);
    assert(doc["faces"]["simple"]["active"] == false);
    assert(doc["faces"]["unicorn"]["mane"] == "moving");
    assert(doc["faces"]["big_text_dark"]["value_color"] == "white");
}

static void currentAndNewerSettingsAreLeftAlone() {
    for (const char* json :
         {R"({"config_version":1,"inactive_faces":[],"faces":{"simple":{"active":false}}})",
          R"({"config_version":9,"inactive_faces":[],"faces":{"simple":{"active":false}}})"}) {
        JsonDocument doc = parse(json);
        migrateSettings(doc.as<JsonObject>(), doc["config_version"] | 0);
        assert(doc == parse(json));
    }
}

static void runningTheStepAgainGivesTheSameResult() {
    JsonDocument once = parse(R"({"inactive_faces": [0], "face_dragon": {"speed": "calm"}})");
    migrateSettings(once.as<JsonObject>(), 0);
    JsonDocument twice = once;
    migrateSettings(twice.as<JsonObject>(), 0);
    assert(once == twice);
}

int main() {
    selectionIsKeptAndNewFacesTakeTheFactoryValue();
    everyFaceActiveStaysSo();
    numericIdsFrom100();
    faceSettingsMoveAndTheDarkColorIsCopiedToBoth();
    oldKeysOfTheWrongTypeAreSkipped();
    currentAndNewerSettingsAreLeftAlone();
    runningTheStepAgainGivesTheSameResult();
    std::puts("test_settings_migration: all assertions passed");
    return 0;
}
