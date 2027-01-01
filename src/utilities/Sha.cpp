#include "utilities/Sha.h"

#include <cstddef>

#include "utilities/Common.h"

static const size_t BLOCK = 64;

static uint32_t rotateLeft(uint32_t value, int bits) { return (value << bits) | (value >> (32 - bits)); }
static uint32_t rotateRight(uint32_t value, int bits) {
    return (value >> bits) | (value << (32 - bits));
}

// Both digests take the data in blocks, with padding and the length at the end.
static size_t blockCount(const string& data) { return (data.size() + 8) / BLOCK + 1; }

// One of the blocks as sixteen big-endian words.
static void readBlock(const string& data, size_t block, uint32_t words[16]) {
    bool last = block == blockCount(data) - 1;
    uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
    for (int i = 0; i < 16; i++) {
        words[i] = 0;
    }
    for (size_t i = 0; i < BLOCK; i++) {
        size_t position = block * BLOCK + i;
        uint8_t byte = 0;
        if (position < data.size()) {
            byte = static_cast<uint8_t>(data[position]);
        } else if (position == data.size()) {
            byte = 0x80;
        } else if (last && i >= BLOCK - 8) {
            byte = static_cast<uint8_t>(bits >> (8 * (BLOCK - 1 - i)));
        }
        words[i / 4] = (words[i / 4] << 8) | byte;
    }
}

static vector<uint8_t> toBytes(const uint32_t words[], size_t size) {
    vector<uint8_t> bytes;
    for (size_t i = 0; i < size; i++) {
        bytes.push_back(static_cast<uint8_t>(words[i / 4] >> (24 - 8 * (i % 4))));
    }
    return bytes;
}

namespace {
struct Sha1State {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};

    void addBlock(const uint32_t words[16]) {
        uint32_t w[80];
        for (int i = 0; i < 80; i++) {
            w[i] = i < 16 ? words[i] : rotateLeft(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d), k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d, k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d, k = 0xCA62C1D6;
            }
            uint32_t next = rotateLeft(a, 5) + f + e + k + w[i];
            e = d, d = c, c = rotateLeft(b, 30), b = a, a = next;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
    }
};
}  // namespace

static const uint32_t SHA256_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

namespace {
struct Sha256State {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

    void addBlock(const uint32_t words[16]) {
        uint32_t w[64];
        for (int i = 0; i < 64; i++) {
            if (i < 16) {
                w[i] = words[i];
                continue;
            }
            uint32_t s0 = rotateRight(w[i - 15], 7) ^ rotateRight(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotateRight(w[i - 2], 17) ^ rotateRight(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t v[8];
        for (int i = 0; i < 8; i++) {
            v[i] = h[i];
        }
        for (int i = 0; i < 64; i++) {
            uint32_t s1 = rotateRight(v[4], 6) ^ rotateRight(v[4], 11) ^ rotateRight(v[4], 25);
            uint32_t choice = (v[4] & v[5]) ^ (~v[4] & v[6]);
            uint32_t t1 = v[7] + s1 + choice + SHA256_K[i] + w[i];
            uint32_t s0 = rotateRight(v[0], 2) ^ rotateRight(v[0], 13) ^ rotateRight(v[0], 22);
            uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            for (int j = 7; j > 0; j--) {
                v[j] = v[j - 1];
            }
            v[4] += t1;
            v[0] = t1 + s0 + majority;
        }
        for (int i = 0; i < 8; i++) {
            h[i] += v[i];
        }
    }
};
}  // namespace

vector<uint8_t> sha1(const string& data) {
    Sha1State state;
    for (size_t block = 0; block < blockCount(data); block++) {
        uint32_t words[16];
        readBlock(data, block, words);
        state.addBlock(words);
    }
    return toBytes(state.h, 20);
}

vector<uint8_t> sha256(const string& data) {
    Sha256State state;
    for (size_t block = 0; block < blockCount(data); block++) {
        uint32_t words[16];
        readBlock(data, block, words);
        state.addBlock(words);
    }
    return toBytes(state.h, 32);
}
