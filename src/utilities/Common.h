#ifndef COMMON_H
#define COMMON_H

#include <algorithm>
#include <list>
#include <string>
#include <vector>

// The standard library's names that the firmware uses most, written without their std:: prefix. Arduino
// has a String of its own, which the TC001's code also sees, so text is string, in lower case.
using std::list;
using std::max;
using std::min;
using std::string;
using std::to_string;
using std::vector;

#endif  // COMMON_H
