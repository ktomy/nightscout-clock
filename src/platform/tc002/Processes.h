#ifndef TC002_PROCESSES_H
#define TC002_PROCESSES_H

#include <sys/types.h>

#include "utilities/Common.h"

// The programs of the clock's own Linux system that the firmware uses.
namespace Processes {
// Runs a program to its end; whether it ended well.
bool run(const vector<string>& command);
// Starts one that keeps running, with its output in `log`; -1 when it could not be started.
pid_t start(const vector<string>& command, const string& log);
// Ends every program with this name, also one left by an earlier run of the firmware.
void endAll(const string& name);
bool isRunning(const string& name);
void setProperty(const string& name, const string& value);
// Keeps files above standard error, except the one that the system's properties need, from a program
// that takes this one's place.
void closeInheritedFiles();
}  // namespace Processes

#endif
