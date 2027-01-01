#include "platform/Memory.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include "TlsMemory.h"
#include "globals.h"
#include "utilities/Common.h"

// All of these count only the memory malloc() can use: ESP.getFreeHeap() and MALLOC_CAP_INTERNAL also
// count about 38 KB of IRAM that takes only 32-bit allocations, so the heap ran out while they showed
// 40 KB free.

namespace {
// In the first minutes after starting a restart would not help and could repeat.
constexpr uint32_t NO_RESTART_AFTER_START_MS = 10 * 60 * 1000;
}  // namespace

void Memory::restartIfExhausted() {
    if (TlsMemory::failures() == 0 || millis() < NO_RESTART_AFTER_START_MS) {
        return;
    }
    DEBUG_PRINTF(
        "TLS could not get memory (%u failed allocations, free heap %u, largest block %u), restarting",
        TlsMemory::failures(), heap_caps_get_free_size(MALLOC_CAP_8BIT),
        heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    delay(500);  // let the serial output finish
    ESP.restart();
}

// The largest block matters most: a TLS handshake fails when no single block is big enough for it. More
// free blocks for the same free memory means a more fragmented heap.
string Memory::report() {
    multi_heap_info_t heap;
    heap_caps_get_info(&heap, MALLOC_CAP_8BIT);
    char text[200];
    snprintf(
        text, sizeof(text),
        "free heap %u, largest block %u, lowest free heap %u, free blocks %u, stack never used %u, "
        "RSSI %d dBm",
        heap.total_free_bytes, heap.largest_free_block, heap.minimum_free_bytes, heap.free_blocks,
        uxTaskGetStackHighWaterMark(NULL), WiFi.isConnected() ? WiFi.RSSI() : 0);
    string report = text;
#ifdef DEBUG_MEMORY
    report += "; " + TlsMemory::stats();
#endif
    return report;
}

size_t Memory::freeNow() { return heap_caps_get_free_size(MALLOC_CAP_8BIT); }

size_t Memory::lowestFree() { return heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT); }

size_t Memory::heldByConnections() {
#ifdef DEBUG_MEMORY
    return TlsMemory::bytesNow();
#else
    return 0;
#endif
}
