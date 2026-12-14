#include "platform/Wifi.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>

#include "globals.h"
#include "platform/System.h"
#include "platform/tc002/Dhcp.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/Interfaces.h"
#include "platform/tc002/Processes.h"
#include "platform/tc002/Socket.h"
#include "platform/tc002/Supplicant.h"
#include "platform/tc002/SystemNetwork.h"

// The WiFi chip's driver, wpa_supplicant for joining networks, and hostapd and dnsmasq for the setup
// network are part of the clock's system. This starts them, tells them what to do, and gets the clock's
// address.
namespace {
constexpr const char* STATION = "wlan0";
constexpr const char* SETUP = "p2p0";  // The chip's second interface.
constexpr const char* POWER = "/sys/devices/soc0/soc/soc:netRF/state_wifi";
constexpr const char* DRIVERS[] = {
    "/lib/modules/4.9.84/aic8800_bsp.ko", "/lib/modules/4.9.84/aic8800_fdrv.ko"};
constexpr const char* SUPPLICANT_SOCKET = "/dev/socket/wlan0";
// What the clock was told to join, in memory, so that it stays there when only the firmware restarts.
constexpr const char* JOINED_FILE = "/tmp/nsclock-joined";

// Guards all of these. Nothing waits for the network while holding it, only for the adapter's start.
std::mutex mutex;
Supplicant supplicant;
std::string hostname;
std::vector<std::string> joinCommands;  // For the network that was joined last.
bool setupNetworkOpen = false;
bool associated = false;
uint32_t association = 0;  // Goes up with every network and access point that the station joins.
bool hasAddress = false;
Dhcp::Lease lease;
std::string currentSsid;
uint8_t currentBssid[6] = {};
int currentRssi = 0;
Wifi::ScanState scan = Wifi::ScanState::NONE;
uint32_t scanStartedMs = 0;
std::vector<Wifi::Network> scanned;

bool waitFor(uint32_t ms, const std::function<bool()>& condition) {
    const uint32_t start = System::millis();
    while (!condition()) {
        if (System::millis() - start > ms) {
            return false;
        }
        System::delay(100);
    }
    return true;
}

bool startAdapter() {
    if (!Interfaces::hasInterface(STATION)) {
        Files::tell(POWER, "on");
        for (const char* driver : DRIVERS) {
            Processes::run({"/sbin/insmod", driver});
        }
        if (!waitFor(10000, [] { return Interfaces::hasInterface(STATION); })) {
            DEBUG_PRINTLN("The WiFi adapter does not start");
            return false;
        }
    }
    return Interfaces::setUp(STATION, true);
}

// With the mutex held, like everything here that uses the supplicant.
bool startSupplicant() {
    if (supplicant.isConnected() && supplicant.ask("PING") == "PONG\n") {
        return true;
    }
    if (!startAdapter()) {
        return false;
    }
    if (supplicant.connect(SUPPLICANT_SOCKET)) {
        return true;
    }
    if (!Files::exists(SystemNetwork::CONFIG)) {
        Files::write(SystemNetwork::CONFIG, "ctrl_interface=/dev/socket/\nupdate_config=1\n");
    }
    // As a service of the system it keeps running when the firmware does not.
    Processes::setProperty("ctl.start", "wpa_supplicant");
    if (!waitFor(8000, [] { return supplicant.connect(SUPPLICANT_SOCKET); })) {
        DEBUG_PRINTLN("wpa_supplicant does not answer");
        return false;
    }
    return true;
}

void forgetAddress() {
    hasAddress = false;
    lease = {};
    Interfaces::setAddress(STATION, in_addr{}, in_addr{});
}

// Ends every connection and restarts the WiFi chip. It has one radio: while the station is in a network,
// even one that it is leaving, the setup network cannot open on another channel.
void switchAdapterOff() {
    supplicant.disconnect();
    Processes::setProperty("ctl.stop", "wpa_supplicant");
    waitFor(3000, [] { return !Processes::isRunning("wpa_supplicant"); });
    joinCommands.clear();
    unlink(JOINED_FILE);
    associated = false;
    if (Interfaces::hasInterface(STATION)) {
        forgetAddress();
        Processes::run({"/sbin/rmmod", "aic8800_fdrv"});
        Processes::run({"/sbin/rmmod", "aic8800_bsp"});
    }
    Files::tell(POWER, "off");
    System::delay(500);
}

void applyJoin() {
    supplicant.tell("DISCONNECT");
    supplicant.tell("REMOVE_NETWORK all");
    supplicant.ask("ADD_NETWORK");
    for (const std::string& command : joinCommands) {
        if (!supplicant.tell(command)) {
            // Without the value, which can be the password.
            DEBUG_PRINTF("wpa_supplicant refused %s", command.substr(0, command.find(' ', 14)).c_str());
        }
    }
    supplicant.tell("SELECT_NETWORK 0");
}

// A value in quotes, which end at the last one, so that it can have quotes itself.
std::string quoted(const std::string& text) { return "\"" + text + "\""; }

void joinWith(const std::string& ssid, const std::vector<std::string>& settings) {
    std::lock_guard<std::mutex> lock(mutex);
    joinCommands = {"SET_NETWORK 0 ssid " + Supplicant::hex(ssid), "SET_NETWORK 0 scan_ssid 1"};
    for (const std::string& setting : settings) {
        joinCommands.push_back("SET_NETWORK 0 " + setting);
    }
    std::string wanted;
    for (const std::string& command : joinCommands) {
        wanted += command + "\n";
    }
    associated = false;
    if (!startSupplicant()) {
        return;
    }
    std::string joined;
    if (Files::read(JOINED_FILE, joined) && joined == wanted &&
        Supplicant::field(supplicant.ask("STATUS"), "wpa_state") == "COMPLETED") {
        return;
    }
    forgetAddress();
    applyJoin();
    Files::write(JOINED_FILE, wanted);
}

// Asks wpa_supplicant how it is, with the mutex held.
void updateStation() {
    const std::string status = supplicant.ask("STATUS");
    if (status.empty()) {
        associated = false;
        if (!joinCommands.empty() && startSupplicant()) {
            applyJoin();
        }
        return;
    }
    uint8_t bssid[6] = {};
    const bool complete = Supplicant::field(status, "wpa_state") == "COMPLETED" &&
                          Supplicant::parseMac(Supplicant::field(status, "bssid"), bssid);
    if (complete && (!associated || memcmp(bssid, currentBssid, sizeof(bssid)) != 0)) {
        association++;
        memcpy(currentBssid, bssid, sizeof(bssid));
        currentSsid = Supplicant::field(status, "ssid");
    }
    associated = complete;

    static uint32_t rssiMs = 0;
    if (associated && (currentRssi == 0 || System::millis() - rssiMs > 5000)) {
        rssiMs = System::millis();
        currentRssi = atoi(Supplicant::field(supplicant.ask("SIGNAL_POLL"), "RSSI").c_str());
    } else if (!associated) {
        currentRssi = 0;
    }
}

void updateScan() {
    if (scan != Wifi::ScanState::RUNNING) {
        return;
    }
    const uint32_t age = System::millis() - scanStartedMs;
    const std::string state = Supplicant::field(supplicant.ask("STATUS"), "wpa_state");
    // The driver takes about 3 seconds for all channels. Meanwhile the state is SCANNING only when the
    // station is not in a network.
    if (age < 4000 || (state == "SCANNING" && age < 10000)) {
        return;
    }
    scanned = Supplicant::parseScanResults(supplicant.ask("SCAN_RESULTS"));
    scan = Wifi::ScanState::DONE;
}

void takeLease(const Dhcp::Lease& found) {
    lease = found;
    const bool ok = Interfaces::setAddress(STATION, lease.address, lease.netmask);
    if (lease.router.s_addr != 0) {
        Interfaces::setRouter(STATION, lease.router);
    }
    std::vector<in_addr> servers = lease.nameServers;
    if (servers.empty() && lease.router.s_addr != 0) {
        servers.push_back(lease.router);
    }
    Interfaces::setNameServers(servers);
    hasAddress = ok;
    DEBUG_PRINTF("Address %s for %u s", inet_ntoa(lease.address), lease.seconds);
}

// Keeps the station's state, its address and the scan up to date.
void keepStation() {
    uint32_t addressFor = 0;  // The association that the address belongs to.
    uint32_t leasedMs = 0;
    uint32_t askedMs = 0;
    while (true) {
        System::delay(300);
        Dhcp::Lease wanted;
        std::string name;
        uint32_t forAssociation;
        bool renew;
        {
            std::lock_guard<std::mutex> lock(mutex);
            updateStation();
            updateScan();
            if (!associated) {
                continue;
            }
            const uint32_t now = System::millis();
            const uint32_t heldS = (now - leasedMs) / 1000;
            renew = hasAddress && addressFor == association;
            // Half the lease is over, which is when to ask for more, or all of it.
            if (renew && (heldS < lease.seconds / 2 || now - askedMs < 60000)) {
                continue;
            }
            if (renew && heldS >= lease.seconds) {
                forgetAddress();
                renew = false;
            }
            askedMs = now;
            wanted = lease;
            name = hostname;
            forAssociation = association;
        }
        const Dhcp::Result result = Dhcp::request(STATION, name, renew, wanted);

        std::lock_guard<std::mutex> lock(mutex);
        if (association != forAssociation) {
            continue;
        }
        if (result == Dhcp::Result::OK) {
            addressFor = association;
            leasedMs = System::millis();
            takeLease(wanted);
        } else if (result == Dhcp::Result::REFUSED) {
            forgetAddress();
        } else if (!renew) {
            DEBUG_PRINTLN("The network gives the clock no address");
        }
    }
}

void startThread() {
    static std::once_flag once;
    std::call_once(once, [] { std::thread(keepStation).detach(); });
}

std::mutex internetMutex;
std::condition_variable internetCheckWanted;
bool checkWanted = false;
std::atomic<bool> internetReachable{false};
std::atomic<uint32_t> lastInternetCheckMs{0};

bool canReachInternet() {
    if (!Wifi::isConnected()) {
        return false;
    }
    const int connection = Socket::connect("www.google.com", 80, 2000);
    const std::string request =
        "GET /generate_204 HTTP/1.1\r\nHost: www.google.com\r\nConnection: close\r\n\r\n";
    char answer[13] = {};  // "HTTP/1.1 204"
    const bool answered = connection >= 0 &&
                          Socket::sendAll(connection, request.data(), request.size(), 2000) &&
                          Socket::receive(connection, answer, 12, 2000) == 12;
    if (connection >= 0) {
        close(connection);
    }
    return answered && (strstr(answer, "204") != nullptr || strstr(answer, "200") != nullptr);
}

void checkInternet() {
    while (true) {
        {
            std::unique_lock<std::mutex> lock(internetMutex);
            internetCheckWanted.wait(lock, [] { return checkWanted; });
            checkWanted = false;
        }
        internetReachable = canReachInternet();
    }
}
}  // namespace

bool Wifi::isManagedBySystem() { return false; }

void Wifi::setHostname(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex);
    hostname = name;
    sethostname(name.data(), name.size());
}

void Wifi::startStation() {
    stopSetupNetwork();
    {
        std::lock_guard<std::mutex> lock(mutex);
        startSupplicant();
    }
    startThread();
}

bool Wifi::setMacAddress(const uint8_t (&mac)[6]) {
    std::lock_guard<std::mutex> lock(mutex);
    return Interfaces::setMac(STATION, mac);
}

void Wifi::join(const std::string& ssid, const std::string& password) {
    if (password.empty()) {
        joinWith(ssid, {"key_mgmt NONE"});
        return;
    }
    // 64 hexadecimal digits are the key itself.
    const bool isKey = password.size() == 64 &&
                       password.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
    joinWith(ssid, {"key_mgmt WPA-PSK", "psk " + (isKey ? password : quoted(password))});
}

void Wifi::joinEnterprise(
    const std::string& ssid, const std::string& username, const std::string& password) {
    joinWith(
        ssid,
        {"key_mgmt WPA-EAP", "eap PEAP", "phase2 \"auth=MSCHAPV2\"", "identity " + quoted(username),
         "anonymous_identity " + quoted(username), "password " + quoted(password)});
}

// wpa_supplicant does this by itself.
void Wifi::keepConnected() {}

void Wifi::joinLast() {
    std::lock_guard<std::mutex> lock(mutex);
    // Not while the setup network is open, which it would take the radio from.
    if (!setupNetworkOpen) {
        supplicant.tell("RECONNECT");
    }
}

void Wifi::reconnect() {
    std::lock_guard<std::mutex> lock(mutex);
    supplicant.tell("REASSOCIATE");
}

void Wifi::disconnect() {
    std::lock_guard<std::mutex> lock(mutex);
    supplicant.tell("DISCONNECT");
    unlink(JOINED_FILE);
    associated = false;
}

bool Wifi::isConnected() {
    std::lock_guard<std::mutex> lock(mutex);
    return associated && hasAddress;
}

std::string Wifi::localAddress() {
    std::lock_guard<std::mutex> lock(mutex);
    return inet_ntoa(lease.address);
}

int Wifi::rssi() {
    std::lock_guard<std::mutex> lock(mutex);
    return currentRssi;
}

std::string Wifi::ssid() {
    std::lock_guard<std::mutex> lock(mutex);
    return currentSsid;
}

void Wifi::bssid(uint8_t (&bssid)[6]) {
    std::lock_guard<std::mutex> lock(mutex);
    memcpy(bssid, currentBssid, sizeof(bssid));
}

void Wifi::startSetupNetwork(
    const std::string& ssid, const std::string& password, const std::string& address,
    const std::string& netmask) {
    stopSetupNetwork();
    {
        std::lock_guard<std::mutex> lock(mutex);
        switchAdapterOff();
        if (!startAdapter()) {
            return;
        }
        setupNetworkOpen = true;
    }
    in_addr ip = {};
    in_addr mask = {};
    inet_aton(address.c_str(), &ip);
    inet_aton(netmask.c_str(), &mask);

    std::string config =
        std::string("interface=") + SETUP +
        "\ndriver=nl80211\nctrl_interface=/tmp/nsclock-hostapd\nssid2=" + Supplicant::hex(ssid) +
        "\nhw_mode=g\nchannel=6\nieee80211n=1\n";
    if (!password.empty()) {
        config += "wpa=2\nwpa_key_mgmt=WPA-PSK\nrsn_pairwise=CCMP\nwpa_passphrase=" + password + "\n";
    }
    constexpr const char* CONFIG = "/tmp/nsclock-hostapd.conf";
    Files::write(CONFIG, config);
    Processes::start({"/bin/hostapd", CONFIG}, "/tmp/nsclock-hostapd.log");
    System::delay(1000);
    Interfaces::setUp(SETUP, true);
    Interfaces::setAddress(SETUP, ip, mask);

    // Gives out the addresses from .100, and answers every host name with the clock's.
    const std::string network = address.substr(0, address.rfind('.') + 1);
    Files::write("/tmp/nsclock-dnsmasq.conf", "");
    Processes::start(
        {"/bin/dnsmasq", "--keep-in-foreground", "--conf-file=/tmp/nsclock-dnsmasq.conf",
         std::string("--interface=") + SETUP, "--except-interface=lo", "--bind-interfaces", "--no-hosts",
         "--no-resolv", "--user=root", "--address=/#/" + address, "--dhcp-authoritative",
         "--dhcp-range=" + network + "100," + network + "200,1h",
         "--dhcp-leasefile=/tmp/nsclock-dnsmasq.leases", "--pid-file=/tmp/nsclock-dnsmasq.pid"},
        "/tmp/nsclock-dnsmasq.log");
}

void Wifi::stopSetupNetwork() {
    Processes::endAll("hostapd");
    Processes::endAll("dnsmasq");
    std::lock_guard<std::mutex> lock(mutex);
    if (setupNetworkOpen) {
        Interfaces::setAddress(SETUP, in_addr{}, in_addr{});
    }
    setupNetworkOpen = false;
}

// dnsmasq does.
void Wifi::serveSetupNetwork() {}

bool Wifi::startScan() {
    std::lock_guard<std::mutex> lock(mutex);
    if (scan == ScanState::RUNNING) {
        return true;
    }
    // While the setup network is open, wpa_supplicant only looks for networks. It starts with those that
    // the system has saved, and must not join them.
    if (setupNetworkOpen && startSupplicant()) {
        supplicant.tell("REMOVE_NETWORK all");
        startThread();
    }
    const std::string answer = supplicant.ask("SCAN");
    // Busy means that a scan is running already, and its results are as good.
    if (answer != "OK\n" && answer != "FAIL-BUSY\n") {
        return false;
    }
    scanned.clear();
    scanStartedMs = System::millis();
    scan = ScanState::RUNNING;
    return true;
}

Wifi::ScanState Wifi::scanState() {
    std::lock_guard<std::mutex> lock(mutex);
    return scan;
}

std::vector<Wifi::Network> Wifi::scanResults() {
    std::lock_guard<std::mutex> lock(mutex);
    return scanned;
}

void Wifi::clearScanResults() {
    std::lock_guard<std::mutex> lock(mutex);
    scanned.clear();
    scan = ScanState::NONE;
}

std::vector<Wifi::Network> Wifi::scanNow() {
    if (!startScan()) {
        return {};
    }
    waitFor(12000, [] { return scanState() != ScanState::RUNNING; });
    const std::vector<Network> networks = scanResults();
    clearScanResults();
    return networks;
}

// In a thread of its own, as it can take seconds when the network fails.
void Wifi::startInternetCheck() {
    static std::once_flag once;
    std::call_once(once, [] { std::thread(checkInternet).detach(); });
    lastInternetCheckMs = System::millis();
    std::lock_guard<std::mutex> lock(internetMutex);
    checkWanted = true;
    internetCheckWanted.notify_one();
}

bool Wifi::hasInternet() {
    if (lastInternetCheckMs != 0 && System::millis() - lastInternetCheckMs > 60000) {
        startInternetCheck();
    }
    return internetReachable;
}
