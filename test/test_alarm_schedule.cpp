// Tests when the firmware sounds a glucose alert again: repeat intervals, snoozes, and switching
// between alerts, including the no-data alert.

#include <cassert>
#include <cstdio>

#include "managers/BGAlarmSchedule.h"

// The alerts as BGAlarmManager numbers them when all three are on.
static const int URGENT_LOW = 0;
static const int LOW_ALERT = 1;
static const int HIGH_ALERT = 2;
static const int NO_DATA = 3;
static const unsigned long MINUTE = 60;
static const unsigned long START = 1000000;

// An alert's timing as BGAlarmManager makes it from the settings, with the repeat in minutes.
static BGAlarmTiming timing(int repeatMinutes, int snoozeMinutes, bool intensive = false) {
    return makeAlarmTiming(repeatMinutes * 60, snoozeMinutes, intensive);
}

static const BGAlarmTiming URGENT_LOW_TIMING = timing(5, 15);
static const BGAlarmTiming LOW_TIMING = timing(10, 30);
static const BGAlarmTiming HIGH_TIMING = timing(20, 60);
static const BGAlarmTiming NO_DATA_TIMING = timing(10, 20);

// The choice BGAlarmManager makes with the factory times: data counts as old after 20 minutes and the
// no-data alert, with every window open, sounds after `noDataMinutes`.
static int choose(long ageMinutes, int glucoseAlarm, long noDataMinutes = 20, long ageExtraSeconds = 0) {
    return chooseAlarm(
        ageMinutes * 60 + ageExtraSeconds, 20 * 60, glucoseAlarm, true, NO_DATA, noDataMinutes * 60,
        true);
}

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

static void noDataSoundsOnceTheReadingIsOlderThanItsTime() {
    assert(choose(0, NO_ALARM) == NO_ALARM);
    assert(choose(20, NO_ALARM) == NO_ALARM);
    assert(choose(20, NO_ALARM, 20, 1) == NO_DATA);
    assert(choose(180, NO_ALARM) == NO_DATA);
    // Switched off.
    assert(chooseAlarm(60 * 60, 20 * 60, NO_ALARM, true, NO_ALARM, 20 * 60, true) == NO_ALARM);
    // Its alert windows are closed.
    assert(chooseAlarm(60 * 60, 20 * 60, NO_ALARM, true, NO_DATA, 20 * 60, false) == NO_ALARM);
}

static void aGlucoseAlertComesFirstWhileTheReadingIsCurrent() {
    // The no-data alert's 10 minutes have passed, but the low reading still counts as current.
    assert(choose(15, LOW_ALERT, 10) == LOW_ALERT);
    assert(choose(20, LOW_ALERT, 10) == LOW_ALERT);
    // Once data counts as old, the glucose alert no longer applies.
    assert(choose(20, LOW_ALERT, 10, 1) == NO_DATA);
    assert(choose(30, URGENT_LOW, 20) == NO_DATA);
    // Without the no-data alert, an old reading sounds nothing.
    assert(chooseAlarm(30 * 60, 20 * 60, LOW_ALERT, true, NO_ALARM, 20 * 60, true) == NO_ALARM);
    // A glucose alert outside its windows leaves the turn to the no-data alert.
    assert(chooseAlarm(15 * 60, 20 * 60, LOW_ALERT, false, NO_DATA, 10 * 60, true) == NO_DATA);
    assert(chooseAlarm(5 * 60, 20 * 60, LOW_ALERT, false, NO_DATA, 10 * 60, true) == NO_ALARM);
    assert(chooseAlarm(5 * 60, 20 * 60, LOW_ALERT, true, NO_DATA, 10 * 60, true) == LOW_ALERT);
}

static void noDataWaitsForItsTimeWhenLongerThanTheOldDataTime() {
    assert(choose(30, NO_ALARM, 60) == NO_ALARM);
    assert(choose(30, LOW_ALERT, 60) == NO_ALARM);
    assert(choose(60, LOW_ALERT, 60, 1) == NO_DATA);
}

static void aReadingWithAnUnknownClockTimeIsNotOld() {
    // Before the clock knows the time, a reading's age is negative.
    assert(chooseAlarm(-1700000000L, 20 * 60, NO_ALARM, true, NO_DATA, 10 * 60, true) == NO_ALARM);
    assert(chooseAlarm(-1700000000L, 20 * 60, LOW_ALERT, true, NO_DATA, 10 * 60, true) == LOW_ALERT);
}

static void aNewReadingEndsTheNoDataAlert() {
    BGAlarmSchedule schedule;
    assert(schedule.update(NO_DATA, NO_DATA_TIMING, START, true));
    assert(!schedule.update(NO_DATA, NO_DATA_TIMING, START + 10 * MINUTE, true));
    assert(schedule.update(NO_DATA, NO_DATA_TIMING, START + 10 * MINUTE + 1, true));
    assert(schedule.snooze());
    assert(!schedule.update(NO_DATA, NO_DATA_TIMING, START + 30 * MINUTE + 1, true));
    // A reading in range arrives, then data stops again: the no-data alert starts fresh.
    schedule.clear();
    assert(schedule.update(NO_DATA, NO_DATA_TIMING, START + 52 * MINUTE, true));
}

static void snoozeUntilDataReturnsLastsUntilAReadingArrives() {
    const BGAlarmTiming untilData = timing(10, 0);
    BGAlarmSchedule schedule;
    assert(schedule.update(NO_DATA, untilData, START, true));
    assert(schedule.snooze());
    assert(!schedule.update(NO_DATA, untilData, START + 10 * 60 * MINUTE, true));
    schedule.clear();
    assert(schedule.update(NO_DATA, untilData, START + 10 * 60 * MINUTE + 1, true));
}

static void aReadingInAnAlertRangeTakesOverFromNoData() {
    BGAlarmSchedule schedule;
    assert(schedule.update(NO_DATA, NO_DATA_TIMING, START, true));
    assert(schedule.snooze());
    assert(schedule.update(URGENT_LOW, URGENT_LOW_TIMING, START + MINUTE, true));
    // Data stops while urgent low sounds: once the reading is old, the no-data alert starts at once.
    assert(schedule.update(NO_DATA, NO_DATA_TIMING, START + 22 * MINUTE, true));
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
    noDataSoundsOnceTheReadingIsOlderThanItsTime();
    aGlucoseAlertComesFirstWhileTheReadingIsCurrent();
    noDataWaitsForItsTimeWhenLongerThanTheOldDataTime();
    aReadingWithAnUnknownClockTimeIsNotOld();
    aNewReadingEndsTheNoDataAlert();
    snoozeUntilDataReturnsLastsUntilAReadingArrives();
    aReadingInAnAlertRangeTakesOverFromNoData();
    std::puts("alarm schedule: all tests passed");
    return 0;
}
