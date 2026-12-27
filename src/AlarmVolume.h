#ifndef AlarmVolume_h
#define AlarmVolume_h

// An alarm's volume level, from 1 (low) to 4 (maximum). The buzzer has no volume control: a shorter
// pulse in each period of the tone sounds quieter, and half the period is the loudest it can be.
constexpr int ALARM_VOLUME_MAX = 4;

// A missing or unknown level must never make an alarm quieter.
constexpr int alarmVolumeOrMax(int level) {
    return level >= 1 && level <= ALARM_VOLUME_MAX ? level : ALARM_VOLUME_MAX;
}

// The pulse length for a level, in 1/1024 of the period. The steps are far below half because the
// buzzer's overtones, which carry much of a low note's sound, stay loud until the pulse is very short.
constexpr unsigned short alarmVolumeDuty(int level) {
    switch (alarmVolumeOrMax(level)) {
        case 1:
            return 12;
        case 2:
            return 28;
        case 3:
            return 64;
        default:
            return 511;
    }
}

#endif
