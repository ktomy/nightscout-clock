#include "platform/Console.h"

#include <cstdio>
#include <mutex>

// The TC002's USB port is not a serial port, so the debug log goes to a file in memory:
// adb shell cat /tmp/nsclock.log
static const char* LOG = "/tmp/nsclock.log";
static const char* OLD_LOG = "/tmp/nsclock.old.log";
static const long MAX_SIZE = 256 * 1024;

static std::mutex mutex;
static FILE* file = nullptr;

void Console::write(const char* text, size_t length) {
    std::lock_guard<std::mutex> lock(mutex);
    if (file == nullptr) {
        file = fopen(LOG, "ae");
    } else if (ftell(file) > MAX_SIZE) {
        fclose(file);
        rename(LOG, OLD_LOG);
        file = fopen(LOG, "we");
    }
    if (file != nullptr) {
        fwrite(text, 1, length, file);
        fflush(file);
    }
}

// The TC001's installer sets up WiFi through here.
int Console::read() { return -1; }
