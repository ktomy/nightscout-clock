#ifndef TC002_FILES_H
#define TC002_FILES_H

#include <string>

// What the clock keeps over a restart and an update: the settings, sign-ins and firmware. The tests have
// a directory of their own.
#ifndef DATA_DIRECTORY
#define DATA_DIRECTORY "/data/nsclock"
#endif

namespace Files {

bool exists(const std::string& path);
// Creates the directory and those above it.
bool makeDirectory(const std::string& path);
// False when the file is not there or cannot be read; errno tells which.
bool read(const std::string& path, std::string& contents);
// Replaces the file. After a power cut it holds either what it had before or all of the new contents.
bool write(const std::string& path, const std::string& contents);
// For files of the kernel, which take what they are told in one piece.
bool tell(const std::string& path, const std::string& text);
// Makes changes in the directory, such as a renamed file, survive a power cut.
void syncDirectory(const std::string& path);
}  // namespace Files

#endif
