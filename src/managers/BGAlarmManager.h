#ifndef BGAlarmManager_h
#define BGAlarmManager_h

#include "managers/BGAlarmSchedule.h"
#include "settings/SettingsAlarm.h"
#include "utilities/Common.h"

struct AlarmData {
    // The shown values that sound the alarm, both ends included: whole mg/dL or tenths of a mmol/L.
    int bottom;
    int top;
    BGAlarmTiming timing;
    vector<AlertWindow> alertWindows;
    string alarmSound;
};

class BGAlarmManager_ {
private:
    BGAlarmManager_() = default;
    vector<AlarmData> enabledAlarms;
    // The no-data alert's number in the schedule, after the glucose alerts, or NO_ALARM when it is off.
    int noDataAlarm = NO_ALARM;
    long noDataAfterSeconds = 0;
    BGAlarmTiming noDataTiming = {0, 0};
    vector<AlertWindow> noDataAlertWindows;
    string noDataSound;
    // The glucose alert whose range holds `value`, a shown value, or NO_ALARM.
    int glucoseAlarmFor(int value) const;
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
