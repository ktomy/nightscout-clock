#include "platform/tc002/Multipart.h"

#include "utilities/Common.h"

Multipart::Multipart(const string& contentType) {
    const string name = "boundary=";
    const size_t at = contentType.find(name);
    if (at == string::npos) {
        state = State::DONE;
        return;
    }
    string value = contentType.substr(at + name.size());
    value = value[0] == '"' ? value.substr(1, value.find('"', 1) - 1) : value.substr(0, value.find(';'));
    boundary = "\r\n--" + value;
    rest = "\r\n";  // The first boundary has no line before it.
}

void Multipart::add(const string& piece, const Take& take) {
    if (state == State::DONE) {
        return;
    }
    rest += piece;
    while (true) {
        if (state == State::HEADERS) {
            const size_t end = rest.find("\r\n\r\n");
            if (end == string::npos) {
                return;
            }
            state =
                rest.substr(0, end).find("filename=") != string::npos ? State::FILE : State::OTHER_PART;
            rest.erase(0, end + 4);
        }
        // The boundary, and the two characters that tell whether it is the last one.
        const size_t end = rest.find(boundary);
        if (end == string::npos || rest.size() < end + boundary.size() + 2) {
            // Its start can be at the end of what has arrived.
            const size_t keep = boundary.size() + 2;
            const size_t ready = end != string::npos ? end : rest.size() > keep ? rest.size() - keep : 0;
            if (state == State::FILE && ready > 0) {
                take(reinterpret_cast<const uint8_t*>(rest.data()), ready, false);
            }
            rest.erase(0, ready);
            return;
        }
        if (state == State::FILE) {
            take(reinterpret_cast<const uint8_t*>(rest.data()), end, true);
        }
        const bool last = rest.compare(end + boundary.size(), 2, "--") == 0;
        rest.erase(0, end + boundary.size());
        if (last) {
            state = State::DONE;
            return;
        }
        state = State::HEADERS;
    }
}
