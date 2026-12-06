#ifndef BGAlarmManager_h
#define BGAlarmManager_h

#include <Arduino.h>
#include <BGAlarmSchedule.h>
#include <SettingsAlarm.h>

#include <vector>

struct AlarmData {
    // The shown values that sound the alarm, both ends included: whole mg/dL or tenths of a mmol/L.
    int bottom;
    int top;
    BGAlarmTiming timing;
    std::vector<AlertWindow> alertWindows;
    String alarmSound;
};

class BGAlarmManager_ {
private:
    BGAlarmManager_() = default;
    std::vector<AlarmData> enabledAlarms;
    BGAlarmSchedule schedule;
    bool mmol = false;

public:
    static BGAlarmManager_& getInstance();
    void setup();
    void tick();
    // Returns whether an alarm was snoozed by this call.
    bool snoozeAlarm();
};

extern BGAlarmManager_& bgAlarmManager;
#endif
