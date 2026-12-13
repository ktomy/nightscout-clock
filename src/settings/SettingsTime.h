#ifndef SettingsTime_h
#define SettingsTime_h

#include <string>

// "HH:MM" as minutes since midnight, or -1 when it is not a readable time of day.
int parseTimeOfDayMinutes(const std::string& value);
std::string minutesAsTimeOfDay(int minutes);

#endif
