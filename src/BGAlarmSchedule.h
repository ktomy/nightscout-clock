#ifndef BGAlarmSchedule_h
#define BGAlarmSchedule_h

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// The repeat intervals the settings page offers for each alert, in seconds.
inline bool isValidAlarmRepeatInterval(int seconds) {
    switch (seconds) {
        case 60:
        case 120:
        case 300:
        case 600:
        case 900:
        case 1200:
        case 1800:
            return true;
        default:
            return false;
    }
}

// How one glucose alert sounds again once it has sounded.
struct BGAlarmTiming {
    unsigned long repeatSeconds;
    // 0 snoozes until glucose leaves the alert ranges, or for the no-data alert until a reading arrives.
    // A shorter snooze than the repeat interval lasts as long as the repeat interval, so snoozing never
    // brings the sound back sooner.
    unsigned long snoozeSeconds;
};

// Intensive mode repeats every alert this often, whatever its repeat interval.
const unsigned long ALARM_REPEAT_INTERVAL_INTENSIVE_SECONDS = 2;

// An alert's timing from its settings.
inline BGAlarmTiming makeAlarmTiming(int repeatSeconds, int snoozeMinutes, bool intensiveMode) {
    const unsigned long repeat = intensiveMode ? ALARM_REPEAT_INTERVAL_INTENSIVE_SECONDS
                                               : static_cast<unsigned long>(repeatSeconds);
    return BGAlarmTiming{repeat, 60UL * snoozeMinutes};
}

// No alert applies.
const int NO_ALARM = -1;

// The alert that applies to the newest reading, `ageSeconds` old, or NO_ALARM. Glucose alerts come first
// while the reading still counts as current, no older than `oldAfterSeconds`: `glucoseAlarm` is the one
// whose range holds the reading, or NO_ALARM. Otherwise the no-data alert, `noDataAlarm` (NO_ALARM when
// it is off), applies once the reading is older than `noDataAfterSeconds`. An alert whose alert windows
// are all closed does not apply, and a glucose alert that does not leaves the turn to the no-data alert.
// With no reading at all, as before the clock first reaches its data source, no alert applies and the
// caller does not ask.
inline int chooseAlarm(
    long ageSeconds, long oldAfterSeconds, int glucoseAlarm, bool glucoseWindowOpen, int noDataAlarm,
    long noDataAfterSeconds, bool noDataWindowOpen) {
    if (ageSeconds <= oldAfterSeconds && glucoseAlarm != NO_ALARM && glucoseWindowOpen) {
        return glucoseAlarm;
    }
    if (noDataAlarm != NO_ALARM && ageSeconds > noDataAfterSeconds && noDataWindowOpen) {
        return noDataAlarm;
    }
    return NO_ALARM;
}

// Decides when the alerts sound, given the alert whose range holds each reading. Times are in seconds.
class BGAlarmSchedule {
public:
    // Glucose is in no alert's range, or the alert in range may not sound now: the next one starts
    // fresh.
    void clear() {
        sounding = false;
        snoozed = false;
    }

    // Glucose is in the range of `alarm`, which has `timing`. Returns true when its sound should play
    // now. With mayStart false, as on a face that keeps new alerts quiet, no alert starts.
    bool update(int alarm, const BGAlarmTiming& timing, unsigned long now, bool mayStart) {
        // Glucose moved into another alert's range: the sounding alert's snooze and repeat time end,
        // and the new alert starts fresh with its own.
        if (sounding && alarm != soundingAlarm) {
            clear();
        }
        if (!sounding) {
            if (!mayStart) {
                return false;
            }
            sounding = true;
            soundingAlarm = alarm;
            current = timing;
            snoozed = false;
            lastSound = now;
            return true;
        }

        if (snoozed && current.snoozeSeconds == 0) {
            return false;
        }
        unsigned long wait = current.repeatSeconds;
        if (snoozed && current.snoozeSeconds > wait) {
            wait = current.snoozeSeconds;
        }
        if (now - lastSound <= wait) {
            return false;
        }
        snoozed = false;
        lastSound = now;
        return true;
    }

    // Snoozes the sounding alert. Returns false when no alert is sounding or it is snoozed already.
    bool snooze() {
        if (!sounding || snoozed) {
            return false;
        }
        snoozed = true;
        return true;
    }

private:
    bool sounding = false;
    bool snoozed = false;
    int soundingAlarm = 0;
    BGAlarmTiming current = {0, 0};
    unsigned long lastSound = 0;
};

#endif
