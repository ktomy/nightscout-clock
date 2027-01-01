#ifndef SettingsTime_h
#define SettingsTime_h

#include "utilities/Common.h"

// "HH:MM" as minutes since midnight, or -1 when it is not a readable time of day.
int parseTimeOfDayMinutes(const string& value);
string minutesAsTimeOfDay(int minutes);

#endif
