#include "platform/tc002/Processes.h"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <functional>

#include "platform/tc002/Files.h"

namespace {
// The system's properties are in memory shared through a file that every program inherits; its number is
// at the start of this variable. setprop does not work without it.
int propertyFile() {
    const char* workspace = getenv("ANDROID_PROPERTY_WORKSPACE");
    return workspace != nullptr ? atoi(workspace) : -1;
}

pid_t launch(const std::vector<std::string>& command, const std::string& log) {
    std::vector<char*> arguments;
    for (const std::string& argument : command) {
        arguments.push_back(const_cast<char*>(argument.c_str()));
    }
    arguments.push_back(nullptr);
    // Opened before the fork: in a program with threads, the child may only make simple system calls.
    const int output = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    const int keep = propertyFile();
    const pid_t child = fork();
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

void forEachNamed(const std::string& name, const std::function<void(pid_t)>& act) {
    DIR* processes = opendir("/proc");
    if (processes == nullptr) {
        return;
    }
    while (const dirent* entry = readdir(processes)) {
        const pid_t id = atoi(entry->d_name);
        std::string comm;
        if (id > 1 && Files::read(std::string("/proc/") + entry->d_name + "/comm", comm) &&
            comm == name + "\n") {
            act(id);
        }
    }
    closedir(processes);
}
}  // namespace

bool Processes::run(const std::vector<std::string>& command) {
    const pid_t child = launch(command, "/dev/null");
    int status = -1;
    return child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) &&
           WEXITSTATUS(status) == 0;
}

pid_t Processes::start(const std::vector<std::string>& command, const std::string& log) {
    return launch(command, log);
}

void Processes::endAll(const std::string& name) {
    forEachNamed(name, [](pid_t id) {
        kill(id, SIGKILL);
        waitpid(id, nullptr, 0);  // Returns at once for a program that another one started.
    });
}

bool Processes::isRunning(const std::string& name) {
    bool found = false;
    forEachNamed(name, [&found](pid_t) { found = true; });
    return found;
}

void Processes::setProperty(const std::string& name, const std::string& value) {
    run({"/bin/setprop", name, value});
}

void Processes::closeInheritedFiles() {
    const int keep = propertyFile();
    for (int file = STDERR_FILENO + 1; file < 256; file++) {
        if (file != keep) {
            fcntl(file, F_SETFD, FD_CLOEXEC);
        }
    }
}
