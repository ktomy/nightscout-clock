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
        alarmData.volume = SettingsManager.settings.alarm_urgent_low_volume;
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
        alarmData.volume = SettingsManager.settings.alarm_low_volume;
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
        alarmData.volume = SettingsManager.settings.alarm_high_volume;
        enabledAlarms.push_back(alarmData);
    }
    if (SettingsManager.settings.alarm_no_data_enabled) {
        noDataAlarm = enabledAlarms.size();
        noDataAfterSeconds = 60L * SettingsManager.settings.alarm_no_data_minutes;
        // Intensive mode is for glucose alerts: the no-data alert keeps its own repeat interval.
        noDataTiming = makeAlarmTiming(
            SettingsManager.settings.alarm_no_data_repeat_seconds,
            SettingsManager.settings.alarm_no_data_snooze_minutes, false);
        noDataAlertWindows = SettingsManager.settings.alarm_no_data_alert_windows;
        noDataSound = SettingsManager.settings.alarm_no_data_melody;
        noDataVolume = SettingsManager.settings.alarm_no_data_volume;
    }
}

int BGAlarmManager_::glucoseAlarmFor(int value) const {
    for (size_t i = 0; i < enabledAlarms.size(); i++) {
        if (value >= enabledAlarms[i].bottom && value <= enabledAlarms[i].top) {
            return i;
        }
    }
    return NO_ALARM;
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
    if (glucoseReading == nullptr) {
        // No reading since the clock started, as before it first reaches its data source: not an alert,
        // not even the no-data alert.
        schedule.clear();

#ifdef DEBUG_ALARMS

        if (debounceTicks % 5000 == 0) {
            DEBUG_PRINTLN("Alarms: no alarms as there are no glucose readings yet");
        }
        debounceTicks++;
        if (debounceTicks > 5000) {
            debounceTicks = 0;
        }
#endif
        return;
    }

    const long ageSeconds = glucoseReading->getSecondsAgo();
    const long oldAfterSeconds = 60L * SettingsManager.settings.glucose_alarm_max_age_minutes;
    const int glucoseAlarm = ageSeconds <= oldAfterSeconds
                                 ? glucoseAlarmFor(toDisplayTenths(glucoseReading->sgv, mmol))
                                 : NO_ALARM;
    const bool glucoseWindowOpen =
        glucoseAlarm != NO_ALARM && isInsideAlertWindow(enabledAlarms[glucoseAlarm].alertWindows);
    const bool noDataWindowOpen = noDataAlarm != NO_ALARM && ageSeconds > noDataAfterSeconds &&
                                  isInsideAlertWindow(noDataAlertWindows);
    const int alarm = chooseAlarm(
        ageSeconds, oldAfterSeconds, glucoseAlarm, glucoseWindowOpen, noDataAlarm, noDataAfterSeconds,
        noDataWindowOpen);

#ifdef DEBUG_ALARMS

    if (glucoseAlarm != NO_ALARM) {
        if (debounceTicks2 % 5000 == 0) {
            DEBUG_PRINTLN(
                glucoseWindowOpen
                    ? "Alarms: glucose reading in alarm range"
                    : "Alarms: glucose reading in alarm range, outside every alert window");
        }
        debounceTicks2++;
        if (debounceTicks2 > 5000) {
            debounceTicks2 = 0;
        }
    }
    if (alarm == noDataAlarm && alarm != NO_ALARM) {
        if (debounceTicks3 % 5000 == 0) {
            DEBUG_PRINTLN("Alarms: no new reading for the no-data alert's time");
        }
        debounceTicks3++;
        if (debounceTicks3 > 5000) {
            debounceTicks3 = 0;
        }
    }
#endif

    if (alarm == NO_ALARM) {
        schedule.clear();
        return;
    }

    const bool noData = alarm == noDataAlarm;
    const BGAlarmTiming& timing = noData ? noDataTiming : enabledAlarms[alarm].timing;
    if (schedule.update(
            alarm, timing, ServerManager.getUtcEpoch(), !bgDisplayManager.suppressesNewAlarms())) {
        PeripheryManager.playRTTTLString(
            noData ? noDataSound : enabledAlarms[alarm].alarmSound,
            noData ? noDataVolume : enabledAlarms[alarm].volume);
        DEBUG_PRINTLN(noData ? "Playing no-data alarm sound" : "Playing alarm sound");
    }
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
