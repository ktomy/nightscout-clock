#ifndef SettingsAlarm_h
#define SettingsAlarm_h

#include <ArduinoJson.h>

#include "settings/SettingsAlertWindow.h"
#include "utilities/Common.h"

vector<AlertWindow> readAlertWindows(JsonVariantConst configured);
void writeAlertWindows(JsonDocument& doc, const char* windowsKey, const vector<AlertWindow>& windows);

#endif
