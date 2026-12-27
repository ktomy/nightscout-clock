#ifndef CareLinkText_h
#define CareLinkText_h

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

#include <cstdint>
#include <cstdio>
#include <string>

#include "LibreLinkUpTimestamp.h"

// Text the Medtronic CareLink source reads and writes: the pump's timestamps, the PKCE values of
// the sign-in, and the redirect address a sign-in ends at.
namespace CareLinkText {

// Reads a CareLink timestamp such as "2026-12-10T09:01:00", a wall-clock time without a zone, as
// if it were UTC. Returns 0 when it cannot be read.
inline long long wallClockToEpoch(const char* text) {
    if (text == nullptr) {
        return 0;
    }
    int year, month, day, hour, minute, second;
    if (sscanf(text, "%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6 ||
        year < 2000 || month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || second < 0 || second > 60) {
        return 0;
    }
    return LibreLinkUpTimestamp::daysFromCivil(year, month, day) * 86400LL + hour * 3600LL +
           minute * 60LL + second;
}

// The readings carry the time of the pump's (or the phone's) clock without its zone. The same
// upload is also stamped by the server in UTC, as milliseconds: the difference, rounded to a
// quarter of an hour, is the zone's offset. Returns false when either is missing, or when the
// difference is no zone.
inline bool roundedUtcOffset(long long difference, long long& offset) {
    const long long quarter = 15 * 60;
    offset = (difference >= 0 ? difference + quarter / 2 : difference - quarter / 2) / quarter * quarter;
    // UTC-12 to UTC+14; anything else is not a zone.
    return offset >= -12 * 3600 && offset <= 14 * 3600;
}

inline bool utcOffsetSeconds(const char* wallClockText, long long serverMillis, long long& offset) {
    long long wallClock = wallClockToEpoch(wallClockText);
    if (wallClock == 0 || serverMillis <= 0) {
        return false;
    }
    return roundedUtcOffset(wallClock - serverMillis / 1000, offset);
}

// Base64url without padding (RFC 4648 section 5), as PKCE and the state of a sign-in use it.
inline std::string base64Url(const uint8_t* data, size_t length) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve((length * 4 + 2) / 3);
    size_t i = 0;
    for (; i + 2 < length; i += 3) {
        uint32_t n = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63];
        out += alphabet[n & 63];
    }
    if (length - i == 1) {
        uint32_t n = data[i] << 16;
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
    } else if (length - i == 2) {
        uint32_t n = (data[i] << 16) | (data[i + 1] << 8);
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63];
    }
    return out;
}

// Percent-encodes everything but the unreserved characters, for a query string.
inline std::string urlEncode(const std::string& text) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// The value of one parameter in the query of an address such as
// "com.medtronic.carepartner:/sso?code=...&state=...", percent-decoded. A bare query without the
// address before it works too. Returns an empty string when the parameter is not there.
inline std::string queryParameter(const std::string& address, const std::string& name) {
    size_t start = address.find('?');
    start = start == std::string::npos ? 0 : start + 1;
    while (start < address.size()) {
        size_t end = address.find_first_of("&#", start);
        if (end == std::string::npos) {
            end = address.size();
        }
        size_t equals = address.find('=', start);
        if (equals != std::string::npos && equals < end &&
            address.compare(start, equals - start, name) == 0 && equals - start == name.size()) {
            std::string value;
            for (size_t i = equals + 1; i < end; i++) {
                char c = address[i];
                if (c == '%' && i + 2 < end) {
                    int byte = 0;
                    if (sscanf(address.substr(i + 1, 2).c_str(), "%2x", &byte) == 1) {
                        value += (char)byte;
                        i += 2;
                        continue;
                    }
                } else if (c == '+') {
                    c = ' ';
                }
                value += c;
            }
            return value;
        }
        if (address[end] == '#' || end == address.size()) {
            break;
        }
        start = end + 1;
    }
    return "";
}

}  // namespace CareLinkText

#endif
