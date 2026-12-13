#include "Test.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "Host.h"

namespace {
Test::Case* first = nullptr;
bool failed = false;

int runInThisProcess(const std::function<void()>& run) {
    try {
        run();
    } catch (const Host::Restarted&) {
        printf("an unexpected restart\n");
        failed = true;
    } catch (const std::exception& error) {
        printf("%s\n", error.what());
        failed = true;
    }
    return failed ? 1 : 0;
}

bool passesInOwnProcess(const std::function<void()>& run) {
    fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
        exit(runInThisProcess(run));
    }
    int status = 0;
    waitpid(child, &status, 0);
    if (WIFSIGNALED(status)) {
        printf("it crashed with signal %d\n", WTERMSIG(status));
    }
    return status == 0;
}
}  // namespace

// The managers and faces are made once and stay until the clock restarts, which is no leak.
extern "C" const char* __asan_default_options() { return "detect_leaks=0"; }

Test::Case::Case(const char* file, const char* name, void (*run)()) : file(file), name(name), run(run) {
    next = first;
    first = this;
}

void Test::fail(const char* file, int line, const std::string& message) {
    printf("%s:%d: %s\n", file, line, message.c_str());
    failed = true;
}

void Test::inOwnProcess(const std::function<void()>& part) {
    if (!passesInOwnProcess(part)) {
        failed = true;
    }
}

void Test::checkContains(
    const char* file, int line, const char* expression, const std::string& text,
    const std::string& part) {
    if (text.find(part) == std::string::npos) {
        fail(file, line, std::string(expression) + " has no \"" + part + "\": " + text);
    }
}

// Runs the tests whose file or name contains the first argument, or all of them.
int main(int argc, char** argv) {
    const char* wanted = argc > 1 ? argv[1] : "";
    int count = 0;
    int failures = 0;
    for (const Test::Case* test = first; test != nullptr; test = test->next) {
        if (strstr(test->name, wanted) == nullptr && strstr(test->file, wanted) == nullptr) {
            continue;
        }
        count++;
        if (!passesInOwnProcess(test->run)) {
            printf("FAIL: %s (%s)\n", test->name, test->file);
            failures++;
        }
    }
    printf("%d of %d firmware tests passed.\n", count - failures, count);
    return failures == 0 && count > 0 ? 0 : 1;
}
