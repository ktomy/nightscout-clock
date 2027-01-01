#include "utilities/Text.h"

#include <ArduinoJson.h>

#include <cctype>
#include <cstring>

#include "utilities/Common.h"

string Text::trim(const string& text) {
    size_t from = 0, to = text.size();
    while (from < to && isspace(static_cast<unsigned char>(text[from]))) {
        from++;
    }
    while (to > from && isspace(static_cast<unsigned char>(text[to - 1]))) {
        to--;
    }
    return text.substr(from, to - from);
}

string Text::toLower(string text) {
    for (char& c : text) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

string Text::toUpper(string text) {
    for (char& c : text) {
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

bool Text::startsWith(const string& text, const char* prefix) {
    return text.compare(0, strlen(prefix), prefix) == 0;
}

string Text::strip(const string& text, size_t front, size_t back) {
    return text.size() > front + back ? text.substr(front, text.size() - front - back) : "";
}

string Text::toJson(const string& text) {
    JsonDocument doc;
    doc.set(text);
    string json;
    serializeJson(doc, json);
    return json;
}

string Text::toHex(const uint8_t* data, size_t size) {
    static const char DIGITS[] = "0123456789abcdef";
    string hex;
    hex.reserve(2 * size);
    for (size_t i = 0; i < size; i++) {
        hex += DIGITS[data[i] >> 4];
        hex += DIGITS[data[i] & 0x0F];
    }
    return hex;
}
