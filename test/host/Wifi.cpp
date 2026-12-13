#include "platform/Wifi.h"

#include <algorithm>
#include <optional>

#include "Host.h"

namespace Host {
WifiState wifi;
}

using namespace Host;

namespace {
struct Target {
    std::string ssid;
    std::string username;
    std::string password;
};
std::optional<Target> target;
// Since when the adapter has been trying to join; the connection stands joinMs later.
uint64_t joiningSince = 0;
bool joining = false;
std::optional<AccessPoint> connectedTo;
bool scanning = false;
uint64_t scanStarted = 0;
bool scanResultsReady = false;

const AccessPoint* strongest(const Target& wanted) {
    const AccessPoint* best = nullptr;
    for (const AccessPoint& point : wifi.around) {
        if (point.ssid == wanted.ssid && point.password == wanted.password &&
            point.username == wanted.username && (best == nullptr || point.rssi > best->rssi)) {
            best = &point;
        }
    }
    return best;
}

void startJoining() {
    connectedTo.reset();
    joining = target.has_value();
    joiningSince = hostClock.ms;
}

void update() {
    if (scanning && hostClock.ms - scanStarted >= wifi.scanMs) {
        scanning = false;
        scanResultsReady = true;
    }
    if (connectedTo) {
        const auto still = std::find_if(wifi.around.begin(), wifi.around.end(), [](const auto& point) {
            return point.ssid == connectedTo->ssid && point.lastByte == connectedTo->lastByte;
        });
        if (still == wifi.around.end()) {
            connectedTo.reset();
        } else {
            connectedTo = *still;
        }
    }
    if (joining && hostClock.ms - joiningSince >= wifi.joinMs) {
        if (const AccessPoint* point = strongest(*target)) {
            connectedTo = *point;
            joining = false;
        }
    }
}

std::vector<Wifi::Network> networksAround() {
    std::vector<Wifi::Network> networks;
    for (const AccessPoint& point : wifi.around) {
        Wifi::Network network;
        network.ssid = point.ssid;
        network.bssid[5] = point.lastByte;
        network.rssi = point.rssi;
        network.open = point.password.empty();
        networks.push_back(network);
    }
    return networks;
}
}  // namespace

int WifiState::count(const std::string& call) const {
    return static_cast<int>(std::count(calls.begin(), calls.end(), call));
}

void Host::loseWifi() {
    connectedTo.reset();
    joining = false;
}

bool Wifi::isManagedBySystem() { return wifi.managedBySystem; }
void Wifi::setHostname(const std::string& hostname) { wifi.hostname = hostname; }
void Wifi::startStation() {
    wifi.calls.push_back("station");
    wifi.setupNetwork = false;
}
bool Wifi::setMacAddress(const uint8_t (&mac)[6]) {
    wifi.mac.assign(mac, mac + 6);
    return true;
}
void Wifi::join(const std::string& ssid, const std::string& password) {
    wifi.calls.push_back("join " + ssid);
    target = Target{ssid, "", password};
    startJoining();
}
void Wifi::joinEnterprise(
    const std::string& ssid, const std::string& username, const std::string& password) {
    wifi.calls.push_back("join enterprise " + ssid);
    target = Target{ssid, username, password};
    startJoining();
}
void Wifi::keepConnected() { wifi.calls.push_back("keep"); }
void Wifi::joinLast() {
    wifi.calls.push_back("join last");
    startJoining();
}
void Wifi::reconnect() {
    wifi.calls.push_back("reconnect");
    startJoining();
}
void Wifi::disconnect() {
    wifi.calls.push_back("disconnect");
    connectedTo.reset();
    joining = false;
}
bool Wifi::isConnected() {
    update();
    return connectedTo.has_value();
}
std::string Wifi::localAddress() { return isConnected() ? "192.168.1.50" : "0.0.0.0"; }
int Wifi::rssi() { return isConnected() ? connectedTo->rssi : 0; }
std::string Wifi::ssid() { return isConnected() ? connectedTo->ssid : ""; }
void Wifi::bssid(uint8_t (&bssid)[6]) {
    std::fill(std::begin(bssid), std::end(bssid), static_cast<uint8_t>(0));
    bssid[5] = isConnected() ? connectedTo->lastByte : 0;
}

void Wifi::startSetupNetwork(
    const std::string& ssid, const std::string&, const std::string&, const std::string&) {
    wifi.calls.push_back("setup network " + ssid);
    wifi.setupNetwork = true;
}
void Wifi::stopSetupNetwork() { wifi.calls.push_back("stop setup network"); }
void Wifi::serveSetupNetwork() {}

bool Wifi::startScan() {
    wifi.calls.push_back("scan");
    if (wifi.scanFails) {
        return false;
    }
    scanning = true;
    scanResultsReady = false;
    scanStarted = hostClock.ms;
    return true;
}
Wifi::ScanState Wifi::scanState() {
    update();
    return scanning ? ScanState::RUNNING : scanResultsReady ? ScanState::DONE : ScanState::NONE;
}
std::vector<Wifi::Network> Wifi::scanResults() { return networksAround(); }
void Wifi::clearScanResults() { scanResultsReady = false; }
std::vector<Wifi::Network> Wifi::scanNow() {
    disconnect();
    advance(wifi.scanMs);
    return networksAround();
}

static bool internetChecked = false;
void Wifi::startInternetCheck() { internetChecked = true; }
bool Wifi::hasInternet() { return internetChecked && wifi.internet && isConnected(); }
