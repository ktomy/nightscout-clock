#include <BGAlarmManager.h>
#include <BGDisplayManager.h>
#include <PeripheryManager.h>
#include <SettingsManager.h>

#include <limits>

#include "BGDisplayValueText.h"
#include "ServerManager.h"
#include "globals.h"

// The getter for the instantiated singleton instance
BGAlarmManager_& BGAlarmManager_::getInstance() {
    static BGAlarmManager_ instance;
    return instance;
}

// Initialize the global shared instance
BGAlarmManager_& bgAlarmManager = bgAlarmManager.getInstance();

#ifdef DEBUG_ALARMS

int debounceTicks = 0;
int debounceTicks2 = 0;
int debounceTicks3 = 0;

#endif

void BGAlarmManager_::setup() {
    // Ranges hold shown values, whole mg/dL or tenths of a mmol/L, so a reading's alarm follows the
    // value on the screen: 180 and 181 mg/dL both show 10.0 and either both alarm or neither does.
    mmol = SettingsManager.settings.bg_units == BG_UNIT::MMOLL;
    const auto shown = [this](int mgdl) { return toDisplayTenths(mgdl, mmol); };
    const bool intensive = SettingsManager.settings.alarm_intensive_mode;
    if (SettingsManager.settings.alarm_urgent_low_enabled) {
        AlarmData alarmData;
        alarmData.bottom = shown(1);
        alarmData.top = shown(SettingsManager.settings.alarm_urgent_low_mgdl);
        alarmData.timing = makeAlarmTiming(
            SettingsManager.settings.alarm_urgent_low_repeat_seconds,
            SettingsManager.settings.alarm_urgent_low_snooze_minutes, intensive);
        alarmData.alertWindows = SettingsManager.settings.alarm_urgent_low_alert_windows;
        alarmData.alarmSound = SettingsManager.settings.alarm_urgent_low_melody;
        enabledAlarms.push_back(alarmData);
    }
    if (SettingsManager.settings.alarm_low_enabled) {
        AlarmData alarmData;
        alarmData.bottom = shown(SettingsManager.settings.alarm_urgent_low_mgdl) + 1;
        alarmData.top = shown(SettingsManager.settings.alarm_low_mgdl) - 1;
        alarmData.timing = makeAlarmTiming(
            SettingsManager.settings.alarm_low_repeat_seconds,
            SettingsManager.settings.alarm_low_snooze_minutes, intensive);
        alarmData.alertWindows = SettingsManager.settings.alarm_low_alert_windows;
        alarmData.alarmSound = SettingsManager.settings.alarm_low_melody;
        enabledAlarms.push_back(alarmData);
    }
    if (SettingsManager.settings.alarm_high_enabled) {
        AlarmData alarmData;
        alarmData.bottom = shown(SettingsManager.settings.alarm_high_mgdl);
        // No upper end, so a reading above the sensor's range still alerts.
        alarmData.top = std::numeric_limits<int>::max();
        alarmData.timing = makeAlarmTiming(
            SettingsManager.settings.alarm_high_repeat_seconds,
            SettingsManager.settings.alarm_high_snooze_minutes, intensive);
        alarmData.alertWindows = SettingsManager.settings.alarm_high_alert_windows;
        alarmData.alarmSound = SettingsManager.settings.alarm_high_melody;
        enabledAlarms.push_back(alarmData);
    }
}

// True when this alarm is allowed to sound now: no windows means at any time,
// otherwise only while one of them is open.
static bool isInsideAlertWindow(const std::vector<AlertWindow>& alertWindows) {
    if (alertWindows.empty()) {
        return true;
    }

    tm now;
    if (!ServerManager.tryGetTimezonedTime(now)) {
        // Unknown time (no NTP yet) must never silence an alarm.
        DEBUG_PRINTLN("Alarms: time is not known, ignoring alert windows and alerting anyway");
        return true;
    }

    return isInsideAlertWindow(alertWindows, now.tm_hour * 60 + now.tm_min, now.tm_wday);
}

#ifdef DEBUG_ALARMS
#endif

void BGAlarmManager_::tick() {
    auto glucoseReading = bgDisplayManager.getLastDisplayedGlucoseReading();
    if (glucoseReading == nullptr ||
        glucoseReading->getSecondsAgo() >
            SettingsManager.settings.bg_data_too_old_threshold_minutes * 60) {
        schedule.clear();

#ifdef DEBUG_ALARMS

        if (debounceTicks % 5000 == 0) {
            DEBUG_PRINTLN("Alarms: no alarms as no glucose readings or readings are old");
        }
        debounceTicks++;
        if (debounceTicks > 5000) {
            debounceTicks = 0;
        }
#endif
        return;
    }

    for (size_t i = 0; i < enabledAlarms.size(); i++) {
        AlarmData& alarmData = enabledAlarms[i];
        const int value = toDisplayTenths(glucoseReading->sgv, mmol);
        if (value >= alarmData.bottom && value <= alarmData.top) {
#ifdef DEBUG_ALARMS

            if (debounceTicks2 % 5000 == 0) {
                DEBUG_PRINTLN("Alarms: glucose reading in alarm range");
            }
            debounceTicks2++;
            if (debounceTicks2 > 5000) {
                debounceTicks2 = 0;
            }

#endif

            if (!isInsideAlertWindow(alarmData.alertWindows)) {
#ifdef DEBUG_ALARMS

                if (debounceTicks3 % 5000 == 0) {
                    DEBUG_PRINTLN("Alarms: outside every alert window, staying quiet");
                }
                debounceTicks3++;
                if (debounceTicks3 > 5000) {
                    debounceTicks3 = 0;
                }
#endif
                schedule.clear();
                return;
            }
            if (schedule.update(
                    i, alarmData.timing, ServerManager.getUtcEpoch(),
                    !bgDisplayManager.suppressesNewAlarms())) {
                PeripheryManager.playRTTTLString(alarmData.alarmSound);
                DEBUG_PRINTLN("Playing alarm sound");
            }
            return;
        }
    }
    schedule.clear();
}

bool BGAlarmManager_::snoozeAlarm() {
    if (!schedule.snooze()) {
        return false;
    }
    DEBUG_PRINTLN("Snoozing alarm");
    DisplayManager.clearMatrix();
    DisplayManager.setTextColor(COLOR_CYAN);
    DisplayManager.printText(0, 6, "Snoozed", TEXT_ALIGNMENT::CENTER, 0);
    DisplayManager.update();
    delay(2000);
    bgDisplayManager.maybeRrefreshScreen(true);
    return true;
}
