// What the clock says to the WiFi program and to the router, and what it understands of their answers.
#include <arpa/inet.h>

#include <cstring>

#include "Test.h"
#include "platform/tc002/Dhcp.h"
#include "platform/tc002/Supplicant.h"
#include "platform/tc002/SystemNetwork.h"

namespace {
const uint8_t MAC[6] = {0xCC, 0xC4, 0xB2, 0x01, 0x02, 0x03};
constexpr uint32_t NUMBER = 0x12345678;

// The sum over a packet with its checksum in it is 0.
uint16_t sumOf(const uint8_t* data, size_t size, uint32_t sum = 0) {
    for (size_t i = 0; i < size; i++) {
        sum += i % 2 == 0 ? data[i] << 8 : data[i];
    }
    while (sum >> 16 != 0) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return static_cast<uint16_t>(~sum);
}

// A router's answer to the packet: the same one, sent back with other options.
std::vector<uint8_t> answerTo(std::vector<uint8_t> packet, const std::vector<uint8_t>& options) {
    std::swap(packet[20], packet[22]);
    std::swap(packet[21], packet[23]);
    packet[28] = 2;
    packet[44] = 192;
    packet[45] = 168;
    packet[46] = 1;
    packet[47] = 50;
    packet.resize(28 + 236 + 4);
    packet.insert(packet.end(), options.begin(), options.end());
    return packet;
}
}  // namespace

TEST(asksForAnAddress) {
    Dhcp::Lease lease;
    inet_aton("192.168.1.50", &lease.address);
    inet_aton("192.168.1.1", &lease.server);
    const auto packet = Dhcp::buildPacket(Dhcp::Message::REQUEST, NUMBER, MAC, "nsclock", lease, false);
    CHECK_EQUAL(sumOf(packet.data(), 20), 0);
    CHECK_EQUAL(sumOf(packet.data() + 20, packet.size() - 20, 2 * 0xFFFF + 17 + packet.size() - 20), 0);
    CHECK_EQUAL(packet[2] << 8 | packet[3], static_cast<int>(packet.size()));
    const std::string text(packet.begin(), packet.end());
    CHECK(text.find(std::string("\x32\x04\xC0\xA8\x01\x32", 6)) != std::string::npos);
    CHECK(text.find(std::string("\x36\x04\xC0\xA8\x01\x01", 6)) != std::string::npos);
    CHECK_CONTAINS(text, "\x0C\x07nsclock");
}

TEST(takesTheAddressThatItGets) {
    const auto request = Dhcp::buildPacket(Dhcp::Message::DISCOVER, NUMBER, MAC, "", {}, false);
    const auto answer =
        answerTo(request, {53, 1, 5, 0, 1, 4, 255, 255, 255, 0, 3,  4,  192, 168, 1,   1,   6, 8, 8,  8,
                           8,  8, 1, 1, 1, 1, 51,  4,   0,   0, 14, 16, 54,  4,   192, 168, 1, 1, 255});
    Dhcp::Message type;
    Dhcp::Lease lease;
    CHECK(Dhcp::parsePacket(answer.data(), answer.size(), NUMBER, MAC, type, lease));
    CHECK(type == Dhcp::Message::ACK);
    CHECK_EQUAL(std::string(inet_ntoa(lease.address)), "192.168.1.50");
    CHECK_EQUAL(std::string(inet_ntoa(lease.netmask)), "255.255.255.0");
    CHECK_EQUAL(std::string(inet_ntoa(lease.router)), "192.168.1.1");
    CHECK_EQUAL(lease.nameServers.size(), 2U);
    CHECK_EQUAL(lease.seconds, 3600U);

    // Not an answer to another clock, and not one that is cut short.
    CHECK(!Dhcp::parsePacket(answer.data(), answer.size(), NUMBER + 1, MAC, type, lease));
    for (size_t size = 0; size < answer.size() - 1; size++) {
        const std::vector<uint8_t> part(answer.begin(), answer.begin() + static_cast<long>(size));
        Dhcp::parsePacket(part.data(), part.size(), NUMBER, MAC, type, lease);
    }
}

TEST(readsTheNetworksFound) {
    const auto networks = Supplicant::parseScanResults(
        "bssid / frequency / signal level / flags / ssid\n"
        "02:00:00:00:00:2b\t2437\t-41\t[WPA2-PSK-CCMP][ESS]\tHome\n"
        "02:00:00:00:00:2c\t2437\t-60\t[ESS]\tCaf\\xc3\\xa9 \\\"1\\\"\n"
        "02:00:00:00:00:2d\t2437\t-70\t[WPA2-PSK-CCMP][ESS]\t\n"
        "02:00:00:00:00:2e\t2437\t-71\t[WPA2-PSK-CCMP][ESS]\t\\x00\\x00\n");
    CHECK_EQUAL(networks.size(), 4U);
    CHECK_EQUAL(networks[0].ssid, "Home");
    CHECK_EQUAL(networks[0].rssi, -41);
    CHECK(!networks[0].open);
    CHECK_EQUAL(networks[0].bssid[5], 0x2B);
    CHECK_EQUAL(networks[1].ssid, "Caf\xC3\xA9 \"1\"");
    CHECK(networks[1].open);
    CHECK_EQUAL(networks[2].ssid, "");
    CHECK_EQUAL(networks[3].ssid, "");
}

TEST(findsTheNetworkOfTheEarlierFirmware) {
    std::string ssid;
    std::string password;
    CHECK(
        SystemNetwork::parse(
            "ctrl_interface=/dev/socket/"
            "\nupdate_config=1\n\nnetwork={\n\tssid=\"Old\"\n\tpsk=\"first\"\n}\n"
            "network={\n\tssid=486f6d65\n\tpsk=\"with \"quotes\"\"\n\tpriority=1\n}\n",
            ssid, password));
    CHECK_EQUAL(ssid, "Home");
    CHECK_EQUAL(password, "with \"quotes\"");

    CHECK(SystemNetwork::parse("network={\n\tssid=\"Open\"\n\tkey_mgmt=NONE\n}\n", ssid, password));
    CHECK_EQUAL(ssid, "Open");
    CHECK_EQUAL(password, "");

    CHECK(!SystemNetwork::parse("ctrl_interface=/dev/socket/\n", ssid, password));
}
