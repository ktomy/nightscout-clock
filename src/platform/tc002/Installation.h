#ifndef TC002_INSTALLATION_H
#define TC002_INSTALLATION_H

#include "utilities/Common.h"

// Puts NSClock's file system in the place of the one that came with the clock, and back. scripts/tc002/
// install.py runs this from a copy of the firmware in memory, as it takes away the partition that the
// firmware normally runs from.
//
// The "res" partition has 8 MB. Its start is mounted as /res when the clock starts. The upper half keeps
// the file system that was there before the installation, which is Ulanzi's firmware, with a block in
// front of it that describes it.
namespace Installation {
// Installs the file system in `image`, whose SHA-256 is `digest` in hexadecimal, and restarts the clock.
// Returns the exit code of the program when it does not.
int install(const string& image, const string& digest);
// Puts back what was there before.
int restore();
}  // namespace Installation

#endif
