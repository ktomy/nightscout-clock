#ifndef TEXT_H
#define TEXT_H

#include <cstddef>
#include <cstdint>
#include <string>

// What std::string lacks.
namespace Text {
std::string trim(const std::string& text);
std::string toLower(std::string text);
std::string toUpper(std::string text);
bool startsWith(const std::string& text, const char* prefix);
// The text without its first `front` and last `back` characters; empty when it has no more than those.
std::string strip(const std::string& text, size_t front, size_t back);
// `text` as a JSON string, with its quotes.
std::string toJson(const std::string& text);
std::string toHex(const uint8_t* data, size_t size);
}  // namespace Text

#endif
