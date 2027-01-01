#include "utilities/Url.h"

#include <cstdlib>

#include "utilities/Common.h"
#include "utilities/Text.h"

bool Url::parse(const string& address, Url& url) {
    const string text = Text::trim(address);
    const size_t schemeEnd = text.find("://");
    if (schemeEnd == string::npos) {
        return false;
    }
    const string scheme = Text::toLower(text.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https") {
        return false;
    }
    Url parsed;
    parsed.https = scheme == "https";

    const size_t start = schemeEnd + 3;
    const size_t authorityEnd = text.find_first_of("/?#", start);
    string authority = text.substr(start, authorityEnd - start);
    const size_t userEnd = authority.rfind('@');
    if (userEnd != string::npos) {
        authority.erase(0, userEnd + 1);
    }
    const size_t colon = authority.find(':');
    parsed.host = Text::toLower(authority.substr(0, colon));
    if (parsed.host.empty()) {
        return false;
    }
    const int port = colon == string::npos ? 0 : atoi(authority.c_str() + colon + 1);
    parsed.port = static_cast<uint16_t>(port > 0 && port <= 65535 ? port : parsed.https ? 443 : 80);

    if (authorityEnd != string::npos) {
        parsed.target = text.substr(authorityEnd, text.find('#', authorityEnd) - authorityEnd);
    }
    if (parsed.target.empty() || parsed.target[0] != '/') {
        parsed.target.insert(0, "/");
    }
    url = parsed;
    return true;
}

string Url::toString() const {
    string address = (https ? "https://" : "http://") + host;
    if (port != (https ? 443 : 80)) {
        address += ":" + to_string(port);
    }
    return address + target;
}

string Url::encode(const string& text) {
    static const char DIGITS[] = "0123456789ABCDEF";
    string encoded;
    encoded.reserve(text.size());
    for (const char c : text) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                           c == '-' || c == '.' || c == '_' || c == '~';
        if (plain) {
            encoded += c;
        } else {
            const uint8_t byte = static_cast<uint8_t>(c);
            encoded += '%';
            encoded += DIGITS[byte >> 4];
            encoded += DIGITS[byte & 0x0F];
        }
    }
    return encoded;
}
