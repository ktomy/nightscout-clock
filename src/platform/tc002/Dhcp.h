#ifndef TC002_DHCP_H
#define TC002_DHCP_H

#include <netinet/in.h>

#include <cstdint>
#include <string>
#include <vector>

// Gets an address from the network's router (RFC 2131); the clock's system has no program for it.
namespace Dhcp {
struct Lease {
    in_addr address = {};
    in_addr netmask = {};
    in_addr router = {};
    in_addr server = {};
    std::vector<in_addr> nameServers;
    uint32_t seconds = 0;
};

enum class Message : uint8_t { DISCOVER = 1, OFFER = 2, REQUEST = 3, ACK = 5, NAK = 6 };

// A whole IPv4 packet to everybody in the network. `lease` is what the request asks for: the address
// offered, or with `renew` the one in use.
std::vector<uint8_t> buildPacket(
    Message type, uint32_t number, const uint8_t (&mac)[6], const std::string& hostname,
    const Lease& lease, bool renew);
// Reads an answer to the request with this number; false when the packet is anything else.
bool parsePacket(
    const uint8_t* packet, size_t size, uint32_t number, const uint8_t (&mac)[6], Message& type,
    Lease& lease);

enum class Result { OK, NO_ANSWER, REFUSED };
// Asks for an address, or with `renew` to keep the one in `lease`. Takes up to a few seconds.
Result request(const std::string& interface, const std::string& hostname, bool renew, Lease& lease);
}  // namespace Dhcp

#endif
