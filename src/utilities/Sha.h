#ifndef SHA_H
#define SHA_H

#include <array>
#include <cstdint>

#include "utilities/Common.h"

// The digests that the glucose services ask for (FIPS 180-4).
std::array<uint8_t, 20> sha1(const string& data);
std::array<uint8_t, 32> sha256(const string& data);

#endif
