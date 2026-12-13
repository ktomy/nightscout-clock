#include <cstdio>
#include <string>
#include <vector>

#include "serial/ImprovPacket.h"

// Reads serial output the way the web installer does (_processInput in improv-wifi-serial-sdk): a
// packet counts only at the start of a line or right after another packet. Text that is not a packet is
// skipped up to the next newline, together with any packet in it.
static std::vector<std::vector<uint8_t>> readLikeInstaller(const std::vector<uint8_t>& serialOutput) {
    std::vector<std::vector<uint8_t>> packets;
    std::vector<uint8_t> line;
    bool skipLine = false;
    for (uint8_t byte : serialOutput) {
        bool inPacket = line.size() >= 9;
        if (byte == '\n' && !inPacket) {
            line.clear();
            skipLine = false;
            continue;
        }
        if (skipLine) {
            continue;
        }
        line.push_back(byte);
        if (line.size() == 9 && std::string(line.begin(), line.begin() + 6) != "IMPROV") {
            line.clear();
            skipLine = true;
        } else if (line.size() > 9 && line.size() == 9u + line[8] + 1u) {
            uint8_t checksum = 0;
            for (size_t i = 0; i + 1 < line.size(); i++) {
                checksum += line[i];
            }
            if (checksum == line.back()) {
                packets.push_back(line);
            }
            line.clear();
        }
    }
    return packets;
}

static int failures = 0;

static void expectPackets(const char* name, const std::string& textBefore) {
    const std::vector<uint8_t> provisioned = {4};
    const std::vector<uint8_t> result = {1, 3, 2, 'u', '\n'};  // Data can hold a newline byte

    std::vector<uint8_t> output(textBefore.begin(), textBefore.end());
    for (const auto& packet : {buildImprovPacket(1, 1, provisioned), buildImprovPacket(1, 4, result)}) {
        output.insert(output.end(), packet.begin(), packet.end());
    }

    auto packets = readLikeInstaller(output);
    bool ok = packets.size() == 2 && packets[0][7] == 1 && packets[0][9] == 4 && packets[1][7] == 4 &&
              std::vector<uint8_t>(packets[1].begin() + 9, packets[1].end() - 1) == result;
    if (!ok) {
        printf("%s: the installer did not get both packets (got %zu)\n", name, packets.size());
        failures++;
    }
}

int main() {
    expectPackets("nothing before the packets", "");
    expectPackets("a finished log line", "Connected\r\n");
    // Printed while the clock connects to Wi-Fi, without a newline when it succeeds
    expectPackets("a few progress dots", ".....");
    expectPackets("many progress dots", "....................");
    return failures == 0 ? 0 : 1;
}
