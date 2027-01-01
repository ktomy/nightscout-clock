#include "settings/SettingsTime.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "utilities/Common.h"

int parseTimeOfDayMinutes(const string& value) {
    const size_t colon = value.find(':');
    if (colon == string::npos || colon < 1 || value.length() - colon != 3) {
        return -1;
    }
    for (size_t i = 0; i < value.length(); i++) {
        if (i != colon && !isdigit(static_cast<unsigned char>(value[i]))) {
            return -1;
        }
    }

    int hours = atoi(value.c_str());
    int minutes = atoi(value.c_str() + colon + 1);
    if (hours > 23 || minutes > 59) {
        return -1;
    }
    return hours * 60 + minutes;
}

string minutesAsTimeOfDay(int minutes) {
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%02d:%02d", minutes / 60, minutes % 60);
    return string(buffer);
}
