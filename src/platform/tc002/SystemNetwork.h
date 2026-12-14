#ifndef TC002_SYSTEM_NETWORK_H
#define TC002_SYSTEM_NETWORK_H

#include <string>

// The network that Ulanzi's firmware was set up for, in the file it left for the system's WiFi program.
// NSClock only reads it, so that Ulanzi's firmware still finds it when it is installed again.
namespace SystemNetwork {
constexpr const char* CONFIG = "/data/misc/wifi/wpa_supplicant.conf";

// False when there is none.
bool read(std::string& ssid, std::string& password);
// The same, from the file's text.
bool parse(const std::string& config, std::string& ssid, std::string& password);
}  // namespace SystemNetwork

#endif
