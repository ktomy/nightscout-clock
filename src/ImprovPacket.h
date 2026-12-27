#ifndef IMPROV_PACKET_H
#define IMPROV_PACKET_H

#include <cstdint>
#include <vector>

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// Builds an Improv serial packet, "IMPROV", version, type, data length, data and checksum, on a new
// line. The web installer ignores a packet that follows other text on the same line, such as the dots
// printed while the clock connects to Wi-Fi, and everything after it up to the next newline.
inline std::vector<uint8_t> buildImprovPacket(
    uint8_t version, uint8_t type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> packet = {
        'I', 'M', 'P', 'R', 'O', 'V', version, type, static_cast<uint8_t>(data.size())};
    packet.insert(packet.end(), data.begin(), data.end());

    uint8_t checksum = 0;
    for (uint8_t byte : packet) {
        checksum += byte;
    }
    packet.push_back(checksum);
    packet.insert(packet.begin(), '\n');  // Not part of the packet, so not in the checksum
    return packet;
}

#endif
