#ifndef TEXT_H
#define TEXT_H

#include <cstddef>
#include <cstdint>

#include "utilities/Common.h"

// What string lacks.
namespace Text {
string trim(const string& text);
string toLower(string text);
string toUpper(string text);
bool startsWith(const string& text, const char* prefix);
// The text without its first `front` and last `back` characters; empty when it has no more than those.
string strip(const string& text, size_t front, size_t back);
// `text` as a JSON string, with its quotes.
string toJson(const string& text);
string toHex(const uint8_t* data, size_t size);
}  // namespace Text

#endif
