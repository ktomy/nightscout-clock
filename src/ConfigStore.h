#ifndef CONFIGSTORE_H
#define CONFIGSTORE_H

#include <Arduino.h>
#include <ArduinoJson.h>

// Where the settings live: the config JSON as one NVS entry in the "config" partition
// (partitions.csv), and the factory settings built into the firmware. Firmware updates and USB
// installs without erasing leave the entry as it is. The settings page's preview has its own,
// in-memory version (web/emulator/platform.cpp).
namespace ConfigStore {
void setup();
enum class ReadResult { OK, NOTHING_SAVED, FAILED };
// The saved config JSON. FAILED, such as for lack of memory, does not mean nothing is saved.
ReadResult read(String& json);
bool write(const String& json);
// Values a feature keeps that are not settings, such as the sign-in a data source keeps: in a
// namespace of their own, so the settings page and settings files never carry them. An empty value
// is the same as none. A factory reset erases them all.
String readSecret(const char* key);
bool writeSecret(const char* key, const String& value);
void eraseSecrets();
// data/config_initial.json, and in the Wokwi build scripts/wokwi_config.json laid over it.
void loadFactorySettings(JsonDocument& doc);
}  // namespace ConfigStore

#endif
