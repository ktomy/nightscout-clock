#ifndef TC002_MULTIPART_H
#define TC002_MULTIPART_H

#include <cstdint>

#include "utilities/Common.h"

// Takes the file out of a body in the format multipart/form-data (RFC 7578) as it arrives. Parts that
// are not files are left out.
class Multipart {
public:
    // A piece of the file; `final` marks the last one, which can be empty.
    struct FilePiece {
        string data;
        bool final;
    };

    explicit Multipart(string contentType);
    // The pieces of the file that this piece of the body completes.
    vector<FilePiece> add(const string& piece);

private:
    enum class State { BEFORE_PART, HEADERS, FILE, OTHER_PART, DONE };

    State state = State::BEFORE_PART;
    string boundary;  // with the line end before it
    string rest;      // what has arrived and was not used yet
};

#endif
