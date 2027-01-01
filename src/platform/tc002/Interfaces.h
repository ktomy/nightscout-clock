#ifndef TC002_INTERFACES_H
#define TC002_INTERFACES_H

#include <netinet/in.h>

#include "utilities/Common.h"

// The system's network interfaces, by the calls that its ifconfig and route would make.
namespace Interfaces {
bool hasInterface(string interface);
bool setUp(string interface, bool up);
// Also the address that packets to everybody in the network go to.
bool setAddress(string interface, in_addr address, in_addr netmask);
in_addr address(string interface);
bool setMac(string interface, const uint8_t (&mac)[6]);
// Where packets to other networks go.
bool setRouter(string interface, in_addr router);
void setNameServers(const vector<in_addr>& servers);
}  // namespace Interfaces

#endif
