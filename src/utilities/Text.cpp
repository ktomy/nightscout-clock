#include "utilities/Text.h"

#include <ArduinoJson.h>

#include <cctype>
#include <cstring>

std::string Text::trim(const std::string& text) {
    size_t from = 0, to = text.size();
    while (from < to && isspace(static_cast<unsigned char>(text[from]))) {
        from++;
    }
    while (to > from && isspace(static_cast<unsigned char>(text[to - 1]))) {
        to--;
    }
    return text.substr(from, to - from);
}

std::string Text::toLower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string Text::toUpper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

bool Text::startsWith(const std::string& text, const char* prefix) {
    return text.compare(0, strlen(prefix), prefix) == 0;
}

std::string Text::strip(const std::string& text, size_t front, size_t back) {
    return text.size() > front + back ? text.substr(front, text.size() - front - back) : "";
}

std::string Text::toJson(const std::string& text) {
    JsonDocument doc;
    doc.set(text);
    std::string json;
    serializeJson(doc, json);
    return json;
}

std::string Text::toHex(const uint8_t* data, size_t size) {
    static const char DIGITS[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(2 * size);
    for (size_t i = 0; i < size; i++) {
        hex += DIGITS[data[i] >> 4];
        hex += DIGITS[data[i] & 0x0F];
    }
    return hex;
}
