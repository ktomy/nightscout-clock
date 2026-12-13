#ifndef PLATFORM_WIFI_H
#define PLATFORM_WIFI_H

#include <cstdint>
#include <string>
#include <vector>

// The WiFi adapter. When to connect, retry, or move to another access point is decided in
// WifiManager.
namespace Wifi {
struct Network {
    std::string ssid;  // empty for a hidden network
    uint8_t bssid[6] = {};
    int rssi = 0;  // dBm
    bool open = false;
};

// Whether the system the clock runs on chooses, joins and keeps the networks by itself. The clock then
// only asks whether it is connected, and for its address; it never joins or leaves a network, scans for
// another access point, or opens the setup network.
bool isManagedBySystem();

void setHostname(const std::string& hostname);
// Prepares for joining networks, and leaves setup mode. A network can have several access points with
// the same name: joining picks the strongest one, not the first one found.
void startStation();
// Replaces the station's own MAC address. Call between startStation() and join().
bool setMacAddress(const uint8_t (&mac)[6]);
// Start joining a network and return at once; isConnected() tells when it has worked. Without a
// password the network is an open one.
void join(const std::string& ssid, const std::string& password);
void joinEnterprise(const std::string& ssid, const std::string& username, const std::string& password);
// Once joined: reconnect by itself after a disconnect it can recover from.
void keepConnected();
// Keeps trying to join the last network in the background.
void joinLast();
void reconnect();
void disconnect();

bool isConnected();
std::string localAddress();
int rssi();
std::string ssid();
void bssid(uint8_t (&bssid)[6]);

// Opens the clock's own network for the setup, at `address`, with every host name leading to the
// clock. The station can keep trying to join its network meanwhile.
void startSetupNetwork(
    const std::string& ssid, const std::string& password, const std::string& address,
    const std::string& netmask);
void stopSetupNetwork();
// Answers the setup network's host name lookups; call from the main loop while it is open.
void serveSetupNetwork();

enum class ScanState { NONE, RUNNING, DONE };
// Starts looking for networks in the background; false when the adapter refuses.
bool startScan();
// DONE until the results are cleared, NONE also after a scan that failed.
ScanState scanState();
std::vector<Network> scanResults();
void clearScanResults();
// Looks for networks and waits for the result. Leaves the network the clock is in, or tries to join;
// the setup network stays open.
std::vector<Network> scanNow();

// Whether the internet can be reached, as last found out. Asking starts a new check in the background
// when the last one is more than a minute old. False until startInternetCheck() makes the first one.
void startInternetCheck();
bool hasInternet();
}  // namespace Wifi

#endif
