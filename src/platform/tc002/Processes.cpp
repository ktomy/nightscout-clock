#include "platform/tc002/Processes.h"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>

#include "platform/tc002/Files.h"
#include "utilities/Common.h"

namespace {
// The system's properties are in memory shared through a file that every program inherits; its number is
// at the start of this variable. setprop does not work without it.
int propertyFile() {
    const char* workspace = getenv("ANDROID_PROPERTY_WORKSPACE");
    return workspace != nullptr ? atoi(workspace) : -1;
}

pid_t launch(vector<string> command, string log) {
    vector<char*> arguments;
    for (string argument : command) {
        arguments.push_back(const_cast<char*>(argument.c_str()));
    }
    arguments.push_back(nullptr);
    // Opened before the fork: in a program with threads, the child may only make simple system calls.
    int output = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    int keep = propertyFile();
    pid_t child = fork();
    if (child == 0) {
        dup2(output, STDOUT_FILENO);
        dup2(output, STDERR_FILENO);
        for (int file = STDERR_FILENO + 1; file < 256; file++) {
            if (file != keep) {
                close(file);
            }
        }
        signal(SIGPIPE, SIG_DFL);
        execvp(arguments[0], arguments.data());
        _exit(127);
    }
    if (output >= 0) {
        close(output);
    }
    return child;
}

// The programs running with this name.
vector<pid_t> processesNamed(string name) {
    vector<pid_t> found;
    DIR* processes = opendir("/proc");
    if (processes == nullptr) {
        return found;
    }
    while (const dirent* entry = readdir(processes)) {
        pid_t id = atoi(entry->d_name);
        string comm;
        if (id > 1 && Files::read(string("/proc/") + entry->d_name + "/comm", comm) &&
            comm == name + "\n") {
            found.push_back(id);
        }
    }
    closedir(processes);
    return found;
}
}  // namespace

bool Processes::run(vector<string> command) {
    pid_t child = launch(command, "/dev/null");
    int status = -1;
    return child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) &&
           WEXITSTATUS(status) == 0;
}

pid_t Processes::start(vector<string> command, string log) { return launch(command, log); }

void Processes::endAll(string name) {
    for (pid_t id : processesNamed(name)) {
        kill(id, SIGKILL);
        waitpid(id, nullptr, 0);  // Returns at once for a program that another one started.
    }
}

bool Processes::isRunning(string name) { return !processesNamed(name).empty(); }

void Processes::setProperty(string name, string value) { run({"/bin/setprop", name, value}); }

void Processes::closeInheritedFiles() {
    int keep = propertyFile();
    for (int file = STDERR_FILENO + 1; file < 256; file++) {
        if (file != keep) {
            fcntl(file, F_SETFD, FD_CLOEXEC);
        }
    }
}
