#ifndef PLATFORM_SYSTEM_H
#define PLATFORM_SYSTEM_H

#include <time.h>

#include <cstddef>
#include <cstdint>

// Time, restarting and memory: what the clock needs from the system it runs on. Each platform has one
// implementation, chosen at link time: src/platform/tc001/ for the clock, web/emulator/ for the
// settings page's preview, and test/host/ for the tests.
namespace System {
// Milliseconds since the start. Wraps after about 49.7 days, so compare differences, as uint32_t.
uint32_t millis();
uint64_t uptimeSeconds();
void delay(uint32_t ms);

// UTC in seconds since 1970; a small number until the time is known.
time_t now();
// `time` in the time zone set by setTimezone().
tm localTime(time_t time);
// A POSIX time zone, such as CET-1CEST,M3.5.0,M10.5.0/3.
void setTimezone(const char* posixTimezone);
// Starts keeping the time from this NTP server.
void startTimeSync(const char* server);

// Restarts the clock. On the host it throws instead, which ends the code that asked for it too.
[[noreturn]] void restart();
// Why the clock started, for the debug log, such as "a crash".
const char* startReason();
void fillRandom(uint8_t* data, size_t size);
}  // namespace System

#endif
