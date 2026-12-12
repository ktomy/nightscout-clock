// Tests how saved settings are laid over the factory settings, for the faces that stay off after an
// update. Needs ArduinoJson, which run_tests.sh finds once the firmware was built; without it, the test
// is skipped.

#include <cstdio>

#if __has_include(<ArduinoJson.h>)

#include <ArduinoJson.h>

#include <cassert>
#include <string>

#include "SettingsOverlay.h"

static const char* FACTORY =
    R"({"inactive_faces":["graph","sensor","pump","iob_cob"],"device_faces_added":true})";

// The settings the clock starts with, as SettingsManager reads them.
static std::string load(const char* factory, const char* saved) {
    JsonDocument settings;
    JsonDocument savedDoc;
    assert(!deserializeJson(settings, factory));
    assert(!deserializeJson(savedDoc, saved));
    overlaySettings(settings.as<JsonVariant>(), savedDoc.as<JsonVariantConst>());
    keepNewFacesOff(settings.as<JsonVariant>(), savedDoc.as<JsonVariantConst>());
    std::string json;
    serializeJson(settings, json);
    return json;
}

static void addsTheFacesForAnEarlierVersion() {
    assert(
        load(FACTORY, R"({"inactive_faces":["dragon"]})") ==
        R"({"inactive_faces":["dragon","sensor","pump","iob_cob"],"device_faces_added":true})");
}

static void keepsAFaceTurnedOnLater() {
    const char* saved = R"({"inactive_faces":["pump"],"device_faces_added":true})";
    assert(load(FACTORY, saved) == saved);
}

static void usesTheFactoryListWhenNoneIsSaved() { assert(load(FACTORY, "{}") == FACTORY); }

static void addsNoDuplicates() {
    assert(
        load(FACTORY, R"({"inactive_faces":["sensor"]})") ==
        R"({"inactive_faces":["sensor","pump","iob_cob"],"device_faces_added":true})");
}

// The clock preview starts from the page's settings alone.
static void doesNothingWithoutFactorySettings() {
    assert(load("{}", R"({"inactive_faces":[]})") == R"({"inactive_faces":[]})");
}

int main() {
    addsTheFacesForAnEarlierVersion();
    keepsAFaceTurnedOnLater();
    usesTheFactoryListWhenNoneIsSaved();
    addsNoDuplicates();
    doesNothingWithoutFactorySettings();
    std::puts("test_settings_overlay: all assertions passed");
    return 0;
}

#else

int main() {
    std::puts("SKIP: ArduinoJson is not installed");
    return 0;
}

#endif
