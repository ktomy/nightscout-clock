// Tests the text the Medtronic CareLink source reads and writes: timestamps, PKCE values, and the
// redirect address a sign-in ends at.

#include <cassert>
#include <cstdio>
#include <cstring>

#include "sources/CareLinkText.h"

using namespace CareLinkText;

static void readsWallClockTimes() {
    assert(wallClockToEpoch("2026-12-10T09:01:00") == 1796893260LL);
    assert(wallClockToEpoch("1970-01-01T00:00:00") == 0);
    assert(wallClockToEpoch("2024-02-29T23:59:59") == 1709251199LL);
    // Fractions and a zone after the seconds are ignored.
    assert(wallClockToEpoch("2026-12-10T09:01:00.536+02:00") == 1796893260LL);
}

static void rejectsWhatItCannotRead() {
    assert(wallClockToEpoch(nullptr) == 0);
    assert(wallClockToEpoch("") == 0);
    assert(wallClockToEpoch("12/10/2026 09:01:00") == 0);
    assert(wallClockToEpoch("2026-13-10T09:01:00") == 0);
    assert(wallClockToEpoch("2026-12-10T24:01:00") == 0);
}

static void findsTheZoneOffset() {
    long long offset = 0;
    // Seen 2026-12-10 in Romania (UTC+2): the phone's upload at 09:00:46 local time, stamped
    // 07:00:48.903 UTC by the server.
    assert(utcOffsetSeconds("2026-12-10T09:00:46", 1796886048903LL, offset));
    assert(offset == 2 * 3600);
    // Behind UTC, and a half-hour zone.
    assert(utcOffsetSeconds("2026-12-10T00:00:10", 1796878800000LL, offset));
    assert(offset == -5 * 3600);
    assert(utcOffsetSeconds("2026-12-10T05:29:40", 1796860800000LL, offset));
    assert(offset == 5 * 3600 + 30 * 60);
    // A few minutes either way still round to the zone.
    assert(utcOffsetSeconds("2026-12-10T09:07:00", 1796886000000LL, offset));
    assert(offset == 2 * 3600);
    assert(!utcOffsetSeconds(nullptr, 1796886048903LL, offset));
    assert(!utcOffsetSeconds("2026-12-10T09:00:46", 0, offset));
    // Days apart: not a zone.
    assert(!utcOffsetSeconds("2026-12-12T09:00:46", 1796886048903LL, offset));
}

static void encodesBase64Url() {
    const uint8_t bytes[] = {0xfb, 0xff, 0xfe, 'a', 'b'};
    assert(base64Url(bytes, 0) == "");
    assert(base64Url(bytes, 1) == "-w");
    assert(base64Url(bytes, 3) == "-__-");
    assert(base64Url(bytes, 5) == "-__-YWI");
    // RFC 7636 appendix B: the SHA-256 of the verifier, as the challenge.
    const uint8_t digest[] = {19, 211, 30,  150, 26,  26,  216, 236, 47,  22,  177,
                              12, 76,  152, 46,  8,   118, 168, 120, 173, 109, 241,
                              68, 86,  110, 225, 137, 74,  203, 112, 249, 195};
    assert(base64Url(digest, sizeof(digest)) == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
}

static void encodesQueryValues() {
    assert(urlEncode("profile openid offline_access") == "profile%20openid%20offline_access");
    assert(urlEncode("com.medtronic.carepartner:/sso") == "com.medtronic.carepartner%3A%2Fsso");
    assert(urlEncode("A-z_0.9~") == "A-z_0.9~");
}

static void readsTheRedirectAddress() {
    const std::string address = "com.medtronic.carepartner:/sso?code=abc_DEF-123&state=s%2Bt%3D";
    assert(queryParameter(address, "code") == "abc_DEF-123");
    assert(queryParameter(address, "state") == "s+t=");
    assert(queryParameter(address, "missing") == "");
    // Only whole names count.
    assert(queryParameter("x:/y?xcode=1&code=2", "code") == "2");
    assert(queryParameter("code=3&state=4", "code") == "3");
    assert(queryParameter("x:/y?code=5#state=6", "state") == "");
    assert(queryParameter("x:/y?code=", "code") == "");
    assert(queryParameter("x:/y?code=a%2", "code") == "a%2");
}

int main() {
    readsWallClockTimes();
    rejectsWhatItCannotRead();
    findsTheZoneOffset();
    encodesBase64Url();
    encodesQueryValues();
    readsTheRedirectAddress();
    printf("CareLink text tests passed\n");
    return 0;
}
