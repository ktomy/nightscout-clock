#include "platform/tc002/Dhcp.h"

#include <arpa/inet.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>

#include "platform/System.h"

namespace {
constexpr size_t IP_SIZE = 20;
constexpr size_t UDP_SIZE = 8;
constexpr size_t BOOTP_SIZE = 236;
constexpr uint8_t MAGIC[4] = {99, 130, 83, 99};
constexpr uint16_t SERVER_PORT = 67;
constexpr uint16_t CLIENT_PORT = 68;

enum Option : uint8_t {
    NETMASK = 1,
    ROUTER = 3,
    NAME_SERVERS = 6,
    HOSTNAME = 12,
    REQUESTED_ADDRESS = 50,
    LEASE_TIME = 51,
    MESSAGE_TYPE = 53,
    SERVER_ID = 54,
    WANTED = 55,
    CLIENT_ID = 61,
    END = 255
};

void put16(uint8_t* at, size_t value) {
    at[0] = static_cast<uint8_t>(value >> 8);
    at[1] = static_cast<uint8_t>(value);
}

uint16_t checksum(const uint8_t* data, size_t size, uint32_t sum = 0) {
    for (size_t i = 0; i < size; i++) {
        sum += i % 2 == 0 ? data[i] << 8 : data[i];
    }
    while (sum >> 16 != 0) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return static_cast<uint16_t>(~sum);
}

void addOption(std::vector<uint8_t>& packet, uint8_t option, const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    packet.push_back(option);
    packet.push_back(static_cast<uint8_t>(size));
    packet.insert(packet.end(), bytes, bytes + size);
}
}  // namespace

std::vector<uint8_t> Dhcp::buildPacket(
    Message type, uint32_t number, const uint8_t (&mac)[6], const std::string& hostname,
    const Lease& lease, bool renew) {
    std::vector<uint8_t> packet(IP_SIZE + UDP_SIZE + BOOTP_SIZE);
    uint8_t* bootp = &packet[IP_SIZE + UDP_SIZE];
    bootp[0] = 1;  // From a client
    bootp[1] = 1;  // on Ethernet
    bootp[2] = 6;  // with 6 bytes of address.
    memcpy(bootp + 4, &number, 4);
    bootp[10] = 0x80;  // Answers to everybody, as the clock does not have its address yet.
    if (renew) {
        memcpy(bootp + 12, &lease.address, 4);
    }
    memcpy(bootp + 28, mac, 6);

    packet.insert(packet.end(), MAGIC, MAGIC + 4);
    addOption(packet, MESSAGE_TYPE, &type, 1);
    uint8_t client[7] = {1};
    memcpy(client + 1, mac, 6);
    addOption(packet, CLIENT_ID, client, sizeof(client));
    if (type == Message::REQUEST && !renew) {
        addOption(packet, REQUESTED_ADDRESS, &lease.address, 4);
        addOption(packet, SERVER_ID, &lease.server, 4);
    }
    if (!hostname.empty()) {
        addOption(packet, HOSTNAME, hostname.data(), std::min<size_t>(hostname.size(), 63));
    }
    const uint8_t wanted[] = {NETMASK, ROUTER, NAME_SERVERS, LEASE_TIME};
    addOption(packet, WANTED, wanted, sizeof(wanted));
    packet.push_back(END);
    packet.resize(std::max<size_t>(packet.size(), IP_SIZE + UDP_SIZE + 300));  // Some routers want this.

    uint8_t* ip = packet.data();
    ip[0] = 0x45;
    put16(ip + 2, packet.size());
    ip[8] = 64;
    ip[9] = IPPROTO_UDP;
    if (renew) {
        memcpy(ip + 12, &lease.address, 4);
    }
    memset(ip + 16, 0xFF, 4);
    put16(ip + 10, checksum(ip, IP_SIZE));
    uint8_t* udp = ip + IP_SIZE;
    const size_t udpSize = packet.size() - IP_SIZE;
    put16(udp, CLIENT_PORT);
    put16(udp + 2, SERVER_PORT);
    put16(udp + 4, udpSize);
    // The sum takes in the two addresses, the protocol and the size.
    const uint32_t start = static_cast<uint16_t>(~checksum(ip + 12, 8)) + IPPROTO_UDP + udpSize;
    const uint16_t sum = checksum(udp, udpSize, start);
    put16(udp + 6, sum == 0 ? 0xFFFF : sum);
    return packet;
}

bool Dhcp::parsePacket(
    const uint8_t* packet, size_t size, uint32_t number, const uint8_t (&mac)[6], Message& type,
    Lease& lease) {
    const size_t ipSize = size > 0 ? (packet[0] & 0x0F) * 4U : 0;
    const size_t start = ipSize + UDP_SIZE + BOOTP_SIZE + sizeof(MAGIC);
    if (ipSize < IP_SIZE || size < start || packet[0] >> 4 != 4 || packet[9] != IPPROTO_UDP) {
        return false;
    }
    const uint8_t* udp = packet + ipSize;
    const uint8_t* bootp = udp + UDP_SIZE;
    if ((udp[0] << 8 | udp[1]) != SERVER_PORT || (udp[2] << 8 | udp[3]) != CLIENT_PORT ||
        bootp[0] != 2 || memcmp(bootp + 4, &number, 4) != 0 || memcmp(bootp + 28, mac, 6) != 0 ||
        memcmp(bootp + BOOTP_SIZE, MAGIC, sizeof(MAGIC)) != 0) {
        return false;
    }
    Lease found;
    memcpy(&found.address, bootp + 16, 4);
    bool hasType = false;
    for (size_t at = start; at + 1 < size && packet[at] != END;) {
        if (packet[at] == 0) {
            at++;
            continue;
        }
        const uint8_t length = packet[at + 1];
        const uint8_t* value = packet + at + 2;
        if (at + 2 + length > size) {
            return false;
        }
        if (packet[at] == MESSAGE_TYPE && length == 1) {
            type = static_cast<Message>(value[0]);
            hasType = true;
        } else if (packet[at] == NETMASK && length == 4) {
            memcpy(&found.netmask, value, 4);
        } else if (packet[at] == ROUTER && length >= 4) {
            memcpy(&found.router, value, 4);
        } else if (packet[at] == SERVER_ID && length == 4) {
            memcpy(&found.server, value, 4);
        } else if (packet[at] == LEASE_TIME && length == 4) {
            memcpy(&found.seconds, value, 4);
            found.seconds = ntohl(found.seconds);
        } else if (packet[at] == NAME_SERVERS) {
            for (size_t i = 0; i + 4 <= length; i += 4) {
                in_addr server;
                memcpy(&server, value + i, 4);
                found.nameServers.push_back(server);
            }
        }
        at += 2U + length;
    }
    if (hasType) {
        lease = found;
    }
    return hasType;
}

namespace {
using Dhcp::Lease;
using Dhcp::Message;

// Sends the request up to 4 times, and waits for an answer of this type or a refusal.
Dhcp::Result exchange(
    int connection, const sockaddr_ll& everybody, const uint8_t (&mac)[6], const std::string& hostname,
    Message type, Message wanted, bool renew, Lease& lease) {
    uint32_t number;
    System::fillRandom(reinterpret_cast<uint8_t*>(&number), sizeof(number));
    const std::vector<uint8_t> packet = Dhcp::buildPacket(type, number, mac, hostname, lease, renew);
    for (const int waitMs : {1000, 2000, 2000, 3000}) {
        sendto(
            connection, packet.data(), packet.size(), 0, reinterpret_cast<const sockaddr*>(&everybody),
            sizeof(everybody));
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(waitMs);
        while (true) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  until - std::chrono::steady_clock::now())
                                  .count();
            pollfd wait = {connection, POLLIN, 0};
            if (left <= 0 || poll(&wait, 1, static_cast<int>(left)) <= 0) {
                break;
            }
            uint8_t answer[1600];
            const ssize_t size = recv(connection, answer, sizeof(answer), 0);
            Message received;
            Lease found;
            if (size <= 0 ||
                !Dhcp::parsePacket(answer, static_cast<size_t>(size), number, mac, received, found)) {
                continue;
            }
            if (received == Message::NAK) {
                return Dhcp::Result::REFUSED;
            }
            if (received == wanted) {
                lease = found;
                return Dhcp::Result::OK;
            }
        }
    }
    return Dhcp::Result::NO_ANSWER;
}
}  // namespace

Dhcp::Result Dhcp::request(
    const std::string& interface, const std::string& hostname, bool renew, Lease& lease) {
    // Below the system's UDP, which takes no packets before the interface has an address.
    const int connection = socket(AF_PACKET, SOCK_DGRAM | SOCK_CLOEXEC, htons(ETH_P_IP));
    ifreq query = {};
    strncpy(query.ifr_name, interface.c_str(), IFNAMSIZ - 1);
    sockaddr_ll everybody = {};
    everybody.sll_family = AF_PACKET;
    everybody.sll_protocol = htons(ETH_P_IP);
    everybody.sll_ifindex = static_cast<int>(if_nametoindex(interface.c_str()));
    everybody.sll_halen = 6;
    memset(everybody.sll_addr, 0xFF, 6);
    if (connection < 0 || ioctl(connection, SIOCGIFHWADDR, &query) != 0 ||
        bind(connection, reinterpret_cast<sockaddr*>(&everybody), sizeof(everybody)) != 0) {
        if (connection >= 0) {
            close(connection);
        }
        return Result::NO_ANSWER;
    }
    uint8_t mac[6];
    memcpy(mac, query.ifr_hwaddr.sa_data, 6);

    Result result = Result::OK;
    if (!renew) {
        result = exchange(
            connection, everybody, mac, hostname, Message::DISCOVER, Message::OFFER, false, lease);
    }
    if (result == Result::OK) {
        const in_addr server = lease.server;
        result =
            exchange(connection, everybody, mac, hostname, Message::REQUEST, Message::ACK, renew, lease);
        if (lease.server.s_addr == 0) {
            lease.server = server;
        }
    }
    close(connection);
    return result;
}
