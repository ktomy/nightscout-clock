#include "utilities/LogBuffer.h"

#include "utilities/Common.h"

#ifdef DEBUG

char LogBuffer::buffer[LogBuffer::CAPACITY];
size_t LogBuffer::writePos = 0;
size_t LogBuffer::used = 0;
std::mutex LogBuffer::mutex;

void LogBuffer::append(const string& message) {
    std::lock_guard<std::mutex> lock(mutex);
    for (const char c : message) {
        buffer[writePos] = c;
        writePos = (writePos + 1) % CAPACITY;
        if (used < CAPACITY) {
            ++used;
        }
    }
}

string LogBuffer::get(const string& heading) {
    std::lock_guard<std::mutex> lock(mutex);
    string result;
    result.reserve(heading.size() + used);
    result = heading;
    // When the buffer wrapped, the oldest byte is at writePos; otherwise at 0.
    const size_t start = used < CAPACITY ? 0 : writePos;
    for (size_t i = 0; i < used; ++i) {
        result += buffer[(start + i) % CAPACITY];
    }
    return result;
}

#endif  // DEBUG
