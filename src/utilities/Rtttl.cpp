#include "utilities/Rtttl.h"

#include <cctype>
#include <cstdlib>

namespace {
// The seventh octave, C to B: the highest one a piano has in full. The others follow from it.
const uint16_t OCTAVE_7[12] = {2093, 2217, 2349, 2489, 2637, 2794, 2960, 3136, 3322, 3520, 3729, 3951};
const uint16_t OCTAVES_4_TO_6[3][12] = {
    {262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494},
    {523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988},
    {1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976},
};

constexpr int DEFAULT_DURATION = 4;
constexpr int DEFAULT_OCTAVE = 6;
constexpr int DEFAULT_BEATS = 63;

bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isNoteLength(int value) {
    return value == 1 || value == 2 || value == 4 || value == 8 || value == 16 || value == 32;
}

// `semitone` counts from C; 12 is the next octave's C.
uint16_t frequencyOf(int octave, int semitone) {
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

int semitoneOf(char letter) {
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

struct Defaults {
    int duration = DEFAULT_DURATION;
    int octave = DEFAULT_OCTAVE;
    int beats = DEFAULT_BEATS;
};

// Calls `take` with each part between commas, without the spaces around it. Nothing follows a comma at
// the end.
template <typename Take>
void forEachPart(const std::string& text, size_t start, Take take) {
    while (start < text.size()) {
        size_t end = text.find(',', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        size_t from = start, to = end;
        while (from < to && isspace(static_cast<unsigned char>(text[from]))) {
            from++;
        }
        while (to > from && isspace(static_cast<unsigned char>(text[to - 1]))) {
            to--;
        }
        take(text.substr(from, to - from));
        start = end + 1;
    }
}

Defaults parseDefaults(const std::string& text) {
    Defaults defaults;
    forEachPart(text, 0, [&defaults](const std::string& part) {
        if (part.size() < 3 || part[1] != '=') {
            return;
        }
        const int value = atoi(part.c_str() + 2);
        if (part[0] == 'd' && isNoteLength(value)) {
            defaults.duration = value;
        } else if (part[0] == 'o' && value >= 4 && value <= 7) {
            defaults.octave = value;
        } else if (part[0] == 'b' && value >= 10 && value <= 300) {
            defaults.beats = value;
        }
    });
    return defaults;
}

Note parseNote(const std::string& text, const Defaults& defaults) {
    size_t position = 0;
    const auto next = [&text, &position]() { return position < text.size() ? text[position] : '\0'; };

    int duration = 0;
    while (isDigit(next()) && duration < 1000) {
        duration = duration * 10 + (text[position++] - '0');
    }
    if (duration == 0) {
        duration = defaults.duration;
    }
    int semitone = semitoneOf(next());
    position++;
    if (next() == '#') {
        semitone++;
        position++;
    }
    // In half units of a 1/32 note, the shortest one, so that a dotted one is a whole number.
    int halfUnits = isNoteLength(duration) ? 2 * 32 / duration : 0;
    if (next() == '.') {
        halfUnits += halfUnits / 2;
        position++;
    }
    const int octave = isDigit(next()) ? next() - '0' : defaults.octave;

    const int unitMs = 60 * 1000 * 4 / defaults.beats / 32;
    return {
        semitone < 0 ? uint16_t{0} : frequencyOf(octave, semitone),
        static_cast<uint16_t>(unitMs * halfUnits / 2)};
}
}  // namespace

Melody parseRtttl(const std::string& rtttl) {
    Melody melody;
    const size_t nameEnd = rtttl.find(':');
    if (nameEnd == std::string::npos || nameEnd == 0) {
        return melody;
    }
    const size_t defaultsEnd = rtttl.find(':', nameEnd + 1);
    if (defaultsEnd == std::string::npos) {
        return melody;
    }
    const Defaults defaults = parseDefaults(rtttl.substr(nameEnd + 1, defaultsEnd - nameEnd - 1));
    forEachPart(rtttl, defaultsEnd + 1, [&melody, &defaults](const std::string& part) {
        melody.push_back(parseNote(part, defaults));
    });
    return melody;
}
