#ifndef PLATFORM_CONSOLE_H
#define PLATFORM_CONSOLE_H

#include <cstddef>

// The serial port, or what takes its place: the debug log goes out here, and the installer's WiFi setup
// (improv_consume.h) comes in.
namespace Console {
void write(const char* text, size_t length);
// The next byte that has arrived, or -1 when there is none.
int read();
}  // namespace Console

#endif
