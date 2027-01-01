#ifndef LOG_H
#define LOG_H

// The debug log: lines with the time and the function they come from, on the console and in LogBuffer.
// Release builds have none, and do not evaluate the arguments.
#ifdef DEBUG

#include "utilities/Common.h"

namespace Log {
void line(const char* function, const string& message);
void format(const char* function, const char* format, ...) __attribute__((format(printf, 2, 3)));
}  // namespace Log

#define DEBUG_PRINTLN(x) Log::line(__func__, x)
#define DEBUG_PRINTF(...) Log::format(__func__, __VA_ARGS__)

#else

#define DEBUG_PRINTLN(x) \
    do {                 \
    } while (false)
#define DEBUG_PRINTF(...) \
    do {                  \
    } while (false)

#endif

#endif
