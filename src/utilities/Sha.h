#ifndef SHA_H
#define SHA_H

#include <cstdint>

#include "utilities/Common.h"

// The digests that the glucose services ask for (FIPS 180-4): 20 bytes, and 32.
vector<uint8_t> sha1(const string& data);
vector<uint8_t> sha256(const string& data);

#endif
