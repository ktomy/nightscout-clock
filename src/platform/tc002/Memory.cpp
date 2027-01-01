#include "platform/Memory.h"

#include <cstdio>
#include <cstdlib>

#include "platform/Wifi.h"
#include "platform/tc002/Files.h"
#include "utilities/Common.h"

namespace {
// A value in kB from one of the kernel's reports.
size_t kilobytes(const char* path, const char* name) {
    string text;
    const size_t at = Files::read(path, text) ? text.find(name) : string::npos;
    return at != string::npos ? strtoul(text.c_str() + text.find(':', at) + 1, nullptr, 10) : 0;
}
}  // namespace

// Linux has the memory for encrypted connections, also when it is fragmented.
void Memory::restartIfExhausted() {}

string Memory::report() {
    char text[160];
    snprintf(
        text, sizeof(text), "%zu kB used, at most %zu kB, %zu kB available, RSSI %d dBm",
        kilobytes("/proc/self/status", "VmRSS"), kilobytes("/proc/self/status", "VmHWM"),
        kilobytes("/proc/meminfo", "MemAvailable"), Wifi::rssi());
    return text;
}

size_t Memory::freeNow() { return kilobytes("/proc/meminfo", "MemAvailable") * 1024; }

size_t Memory::lowestFree() { return 0; }

size_t Memory::heldByConnections() { return 0; }
