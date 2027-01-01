#include "utilities/Log.h"

#ifdef DEBUG

#include <cstdarg>
#include <cstdio>
#include <new>

#include "platform/Console.h"
#include "platform/System.h"
#include "utilities/Common.h"
#include "utilities/LogBuffer.h"

void Log::line(const char* function, const string& message) {
    char prefix[80];
    snprintf(
        prefix, sizeof(prefix), "[%lu] [%s]: ", static_cast<unsigned long>(System::millis()), function);
    try {
        string text = prefix + message;
        while (!text.empty() && text.back() == '\n') {
            text.pop_back();
        }
        text += '\n';
        Console::write(text.data(), text.size());
        LogBuffer::append(text);
    } catch (const std::bad_alloc&) {
        // Logging must not be what stops a clock that is short of memory.
        Console::write(message.data(), message.size());
        Console::write("\n", 1);
    }
}

void Log::format(const char* function, const char* format, ...) {
    char text[256];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    line(function, text);
}

#endif  // DEBUG
