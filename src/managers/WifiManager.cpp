#include "managers/WifiManager.h"

#include <algorithm>
#include <cstring>

#include "globals.h"
#include "managers/SettingsManager.h"
#include "platform/System.h"

// The getter for the instantiated singleton instance
WifiManager_& WifiManager_::getInstance() {
    static WifiManager_ instance;
    return instance;
}

// Initialize the global shared instance
WifiManager_& WifiManager = WifiManager.getInstance();

namespace {
// Scan results older than this are discarded instead of being returned to the page
constexpr uint32_t SCAN_RESULTS_TTL_MS = 30 * 1000;

bool waitUntilConnected() {
    const uint32_t startTime = System::millis();
    while (!Wifi::isConnected()) {
        System::delay(300);
        if (System::millis() - startTime > WIFI_CONNECT_TIMEOUT) {
            return Wifi::isConnected();
        }
    }
    return true;
}

bool tryConnectToWiFi(
    const std::string& wifi_type, const std::string& ssid, const std::string& username,
    const std::string& password) {
    if (ssid == "") {
        DEBUG_PRINTLN("SSID is empty, cannot connect to WiFi");
        return false;
    }

    Wifi::startStation();

    // Apply a custom MAC address if one is configured (stored like any other setting).
    const std::string& customMac = SettingsManager.settings.custom_mac;
    uint8_t mac[6];
    if (customMac.length() > 0 && SettingsManager.parseCustomMac(customMac, mac)) {
        if (Wifi::setMacAddress(mac)) {
            DEBUG_PRINTF("Successfully spoofed MAC: %s\n", customMac.c_str());
        } else {
            DEBUG_PRINTLN("Failed to set MAC");
        }
    }

    DEBUG_PRINTF("Connecting to %s (%s)\n", ssid.c_str(), wifi_type.c_str());

    if (wifi_type == "wpa_eap") {
        Wifi::joinEnterprise(ssid, username, password);
    } else {
        Wifi::join(ssid, password);
    }

    return waitUntilConnected();
}
}  // namespace

void WifiManager_::setup() {
    const std::string hostname = getHostname();
    if (Wifi::isManagedBySystem()) {
        waitUntilConnected();
        followSystem();
        return;
    }
    Wifi::setHostname(hostname);

    myIP = join(true);
    DEBUG_PRINTF("My IP: %s", myIP.c_str());

    isConnected = !isInAPMode;
    if (isConnected) {
        Wifi::startInternetCheck();
    }
}

// The system can join a network at any time, and move to another one.
void WifiManager_::followSystem() {
    if (!Wifi::isConnected()) {
        return;
    }
    myIP = Wifi::localAddress();
    if (!isConnected) {
        isConnected = true;
        Wifi::startInternetCheck();
    }
}

void WifiManager_::stop() {
    if (Wifi::isManagedBySystem()) {
        return;
    }
    if (isInAPMode) {
        Wifi::stopSetupNetwork();
    }
    Wifi::disconnect();
}

void WifiManager_::tick() {
    if (Wifi::isManagedBySystem()) {
        followSystem();
    } else if (isInAPMode) {
        Wifi::serveSetupNetwork();
    } else {
        keepConnected();
    }
}

std::string WifiManager_::getHostname() {
    if (SettingsManager.settings.hostname != "") {
        return SettingsManager.settings.hostname;
    }

    std::string hostname = HOSTNAME_PREFIX;

    if (SettingsManager.settings.custom_hostname_enable) {
        hostname = SettingsManager.settings.custom_hostname;
    }

    SettingsManager.settings.hostname = hostname;

    DEBUG_PRINTF("Hostname: %s\n", hostname.c_str());

    return hostname;
}

std::string WifiManager_::join(bool allowAPMode) {
    isInAPMode = false;

    const auto& settings = SettingsManager.settings;
    bool connected = tryConnectToWiFi("wpa_psk", settings.ssid, "", settings.wifi_password);
    if (!connected && settings.additional_wifi_enable) {
        connected = tryConnectToWiFi(
            settings.additional_wifi_type, settings.additional_wifi_ssid,
            settings.additional_wifi_username, settings.additional_wifi_password);
    }

    if (connected) {
        Wifi::keepConnected();
        DEBUG_PRINTLN("Connected");
        failedAttempts = 0;  // Reset failed API call attempts counter
        return Wifi::localAddress();
    }

    if (!allowAPMode) {
        // The clock was connected before: stay a station and keep retrying instead of opening the
        // setup access point, which would stay up after the network comes back.
        DEBUG_PRINTLN("Failed to reconnect to WiFi, will keep retrying");
        Wifi::joinLast();
        return myIP;
    }

    DEBUG_PRINTLN("Failed to connect to WiFi, starting AP mode");

    Wifi::startSetupNetwork(getHostname(), AP_MODE_PASSWORD, AP_IP, AP_NETMASK);
    isInAPMode = true;
    Wifi::joinLast();
    return AP_IP;
}

// When we cannot get BG for some time, we want to reconnect to wifi. This only runs once the clock has
// connected since start-up, so it never falls back to the setup access point.
void WifiManager_::reconnect() {
    failedAttempts = 0;
    if (Wifi::isManagedBySystem()) {
        return;
    }
    DEBUG_PRINTLN("Reconnecting to WiFi...");
    Wifi::disconnect();
    System::delay(1000);
    myIP = join(false);
}

// The WiFi library reconnects by itself only after some disconnect reasons. When the access points
// were switched off and on, a connection attempt ended in a timeout (reason 39), and the clock stayed
// off the network for 9 minutes, until 10 failed data requests made it reconnect. So while it is not
// connected, this asks again every 30 seconds.
void WifiManager_::keepConnected() {
    if (Wifi::isConnected()) {
        lostMs = 0;
        roamIfWeak();
        return;
    }
    const uint32_t now = System::millis();
    if (lostMs == 0) {
        lostMs = now;
        retryMs = now;
        return;
    }
    if (now - retryMs < 30000 || Wifi::scanState() == Wifi::ScanState::RUNNING) {
        return;
    }
    retryMs = now;
    DEBUG_PRINTF("WiFi lost %lu s ago, reconnecting", static_cast<unsigned long>((now - lostMs) / 1000));
    Wifi::reconnect();
}

// The WiFi library does not roam: when the nearest access point was off for a while, the clock moved
// to a far one (-77 dBm instead of -59) and stayed there after the near one came back. So while the
// signal is weak, every 5 minutes this scans for the network's other access points in the background,
// and reconnects when one is 10 dB stronger; a connection joins the strongest.
void WifiManager_::roamIfWeak() {
    if (roamScanning) {
        const Wifi::ScanState state = Wifi::scanState();
        if (state == Wifi::ScanState::RUNNING) {
            return;
        }
        roamScanning = false;
        if (state == Wifi::ScanState::NONE || !Wifi::isConnected()) {
            return;
        }
        const std::string ssid = Wifi::ssid();
        uint8_t current[6];
        Wifi::bssid(current);
        const int rssi = Wifi::rssi();
        int best = -127;
        for (const Wifi::Network& network : Wifi::scanResults()) {
            if (network.ssid == ssid && memcmp(network.bssid, current, sizeof(current)) != 0) {
                best = std::max(best, network.rssi);
            }
        }
        // The settings page starts a new scan when it finds no results.
        Wifi::clearScanResults();
        if (best >= rssi + 10) {
            DEBUG_PRINTF(
                "WiFi signal %d dBm, another access point has %d dBm, reconnecting", rssi, best);
            Wifi::reconnect();
        }
        return;
    }
    const uint32_t now = System::millis();
    if (now - roamCheckMs < 5 * 60 * 1000) {
        return;
    }
    roamCheckMs = now;
    if (Wifi::rssi() >= -70 || Wifi::scanState() == Wifi::ScanState::RUNNING) {
        return;
    }
    roamScanning = Wifi::startScan();
}

WifiManager_::ScanAnswer WifiManager_::scanForNetworks(std::vector<Wifi::Network>& networks) {
    if (Wifi::isManagedBySystem()) {
        return ScanAnswer::FAILED;
    }
    const Wifi::ScanState state = Wifi::scanState();
    if (state == Wifi::ScanState::RUNNING) {
        return ScanAnswer::RUNNING;
    }
    // Old results belong to a scan whose page never collected them.
    if (state == Wifi::ScanState::NONE || System::millis() - scanStartedMs > SCAN_RESULTS_TTL_MS) {
        // In setup mode the station keeps retrying the saved network, and the radio refuses to
        // scan while it is connecting. The station is not needed until the restart after saving.
        if (isInAPMode) {
            Wifi::disconnect();
        }
        if (!Wifi::startScan()) {
            return ScanAnswer::FAILED;
        }
        scanStartedMs = System::millis();
        return ScanAnswer::RUNNING;
    }
    networks = Wifi::scanResults();
    Wifi::clearScanResults();
    return ScanAnswer::DONE;
}
