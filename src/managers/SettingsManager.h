#ifndef SettingsManager_H
#define SettingsManager_H

#include <ArduinoJson.h>

#include <memory>

#include "enums.h"
#include "settings/Settings.h"
#include "utilities/Common.h"

class SettingsManager_ {
private:
    SettingsManager_() = default;
    // The settings as saved, laid over the factory ones; null when they cannot be read.
    std::unique_ptr<JsonDocument> readConfigJsonFile();

public:
    static SettingsManager_& getInstance();
    void setup();
    bool loadSettingsFromFile();
    bool saveSettingsToFile();
    // Re-reads only the brightness settings from the persisted config file,
    // without disturbing anything else in memory.
    bool loadBrightnessFromFile();
    // Saves the manual brightness in memory as the configured one.
    bool saveBrightness();
    bool trySaveJsonAsSettings(JsonDocument doc);
    // The saved settings laid over the factory settings, as the settings page loads them.
    bool readConfigJson(string& json);
    void factoryReset();
    // Parses a colon- or dash-separated MAC string (e.g. AA:BB:CC:DD:EE:FF)
    // into 6 bytes. Shared with the save endpoint for validation.
    static bool parseCustomMac(const string& macStr, uint8_t* macBytes);

    Settings settings;
};

extern SettingsManager_& SettingsManager;

#endif
