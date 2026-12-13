#ifndef FIRMWARE_H
#define FIRMWARE_H

#include <string>
#include <vector>

#include "Host.h"
#include "Test.h"
#include "sources/BGSource.h"

// What tests of the running firmware have in common.
namespace Firmware {
// Saves `settings`, a JSON object laid over a clock that is set up for the WiFi network "home", and
// starts the clock there.
void start(const std::string& settings);
// The same without starting.
void save(const std::string& settings);
// Runs the main loop for this long, with a pass every `stepMs`.
void run(uint32_t ms, uint32_t stepMs = 50);
// Runs the main loop until the condition holds, at most `ms`; false if it never did.
bool runUntil(uint32_t ms, bool (*condition)());
// Holds a button down for this long while the main loop runs, and lets it go.
void press(Button button, uint32_t ms = 100);

// Seconds since 1970 as the clock and its servers know it.
long long now();
std::string status();

// The newest reading the clock has, as "123 FLAT", or "none".
std::string newest();
size_t readingsCount();

// One reading in Nightscout's JSON, `age` seconds old.
std::string nightscoutEntry(int sgv, const char* direction, long long age);
Host::HttpAnswer json(const std::string& body, int status = 200);
}  // namespace Firmware

#endif
