#ifndef PLATFORM_CONFIGSTORE_H
#define PLATFORM_CONFIGSTORE_H

#include <ArduinoJson.h>

#include <string>

// Where the settings live, and the factory settings built into the firmware. On the ESP32 the config
// JSON is one NVS entry in the "config" partition (partitions.csv); firmware updates and USB installs
// without erasing leave it as it is.
namespace ConfigStore {
void setup();
enum class ReadResult { OK, NOTHING_SAVED, FAILED };
// The saved config JSON. FAILED, such as for lack of memory, does not mean nothing is saved.
ReadResult read(std::string& json);
bool write(const std::string& json);
// Values a feature keeps that are not settings, such as the sign-in a data source keeps: in a
// namespace of their own, so the settings page and settings files never carry them. An empty value
// is the same as none. A factory reset erases them all.
std::string readSecret(const char* key);
bool writeSecret(const char* key, const std::string& value);
void eraseSecrets();
// data/config_initial.json, and in the Wokwi build scripts/wokwi_config.json laid over it.
void loadFactorySettings(JsonDocument& doc);
}  // namespace ConfigStore

#endif
