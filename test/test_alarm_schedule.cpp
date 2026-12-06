// Tests when the firmware sounds a glucose alert again: repeat intervals, snoozes, and switching
// between alerts.

#include <cassert>
#include <cstdio>

#include "BGAlarmSchedule.h"

// The alerts as BGAlarmManager numbers them when all three are on.
static const int URGENT_LOW = 0;
static const int LOW_ALERT = 1;
static const int HIGH_ALERT = 2;
static const unsigned long MINUTE = 60;
static const unsigned long START = 1000000;

// An alert's timing as BGAlarmManager makes it from the settings, with the repeat in minutes.
static BGAlarmTiming timing(int repeatMinutes, int snoozeMinutes, bool intensive = false) {
    return makeAlarmTiming(repeatMinutes * 60, snoozeMinutes, intensive);
}

static const BGAlarmTiming URGENT_LOW_TIMING = timing(5, 15);
static const BGAlarmTiming LOW_TIMING = timing(10, 30);
static const BGAlarmTiming HIGH_TIMING = timing(20, 60);

static void acceptsOnlyTheOfferedRepeatIntervals() {
    const int offered[] = {60, 120, 300, 600, 900, 1200, 1800};
    for (int seconds : offered) {
        assert(isValidAlarmRepeatInterval(seconds));
    }
    const int other[] = {-60, 0, 2, 59, 61, 180, 301, 1500, 2400, 3600};
    for (int seconds : other) {
        assert(!isValidAlarmRepeatInterval(seconds));
    }
}

static void makesTheTimingFromTheSettings() {
    const BGAlarmTiming low = makeAlarmTiming(600, 30, false);
    assert(low.repeatSeconds == 600 && low.snoozeSeconds == 30 * MINUTE);
    const BGAlarmTiming untilNext = makeAlarmTiming(300, 0, false);
    assert(untilNext.repeatSeconds == 300 && untilNext.snoozeSeconds == 0);
    const BGAlarmTiming intensive = makeAlarmTiming(1800, 15, true);
    assert(intensive.repeatSeconds == ALARM_REPEAT_INTERVAL_INTENSIVE_SECONDS);
    assert(intensive.snoozeSeconds == 15 * MINUTE);
}

static void soundsAtOnceThenAtItsRepeatInterval() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 1, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 10 * MINUTE, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 10 * MINUTE + 1, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 20 * MINUTE, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 20 * MINUTE + 2, true));
}

static void eachAlertRepeatsAtItsOwnInterval() {
    const struct {
        int alarm;
        BGAlarmTiming timing;
        unsigned long repeatMinutes;
    } alerts[] = {
        {URGENT_LOW, URGENT_LOW_TIMING, 5}, {LOW_ALERT, LOW_TIMING, 10}, {HIGH_ALERT, HIGH_TIMING, 20}};
    for (const auto& alert : alerts) {
        BGAlarmSchedule schedule;
        assert(schedule.update(alert.alarm, alert.timing, START, true));
        assert(!schedule.update(alert.alarm, alert.timing, START + alert.repeatMinutes * MINUTE, true));
        assert(
            schedule.update(alert.alarm, alert.timing, START + alert.repeatMinutes * MINUTE + 1, true));
    }
}

static void snoozeKeepsTheAlertQuietForTheSnoozeTime() {
    BGAlarmSchedule schedule;
    assert(!schedule.snooze());
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(schedule.snooze());
    assert(!schedule.snooze());
    // Past the repeat interval, but the 30-minute snooze, counted from the last sound, is not over.
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 11 * MINUTE, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 30 * MINUTE, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 30 * MINUTE + 1, true));
    // The snooze is over: the alert repeats at its interval again and can be snoozed again.
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 40 * MINUTE + 1, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 40 * MINUTE + 2, true));
    assert(schedule.snooze());
}

static void snoozeShorterThanTheRepeatIntervalLastsTheRepeatInterval() {
    const BGAlarmTiming shortSnooze = timing(20, 5);
    BGAlarmSchedule schedule;
    assert(schedule.update(HIGH_ALERT, shortSnooze, START, true));
    assert(schedule.snooze());
    assert(!schedule.update(HIGH_ALERT, shortSnooze, START + 5 * MINUTE + 1, true));
    assert(!schedule.update(HIGH_ALERT, shortSnooze, START + 20 * MINUTE, true));
    assert(schedule.update(HIGH_ALERT, shortSnooze, START + 20 * MINUTE + 1, true));
}

static void intensiveModeKeepsTheSnoozeTime() {
    const BGAlarmTiming intensive = timing(30, 15, true);
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, intensive, START, true));
    assert(!schedule.update(LOW_ALERT, intensive, START + 2, true));
    assert(schedule.update(LOW_ALERT, intensive, START + 3, true));
    assert(schedule.snooze());
    assert(!schedule.update(LOW_ALERT, intensive, START + 15 * MINUTE + 3, true));
    assert(schedule.update(LOW_ALERT, intensive, START + 15 * MINUTE + 4, true));
}

static void snoozeUntilNextTriggerLastsUntilGlucoseLeavesTheRanges() {
    const BGAlarmTiming untilNext = timing(5, 0);
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, untilNext, START, true));
    assert(schedule.snooze());
    assert(!schedule.update(LOW_ALERT, untilNext, START + 24 * 60 * MINUTE, true));
    schedule.clear();
    assert(schedule.update(LOW_ALERT, untilNext, START + 24 * 60 * MINUTE + 1, true));
}

static void leavingTheRangesStartsTheNextAlertFresh() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(schedule.snooze());
    schedule.clear();
    assert(!schedule.snooze());
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 1, true));
    assert(schedule.snooze());
}

static void urgentLowSoundsAtOnceAfterASnoozedLow() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(schedule.snooze());
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + MINUTE, true));
    // Urgent low has its own repeat interval and is not snoozed.
    assert(!schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 6 * MINUTE, true));
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 6 * MINUTE + 1, true));
}

static void urgentLowSoundsAtOnceWhileLowWaitsToRepeat() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + MINUTE, true));
}

static void lowStartsFreshWhenGlucoseRisesFromASnoozedUrgentLow() {
    BGAlarmSchedule schedule;
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START, true));
    assert(schedule.snooze());
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + MINUTE, true));
    // Low's own 10-minute interval, not urgent low's 5 minutes, and low is not snoozed.
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 6 * MINUTE + 1, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 11 * MINUTE, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 11 * MINUTE + 1, true));
    assert(schedule.snooze());
}

static void lowStartsFreshWhenGlucoseRisesFromUrgentLow() {
    BGAlarmSchedule schedule;
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START, true));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + MINUTE, true));
}

static void crossingTheUrgentLowLimitStartsEachAlertFresh() {
    BGAlarmSchedule schedule;
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START, true));
    assert(schedule.snooze());
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + MINUTE, true));
    assert(schedule.snooze());
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 2 * MINUTE, true));
    assert(!schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 7 * MINUTE, true));
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 7 * MINUTE + 1, true));
}

static void lowAndHighTakeOverFromEachOther() {
    BGAlarmSchedule schedule;
    assert(schedule.update(HIGH_ALERT, HIGH_TIMING, START, true));
    assert(schedule.snooze());
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + MINUTE, true));
    assert(schedule.snooze());
    assert(schedule.update(HIGH_ALERT, HIGH_TIMING, START + 2 * MINUTE, true));
}

static void aQuietFaceStartsNoAlert() {
    BGAlarmSchedule schedule;
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START, false));
    assert(!schedule.snooze());
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 30 * MINUTE, false));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 30 * MINUTE + 1, true));
}

static void aQuietFaceKeepsTheSoundingAlertRepeating() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    assert(!schedule.update(LOW_ALERT, LOW_TIMING, START + 10 * MINUTE, false));
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START + 10 * MINUTE + 1, false));
}

static void onAQuietFaceAnotherAlertsRangeEndsTheSoundingAlert() {
    BGAlarmSchedule schedule;
    assert(schedule.update(LOW_ALERT, LOW_TIMING, START, true));
    // Urgent low may not start here, and low's repeat time no longer applies.
    assert(!schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + MINUTE, false));
    assert(!schedule.snooze());
    assert(!schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 10 * MINUTE + 1, false));
    // Back on a face that alerts, urgent low starts at once.
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + 10 * MINUTE + 2, true));
}

int main() {
    acceptsOnlyTheOfferedRepeatIntervals();
    makesTheTimingFromTheSettings();
    soundsAtOnceThenAtItsRepeatInterval();
    eachAlertRepeatsAtItsOwnInterval();
    snoozeKeepsTheAlertQuietForTheSnoozeTime();
    snoozeShorterThanTheRepeatIntervalLastsTheRepeatInterval();
    intensiveModeKeepsTheSnoozeTime();
    snoozeUntilNextTriggerLastsUntilGlucoseLeavesTheRanges();
    leavingTheRangesStartsTheNextAlertFresh();
    urgentLowSoundsAtOnceAfterASnoozedLow();
    urgentLowSoundsAtOnceWhileLowWaitsToRepeat();
    lowStartsFreshWhenGlucoseRisesFromASnoozedUrgentLow();
    lowStartsFreshWhenGlucoseRisesFromUrgentLow();
    crossingTheUrgentLowLimitStartsEachAlertFresh();
    lowAndHighTakeOverFromEachOther();
    aQuietFaceStartsNoAlert();
    aQuietFaceKeepsTheSoundingAlertRepeating();
    onAQuietFaceAnotherAlertsRangeEndsTheSoundingAlert();
    std::puts("alarm schedule: all tests passed");
    return 0;
}
