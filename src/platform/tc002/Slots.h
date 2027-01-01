#ifndef TC002_SLOTS_H
#define TC002_SLOTS_H

#include "platform/tc002/Files.h"
#include "utilities/Common.h"

// The places firmware can be in, which the launcher and the firmware share. 'f' is the firmware that
// was installed with the launcher in the "res" partition; updates go to the files 'a' and 'b' on the
// data partition, in turns.
//
// A firmware file is the program, followed by MARK and the SHA-256 of the program.
namespace Slots {
constexpr char INSTALLED = 'f';
constexpr const char* DIRECTORY = DATA_DIRECTORY "/firmware";
constexpr const char* MARK = "NSCLKSUM";
constexpr size_t MARK_SIZE = 8;
constexpr size_t TRAILER_SIZE = MARK_SIZE + 32;
// How the launcher tells the firmware which one it is.
constexpr const char* RUNNING_VARIABLE = "NSCLOCK_SLOT";
constexpr const char* INSTALLED_PATH_VARIABLE = "NSCLOCK_INSTALLED";

// How often the launcher has run since the firmware last worked for a minute. These files are in memory,
// so without this one the clock was switched on.
constexpr const char* STARTS_FILE = "/tmp/nsclock-starts";
// The firmware leaves this file when it restarts on purpose.
constexpr const char* RESTART_FILE = "/tmp/nsclock-restart";
// Why the firmware starts, in words for the log.
constexpr const char* REASON_VARIABLE = "NSCLOCK_REASON";

enum class Trial : char {
    OVER = '-',     // the selected firmware works
    WAITING = 'w',  // it has not been started yet
    RUNNING = 'r'   // it was started, and has not worked for long enough yet
};

struct State {
    char selected = INSTALLED;
    char previous = INSTALLED;  // what to return to when the trial fails
    char failed = '-';          // the firmware whose last trial failed
    Trial trial = Trial::OVER;
};

State read();
bool write(const State& state);
string path(char slot);

// What the launcher does: ends a trial that did not work, records one that begins, and returns the
// firmware to start.
char choose();
}  // namespace Slots

#endif
