#ifndef TC002_FILES_H
#define TC002_FILES_H

#include "utilities/Common.h"

// What the clock keeps over a restart and an update: the settings, sign-ins and firmware. The tests have
// a directory of their own.
#ifndef DATA_DIRECTORY
#define DATA_DIRECTORY "/data/nsclock"
#endif

namespace Files {

bool exists(const string& path);
// Creates the directory and those above it.
bool makeDirectory(const string& path);
// False when the file is not there or cannot be read; errno tells which.
bool read(const string& path, string& contents);
// Replaces the file. After a power cut it holds either what it had before or all of the new contents.
bool write(const string& path, const string& contents);
// For files of the kernel, which take what they are told in one piece.
bool tell(const string& path, const string& text);
// Makes changes in the directory, such as a renamed file, survive a power cut.
void syncDirectory(const string& path);
}  // namespace Files

#endif
