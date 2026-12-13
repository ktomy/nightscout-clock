#include "utilities/Url.h"

#include <cstdlib>

#include "utilities/Text.h"

bool Url::parse(const std::string& address, Url& url) {
    const std::string text = Text::trim(address);
    const size_t schemeEnd = text.find("://");
    if (schemeEnd == std::string::npos) {
        return false;
    }
    const std::string scheme = Text::toLower(text.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https") {
        return false;
    }
    Url parsed;
    parsed.https = scheme == "https";

    const size_t start = schemeEnd + 3;
    const size_t authorityEnd = text.find_first_of("/?#", start);
    std::string authority = text.substr(start, authorityEnd - start);
    const size_t userEnd = authority.rfind('@');
    if (userEnd != std::string::npos) {
        authority.erase(0, userEnd + 1);
    }
    const size_t colon = authority.find(':');
    parsed.host = Text::toLower(authority.substr(0, colon));
    if (parsed.host.empty()) {
        return false;
    }
    const int port = colon == std::string::npos ? 0 : atoi(authority.c_str() + colon + 1);
    parsed.port = static_cast<uint16_t>(port > 0 && port <= 65535 ? port : parsed.https ? 443 : 80);

    if (authorityEnd != std::string::npos) {
        parsed.target = text.substr(authorityEnd, text.find('#', authorityEnd) - authorityEnd);
    }
    if (parsed.target.empty() || parsed.target[0] != '/') {
        parsed.target.insert(0, "/");
    }
    url = parsed;
    return true;
}

std::string Url::toString() const {
    std::string address = (https ? "https://" : "http://") + host;
    if (port != (https ? 443 : 80)) {
        address += ":" + std::to_string(port);
    }
    return address + target;
}

std::string Url::encode(const std::string& text) {
    static const char DIGITS[] = "0123456789ABCDEF";
    std::string encoded;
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
