#ifndef CRC32_H
#define CRC32_H

#include <cstddef>
#include <cstdint>

// CRC-32 as zip and PNG use it. Pass 0, or the result so far to go on with more data.
inline uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size) {
    // One entry for each value of four bits: small, and the clock reads each file only at the start.
    static const uint32_t TABLE[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};
    crc = ~crc;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        crc = (crc >> 4) ^ TABLE[crc & 0x0F];
        crc = (crc >> 4) ^ TABLE[crc & 0x0F];
    }
    return ~crc;
}

#endif
