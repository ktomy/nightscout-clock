#include "platform/tc002/SystemNetwork.h"

#include <cstdlib>
#include <sstream>

#include "platform/tc002/Files.h"
#include "utilities/Common.h"

namespace {
// "text" in quotes, or the bytes as hexadecimal digits.
string valueOf(const string& written, bool keepDigits) {
    if (written.size() >= 2 && written.front() == '"' && written.back() == '"') {
        return written.substr(1, written.size() - 2);
    }
    if (keepDigits) {
        return written;
    }
    string bytes;
    for (size_t i = 0; i + 1 < written.size(); i += 2) {
        bytes += static_cast<char>(strtol(written.substr(i, 2).c_str(), nullptr, 16));
    }
    return bytes;
}
}  // namespace

bool SystemNetwork::parse(const string& config, string& ssid, string& password) {
    std::istringstream lines(config);
    string line;
    string foundSsid;
    string foundPassword;
    bool inNetwork = false;
    while (std::getline(lines, line)) {
        const size_t start = line.find_first_not_of(" \t");
        const size_t end = line.find_last_not_of(" \t\r");
        if (start == string::npos) {
            continue;
        }
        line = line.substr(start, end - start + 1);
        const size_t equals = line.find('=');
        if (line == "network={") {
            inNetwork = true;
        } else if (line == "}" && inNetwork) {
            // With several networks, the last one is the one added last.
            if (!foundSsid.empty()) {
                ssid = foundSsid;
                password = foundPassword;
            }
            inNetwork = false;
            foundPassword.clear();
        } else if (inNetwork && equals != string::npos) {
            const string name = line.substr(0, equals);
            const string value = line.substr(equals + 1);
            if (name == "ssid") {
                foundSsid = valueOf(value, false);
            } else if (name == "psk") {
                // 64 digits are the key made from the password, which joins the network as well.
                foundPassword = valueOf(value, true);
            }
        }
    }
    return !foundSsid.empty();
}

bool SystemNetwork::read(string& ssid, string& password) {
    string config;
    return Files::read(CONFIG, config) && parse(config, ssid, password);
}
