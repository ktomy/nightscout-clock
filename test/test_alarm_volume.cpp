// Tests the pulse lengths behind the alarm volume levels.

#include <cassert>
#include <cstdio>
#include <initializer_list>

#include "AlarmVolume.h"

static void everyLevelIsAudibleAndLouderThanTheOneBelow() {
    assert(alarmVolumeDuty(1) > 0);
    for (int level = 2; level <= ALARM_VOLUME_MAX; level++) {
        assert(alarmVolumeDuty(level) > alarmVolumeDuty(level - 1));
    }
}

static void theMaximumIsTheToneTheCoreWrites() {
    // ledcWriteTone() writes 0x1FF of 1024, half the period.
    assert(alarmVolumeDuty(ALARM_VOLUME_MAX) == 0x1FF);
}

static void anUnknownLevelIsTheMaximum() {
    for (int level : {-1, 0, 5, 100}) {
        assert(alarmVolumeOrMax(level) == ALARM_VOLUME_MAX);
        assert(alarmVolumeDuty(level) == alarmVolumeDuty(ALARM_VOLUME_MAX));
    }
    assert(alarmVolumeOrMax(1) == 1);
}

int main() {
    everyLevelIsAudibleAndLouderThanTheOneBelow();
    theMaximumIsTheToneTheCoreWrites();
    anUnknownLevelIsTheMaximum();
    std::puts("test_alarm_volume: all assertions passed");
    return 0;
}
