#include "utilities/Rtttl.h"

#include <cctype>
#include <cstdlib>

#include "utilities/Common.h"

// The seventh octave, C to B: the highest one a piano has in full. The others follow from it.
static const uint16_t OCTAVE_7[12] = {2093, 2217, 2349, 2489, 2637, 2794,
                                      2960, 3136, 3322, 3520, 3729, 3951};
static const uint16_t OCTAVES_4_TO_6[3][12] = {
    {262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494},
    {523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988},
    {1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976},
};

static const int DEFAULT_DURATION = 4;
static const int DEFAULT_OCTAVE = 6;
static const int DEFAULT_BEATS = 63;

static bool isDigit(char c) { return c >= '0' && c <= '9'; }

static bool isNoteLength(int value) {
    return value == 1 || value == 2 || value == 4 || value == 8 || value == 16 || value == 32;
}

// `semitone` counts from C; 12 is the next octave's C.
static uint16_t frequencyOf(int octave, int semitone) {
    octave += semitone / 12;
    semitone %= 12;
    if (octave < 4) {
        return OCTAVES_4_TO_6[0][semitone] >> (4 - octave);
    }
    if (octave < 7) {
        return OCTAVES_4_TO_6[octave - 4][semitone];
    }
    return static_cast<uint16_t>(OCTAVE_7[semitone] << (octave - 7));
}

static int semitoneOf(char letter) {
    switch (letter) {
        case 'c':
            return 0;
        case 'd':
            return 2;
        case 'e':
            return 4;
        case 'f':
            return 5;
        case 'g':
            return 7;
        case 'a':
            return 9;
        case 'b':
            return 11;
        default:
            return -1;
    }
}

namespace {
struct Defaults {
    int duration = DEFAULT_DURATION;
    int octave = DEFAULT_OCTAVE;
    int beats = DEFAULT_BEATS;
};
}  // namespace

// The parts between commas, from `start` on, without the spaces around them. Nothing follows a comma at
// the end.
static vector<string> partsOf(string text, size_t start) {
    vector<string> parts;
    while (start < text.size()) {
        size_t end = text.find(',', start);
        if (end == string::npos) {
            end = text.size();
        }
        size_t from = start;
        size_t to = end;
        while (from < to && isspace(static_cast<unsigned char>(text[from]))) {
            from++;
        }
        while (to > from && isspace(static_cast<unsigned char>(text[to - 1]))) {
            to--;
        }
        parts.push_back(text.substr(from, to - from));
        start = end + 1;
    }
    return parts;
}

static Defaults parseDefaults(string text) {
    Defaults defaults;
    for (string part : partsOf(text, 0)) {
        if (part.size() < 3 || part[1] != '=') {
            continue;
        }
        int value = atoi(part.c_str() + 2);
        if (part[0] == 'd' && isNoteLength(value)) {
            defaults.duration = value;
        } else if (part[0] == 'o' && value >= 4 && value <= 7) {
            defaults.octave = value;
        } else if (part[0] == 'b' && value >= 10 && value <= 300) {
            defaults.beats = value;
        }
    }
    return defaults;
}

// The character at `position`, or a zero after the end.
static char charAt(string text, size_t position) {
    if (position < text.size()) {
        return text[position];
    }
    return '\0';
}

static Note parseNote(string text, Defaults defaults) {
    size_t position = 0;

    int duration = 0;
    while (isDigit(charAt(text, position)) && duration < 1000) {
        duration = duration * 10 + (text[position] - '0');
        position++;
    }
    if (duration == 0) {
        duration = defaults.duration;
    }
    int semitone = semitoneOf(charAt(text, position));
    position++;
    if (charAt(text, position) == '#') {
        semitone++;
        position++;
    }
    // In half units of a 1/32 note, the shortest one, so that a dotted one is a whole number.
    int halfUnits = 0;
    if (isNoteLength(duration)) {
        halfUnits = 2 * 32 / duration;
    }
    if (charAt(text, position) == '.') {
        halfUnits += halfUnits / 2;
        position++;
    }
    int octave = defaults.octave;
    if (isDigit(charAt(text, position))) {
        octave = charAt(text, position) - '0';
    }

    int unitMs = 60 * 1000 * 4 / defaults.beats / 32;
    Note note;
    note.frequency = 0;
    if (semitone >= 0) {
        note.frequency = frequencyOf(octave, semitone);
    }
    note.milliseconds = static_cast<uint16_t>(unitMs * halfUnits / 2);
    return note;
}

Melody parseRtttl(string rtttl) {
    Melody melody;
    size_t nameEnd = rtttl.find(':');
    if (nameEnd == string::npos || nameEnd == 0) {
        return melody;
    }
    size_t defaultsEnd = rtttl.find(':', nameEnd + 1);
    if (defaultsEnd == string::npos) {
        return melody;
    }
    Defaults defaults = parseDefaults(rtttl.substr(nameEnd + 1, defaultsEnd - nameEnd - 1));
    for (string part : partsOf(rtttl, defaultsEnd + 1)) {
        melody.push_back(parseNote(part, defaults));
    }
    return melody;
}
