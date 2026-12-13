#ifndef LOGBUFFER_H
#define LOGBUFFER_H

#ifdef DEBUG

#include <cstddef>
#include <mutex>
#include <string>

// In-memory ring buffer holding the most recent debug log output, served by
// GET /api/logs. Sized at 16KB to keep the memory footprint modest. Guarded by
// a mutex because both the main loop and the web server's task may log.
class LogBuffer {
public:
    static void append(const std::string& message);
    // Returns the buffered log, oldest first, after `heading`.
    static std::string get(const std::string& heading = "");

private:
    static constexpr size_t CAPACITY = 16 * 1024;
    static char buffer[CAPACITY];
    static size_t writePos;
    static size_t used;
    static std::mutex mutex;
};

#endif  // DEBUG

#endif  // LOGBUFFER_H
