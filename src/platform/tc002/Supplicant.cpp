#include "platform/tc002/Supplicant.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

// The answers come here.
static constexpr const char* OWN_PATH = "/tmp/nsclock-wpa";

bool Supplicant::connect(const std::string& socketPath) {
    disconnect();
    connection = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    sockaddr_un own = {};
    own.sun_family = AF_UNIX;
    snprintf(own.sun_path, sizeof(own.sun_path), "%s", OWN_PATH);
    sockaddr_un other = own;
    snprintf(other.sun_path, sizeof(other.sun_path), "%s", socketPath.c_str());
    unlink(OWN_PATH);
    if (connection < 0 || bind(connection, reinterpret_cast<sockaddr*>(&own), sizeof(own)) != 0 ||
        ::connect(connection, reinterpret_cast<sockaddr*>(&other), sizeof(other)) != 0 ||
        ask("PING") != "PONG\n") {
        disconnect();
        return false;
    }
    return true;
}

void Supplicant::disconnect() {
    if (connection >= 0) {
        close(connection);
        unlink(OWN_PATH);
    }
    connection = -1;
}

std::string Supplicant::ask(const std::string& command) {
    char answer[8192];
    // What is left of an answer that came too late.
    while (connection >= 0 && recv(connection, answer, sizeof(answer), MSG_DONTWAIT) > 0) {
    }
    if (connection < 0 || send(connection, command.data(), command.size(), 0) < 0) {
        return "";
    }
    pollfd wait = {connection, POLLIN, 0};
    const ssize_t size = poll(&wait, 1, 5000) > 0 ? recv(connection, answer, sizeof(answer), 0) : 0;
    return size > 0 ? std::string(answer, static_cast<size_t>(size)) : "";
}

std::string Supplicant::field(const std::string& answer, const std::string& name) {
    std::istringstream lines(answer);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.compare(0, name.size(), name) == 0 && line[name.size()] == '=') {
            return line.substr(name.size() + 1);
        }
    }
    return "";
}

std::string Supplicant::hex(const std::string& bytes) {
    std::string text;
    for (const char byte : bytes) {
        char digits[3];
        snprintf(digits, sizeof(digits), "%02x", static_cast<unsigned char>(byte));
        text += digits;
    }
    return text;
}

bool Supplicant::parseMac(const std::string& text, uint8_t (&mac)[6]) {
    unsigned int bytes[6];
    if (sscanf(
            text.c_str(), "%x:%x:%x:%x:%x:%x", &bytes[0], &bytes[1], &bytes[2], &bytes[3], &bytes[4],
            &bytes[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        mac[i] = static_cast<uint8_t>(bytes[i]);
    }
    return true;
}

// The names come with \xNN for the bytes that are not ASCII, and a backslash before a quote or another
// backslash.
static std::string unescape(const std::string& text) {
    std::string bytes;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] != '\\' || i + 1 == text.size()) {
            bytes += text[i];
        } else if (text[i + 1] == 'x' && i + 3 < text.size()) {
            bytes += static_cast<char>(strtol(text.substr(i + 2, 2).c_str(), nullptr, 16));
            i += 3;
        } else {
            i++;
            bytes += text[i] == 'n' ? '\n' : text[i] == 't' ? '\t' : text[i] == 'r' ? '\r' : text[i];
        }
    }
    return bytes;
}

// bssid / frequency / signal level / flags / ssid
std::vector<Wifi::Network> Supplicant::parseScanResults(const std::string& answer) {
    std::vector<Wifi::Network> networks;
    std::istringstream lines(answer);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream columns(line);
        std::string bssid, frequency, signal, flags, ssid;
        std::getline(columns, bssid, '\t');
        std::getline(columns, frequency, '\t');
        std::getline(columns, signal, '\t');
        std::getline(columns, flags, '\t');
        std::getline(columns, ssid);
        Wifi::Network network;
        if (!parseMac(bssid, network.bssid)) {
            continue;  // The heading.
        }
        network.ssid = unescape(ssid);
        if (network.ssid.find_first_not_of('\0') == std::string::npos) {
            network.ssid.clear();
        }
        network.rssi = atoi(signal.c_str());
        network.open = flags.find("WPA") == std::string::npos && flags.find("WEP") == std::string::npos;
        networks.push_back(network);
    }
    return networks;
}
