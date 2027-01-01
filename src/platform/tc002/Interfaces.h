#ifndef TC002_INTERFACES_H
#define TC002_INTERFACES_H

#include <netinet/in.h>

#include "utilities/Common.h"

// The system's network interfaces, by the calls that its ifconfig and route would make.
namespace Interfaces {
bool hasInterface(const string& interface);
bool setUp(const string& interface, bool up);
// Also the address that packets to everybody in the network go to.
bool setAddress(const string& interface, in_addr address, in_addr netmask);
in_addr address(const string& interface);
bool setMac(const string& interface, const uint8_t (&mac)[6]);
// Where packets to other networks go.
bool setRouter(const string& interface, in_addr router);
void setNameServers(const vector<in_addr>& servers);
}  // namespace Interfaces

#endif
