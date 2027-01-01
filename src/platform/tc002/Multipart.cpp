#include "platform/tc002/Multipart.h"

#include "utilities/Common.h"

Multipart::Multipart(string contentType) {
    string name = "boundary=";
    size_t at = contentType.find(name);
    if (at == string::npos) {
        state = State::DONE;
        return;
    }
    string value = contentType.substr(at + name.size());
    value = value[0] == '"' ? value.substr(1, value.find('"', 1) - 1) : value.substr(0, value.find(';'));
    boundary = "\r\n--" + value;
    rest = "\r\n";  // The first boundary has no line before it.
}

vector<Multipart::FilePiece> Multipart::add(const string& piece) {
    vector<FilePiece> file;
    if (state == State::DONE) {
        return file;
    }
    rest += piece;
    while (true) {
        if (state == State::HEADERS) {
            size_t end = rest.find("\r\n\r\n");
            if (end == string::npos) {
                return file;
            }
            state =
                rest.substr(0, end).find("filename=") != string::npos ? State::FILE : State::OTHER_PART;
            rest.erase(0, end + 4);
        }
        // The boundary, and the two characters that tell whether it is the last one.
        size_t end = rest.find(boundary);
        if (end == string::npos || rest.size() < end + boundary.size() + 2) {
            // Its start can be at the end of what has arrived.
            size_t keep = boundary.size() + 2;
            size_t ready = 0;
            if (end != string::npos) {
                ready = end;
            } else if (rest.size() > keep) {
                ready = rest.size() - keep;
            }
            if (state == State::FILE && ready > 0) {
                file.push_back({rest.substr(0, ready), false});
            }
            rest.erase(0, ready);
            return file;
        }
        if (state == State::FILE) {
            file.push_back({rest.substr(0, end), true});
        }
        bool last = rest.compare(end + boundary.size(), 2, "--") == 0;
        rest.erase(0, end + boundary.size());
        if (last) {
            state = State::DONE;
            return file;
        }
        state = State::HEADERS;
    }
}
