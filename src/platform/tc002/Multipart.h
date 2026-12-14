#ifndef TC002_MULTIPART_H
#define TC002_MULTIPART_H

#include <cstdint>
#include <functional>
#include <string>

// Takes the file out of a body in the format multipart/form-data (RFC 7578) as it arrives. Parts that
// are not files are left out.
class Multipart {
public:
    // A piece of the file; `final` marks the last one, which can be empty.
    using Take = std::function<void(const uint8_t* data, size_t size, bool final)>;

    explicit Multipart(const std::string& contentType);
    void add(const std::string& piece, const Take& take);

private:
    enum class State { BEFORE_PART, HEADERS, FILE, OTHER_PART, DONE };

    State state = State::BEFORE_PART;
    std::string boundary;  // with the line end before it
    std::string rest;      // what has arrived and was not used yet
};

#endif
