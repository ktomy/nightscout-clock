#ifndef URL_H
#define URL_H

#include <cstdint>
#include <string>

// The parts of an HTTP or HTTPS address.
struct Url {
    bool https = false;
    std::string host;
    uint16_t port = 0;
    std::string target;  // path and query, from the first slash; "/" when the address has none

    // False for an address without http:// or https://, or without a host. A user name and password in
    // it, and a fragment, are left out.
    static bool parse(const std::string& address, Url& url);
    // The address again; the port only when it is not the scheme's own.
    std::string toString() const;

    // `text` with everything but letters, digits and -._~ as %XX.
    static std::string encode(const std::string& text);
};

#endif
