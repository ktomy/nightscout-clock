#ifndef PLATFORM_MEMORY_H
#define PLATFORM_MEMORY_H

#include <cstddef>

#include "utilities/Common.h"

// What small devices have to watch: free memory, and whether encrypted connections still get theirs.
// Platforms with plenty of it answer with nothing.
namespace Memory {
// Call from the main loop. Restarts the clock when only that gives a connection the memory it needs.
void restartIfExhausted();
// For the debug log: the memory, the stack and the WiFi signal in one line. Empty when there is
// nothing to tell.
string report();
// The memory free now and the least there has been since the start, in bytes; 0 when not known.
size_t freeNow();
size_t lowestFree();
// What encrypted connections hold now.
size_t heldByConnections();
}  // namespace Memory

#endif
