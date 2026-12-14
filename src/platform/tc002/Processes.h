#ifndef TC002_PROCESSES_H
#define TC002_PROCESSES_H

#include <sys/types.h>

#include <string>
#include <vector>

// The programs of the clock's own Linux system that the firmware uses.
namespace Processes {
// Runs a program to its end; whether it ended well.
bool run(const std::vector<std::string>& command);
// Starts one that keeps running, with its output in `log`; -1 when it could not be started.
pid_t start(const std::vector<std::string>& command, const std::string& log);
// Ends every program with this name, also one left by an earlier run of the firmware.
void endAll(const std::string& name);
bool isRunning(const std::string& name);
void setProperty(const std::string& name, const std::string& value);
// Keeps files above standard error, except the one that the system's properties need, from a program
// that takes this one's place.
void closeInheritedFiles();
}  // namespace Processes

#endif
