// Tests when the Nightscout source requests the sensor, pump, insulin and carbs values.

#include <cassert>
#include <cstdio>

#include "sources/DeviceValuesSchedule.h"

static const unsigned long long NOW = 1800000000ULL;
static const unsigned long long INTERVAL = DeviceValuesSchedule::INTERVAL_SECONDS;

// The source asks at the start of each pass of the main loop and receives readings later in it, so the
// display and the alarms have the new reading before a slow answer can hold up the loop.
static void waitsForThePassAfterTheReadings() {
    DeviceValuesSchedule schedule;
    assert(!schedule.takeDue(true, NOW));
    schedule.readingsRequested(true);
    assert(schedule.takeDue(true, NOW));
    assert(!schedule.takeDue(true, NOW));
}

static void waitsForTheIntervalAfterEachRequest() {
    DeviceValuesSchedule schedule;
    schedule.readingsRequested(true);
    assert(schedule.takeDue(true, NOW));
    schedule.readingsRequested(true);
    assert(!schedule.takeDue(true, NOW + INTERVAL - 1));
    schedule.readingsRequested(true);
    assert(schedule.takeDue(true, NOW + INTERVAL));
}

static void asksOnlyAfterReadingsArrived() {
    DeviceValuesSchedule schedule;
    schedule.readingsRequested(false);
    assert(!schedule.takeDue(true, NOW));
    schedule.readingsRequested(true);
    schedule.readingsRequested(false);
    assert(!schedule.takeDue(true, NOW));
}

static void asksOnlyWhileAFaceShowsTheValues() {
    DeviceValuesSchedule schedule;
    schedule.readingsRequested(true);
    assert(!schedule.takeDue(false, NOW));
    // A face switched on later does not wait for an interval, only for the next readings.
    schedule.readingsRequested(true);
    assert(schedule.takeDue(true, NOW + 60));
}

int main() {
    waitsForThePassAfterTheReadings();
    waitsForTheIntervalAfterEachRequest();
    asksOnlyAfterReadingsArrived();
    asksOnlyWhileAFaceShowsTheValues();
    std::puts("test_device_values_schedule: all assertions passed");
    return 0;
}
