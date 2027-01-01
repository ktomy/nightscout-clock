#ifndef RTTTL_H
#define RTTTL_H

#include <cstdint>

#include "utilities/Common.h"

struct Note {
    uint16_t frequency;  // Hz; 0 is silence
    uint16_t milliseconds;
};
using Melody = vector<Note>;

// Reads a melody in RTTTL, the ringtone format of the alarm sounds: "name:d=4,o=5,b=100:8c,e.,2g#6,p".
// Empty when it is not one. Defaults that are missing or out of range are d=4, o=6, b=63, and a note
// letter that is none plays as silence.
Melody parseRtttl(const string& rtttl);

#endif
