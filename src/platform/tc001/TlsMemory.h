#ifndef TLSMEMORY_H
#define TLSMEMORY_H

#include <cstddef>
#include <cstdint>

#include "utilities/Common.h"

// A TLS connection needs one block of about 17 KB for each of its two record buffers, plus several
// KB more during the handshake. When the heap is too fragmented for those blocks, every handshake
// fails with a memory allocation error although plenty of memory may still be free, and the heap
// does not recover by itself. This routes mbedTLS allocations through a wrapper that counts the
// ones that fail, so the clock can restart instead of failing every request.
//
// A dedicated region reserved at startup for TLS would avoid the fragmentation, but the 60 KB it
// needs leaves the rest of the firmware about 35 KB. Loading the web UI needs about 70 KB for a
// moment, and when the heap ran out the clock lost its WiFi traffic until WiFi reconnected.
class TlsMemory {
public:
    // Call once in setup(), before the first TLS connection.
    static void setup();

    // The allocations that failed since the start. After one, the heap has no block large enough, and
    // only a restart gives memory back.
    static uint32_t failures();

#ifdef DEBUG_MEMORY
    // The bytes mbedTLS holds now, the most it held since the previous call, and the number of
    // failed allocations, for the memory debug lines.
    static string stats();
    // The bytes mbedTLS holds now.
    static size_t bytesNow();
#endif
};

#endif  // TLSMEMORY_H
