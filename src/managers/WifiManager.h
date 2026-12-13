#ifndef WifiManager_h
#define WifiManager_h

#include <cstdint>
#include <string>
#include <vector>

#include "platform/Wifi.h"

// Keeps the clock on a WiFi network: joins the configured ones, opens the setup network when there is
// none to join, and reconnects. Where the system does that by itself (Wifi::isManagedBySystem), it only
// follows the system's connection.
class WifiManager_ {
private:
    WifiManager_() = default;
    uint32_t lostMs = 0;
    uint32_t retryMs = 0;
    uint32_t roamCheckMs = 0;
    bool roamScanning = false;
    uint32_t scanStartedMs = 0;

    // Returns the clock's address.
    std::string join(bool allowAPMode);
    void followSystem();
    void keepConnected();
    void roamIfWeak();
    std::string getHostname();

public:
    static WifiManager_& getInstance();
    void setup();
    void tick();
    void stop();
    void reconnect();

    // Whether the clock has joined a network since it started. It stays true while that network is lost:
    // Wifi::isConnected() tells whether the clock is on it now.
    bool isConnected = false;
    bool isInAPMode = false;
    std::string myIP = "0.0.0.0";
    // Failed requests for data since the last one that worked; the data sources count them, and
    // reconnect when there are too many.
    int failedAttempts = 0;

    enum class ScanAnswer { RUNNING, DONE, FAILED };
    // Nearby networks. A scan takes seconds, so the first call starts one in the background, and later
    // ones tell when it is done. The results are given once, so every scan starts fresh.
    ScanAnswer scanForNetworks(std::vector<Wifi::Network>& networks);
};

extern WifiManager_& WifiManager;

#endif
