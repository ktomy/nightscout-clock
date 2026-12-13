#include "platform/Wifi.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include <cstring>

#include "globals.h"

// The WiFi driver copies every frame it receives into a buffer of about 2.3 KB, whatever the
// frame's size, and holds it until the network stack has taken the frame. Frames often come in
// bursts, such as the broadcast and multicast frames the access point sends together after a
// beacon: 10 to 17 frames within a few milliseconds. The Arduino core lets the driver hold 32, up to
// 74 KB, and a burst during a TLS handshake, which needs about 45 KB, used up the memory. With 12,
// a burst takes at most 28 KB; the driver drops the frames beyond that, and TCP sends lost data
// again.
static constexpr int WIFI_DYNAMIC_RX_BUFFERS = 12;
// Each frame sent takes a buffer of about 1.6 KB until it is out. Serving the web UI fills them
// quickly, and the Arduino core allows 32, up to 52 KB. When they are all in use, TCP sends again
// a little later.
static constexpr int WIFI_DYNAMIC_TX_BUFFERS = 12;

extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);

// WiFi.mode() initializes the driver with fixed buffer numbers, so -Wl,--wrap=esp_wifi_init in
// platformio.ini sends its call here.
extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
    wifi_init_config_t limited = *config;
    limited.dynamic_rx_buf_num = WIFI_DYNAMIC_RX_BUFFERS;
    limited.dynamic_tx_buf_num = WIFI_DYNAMIC_TX_BUFFERS;
    return __real_esp_wifi_init(&limited);
}

namespace {
DNSServer dnsServer;

std::vector<Wifi::Network> readScanResults(int count) {
    std::vector<Wifi::Network> networks;
    for (int i = 0; i < count; i++) {
        Wifi::Network network;
        network.ssid = WiFi.SSID(i).c_str();
        memcpy(network.bssid, WiFi.BSSID(i), sizeof(network.bssid));
        network.rssi = WiFi.RSSI(i);
        network.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        networks.push_back(network);
    }
    return networks;
}
}  // namespace

bool Wifi::isManagedBySystem() { return false; }

void Wifi::setHostname(const std::string& hostname) { WiFi.setHostname(hostname.c_str()); }

void Wifi::startStation() {
    WiFi.mode(WIFI_STA);
    // A network can have several access points with the same name. By default the WiFi library joins
    // the first one it finds, which after an outage was a distant one (-80 dBm instead of -60). This
    // scans all channels first and joins the strongest; reconnects use the same setting.
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
}

bool Wifi::setMacAddress(const uint8_t (&mac)[6]) {
    return esp_wifi_set_mac(WIFI_IF_STA, mac) == ESP_OK;
}

void Wifi::join(const std::string& ssid, const std::string& password) {
    if (password.empty()) {
        WiFi.begin(ssid.c_str());
    } else {
        WiFi.begin(ssid.c_str(), password.c_str());
    }
}

void Wifi::joinEnterprise(
    const std::string& ssid, const std::string& username, const std::string& password) {
    WiFi.begin(ssid.c_str(), WPA2_AUTH_PEAP, username.c_str(), username.c_str(), password.c_str());
}

void Wifi::keepConnected() {
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);
}

void Wifi::joinLast() { WiFi.begin(); }

void Wifi::reconnect() { WiFi.reconnect(); }

void Wifi::disconnect() { WiFi.disconnect(); }

bool Wifi::isConnected() { return WiFi.status() == WL_CONNECTED; }

std::string Wifi::localAddress() { return WiFi.localIP().toString().c_str(); }

int Wifi::rssi() { return WiFi.RSSI(); }

std::string Wifi::ssid() { return WiFi.SSID().c_str(); }

void Wifi::bssid(uint8_t (&bssid)[6]) { memcpy(bssid, WiFi.BSSID(), sizeof(bssid)); }

void Wifi::startSetupNetwork(
    const std::string& ssid, const std::string& password, const std::string& address,
    const std::string& netmask) {
    IPAddress ip, mask;
    ip.fromString(address.c_str());
    mask.fromString(netmask.c_str());

    WiFi.mode(WIFI_AP_STA);
    WiFi.persistent(false);
    WiFi.softAPConfig(ip, ip, mask);
    WiFi.softAP(ssid.c_str(), password.c_str());
    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(53, "*", WiFi.softAPIP());
}

void Wifi::stopSetupNetwork() { dnsServer.stop(); }

void Wifi::serveSetupNetwork() { dnsServer.processNextRequest(); }

bool Wifi::startScan() { return WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING; }

Wifi::ScanState Wifi::scanState() {
    const int16_t count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) {
        return ScanState::RUNNING;
    }
    return count < 0 ? ScanState::NONE : ScanState::DONE;
}

std::vector<Wifi::Network> Wifi::scanResults() { return readScanResults(WiFi.scanComplete()); }

void Wifi::clearScanResults() { WiFi.scanDelete(); }

std::vector<Wifi::Network> Wifi::scanNow() {
    // Scanning needs the station interface; keep the setup access point up if it is running.
    const wifi_mode_t previousMode = WiFi.getMode();
    WiFi.mode(previousMode == WIFI_AP || previousMode == WIFI_AP_STA ? WIFI_AP_STA : WIFI_STA);
    WiFi.disconnect();
    const std::vector<Network> networks = readScanResults(WiFi.scanNetworks());
    WiFi.mode(previousMode);
    return networks;
}

static bool canReachInternet() {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    if (WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA) {
        return false;
    }

    WiFiClient client;
    const char* host = "www.google.com";
    const uint16_t port = 80;
    if (!client.connect(host, port, 2000)) {
        DEBUG_PRINTLN("Internet not reachable (connect failed)");
        client.stop();
        return false;
    }

    // Send a simple HTTP GET request
    client.print("GET /generate_204 HTTP/1.1\r\nHost: www.google.com\r\nConnection: close\r\n\r\n");

    unsigned long start = millis();
    while (client.connected() && !client.available() && millis() - start < 2000) {
        delay(10);
    }

    if (!client.available()) {
        DEBUG_PRINTLN("Internet not reachable (no response)");
        client.stop();
        return false;
    }

    // Optionally, check for HTTP/1.1 204 No Content response
    String line = client.readStringUntil('\n');
    if (line.indexOf("204") > 0 || line.indexOf("200") > 0) {
        // DEBUG_PRINTLN("Internet reachable");
        client.stop();
        return true;
    }

    DEBUG_PRINTLN("Internet not reachable (bad response)");
    client.stop();
    return false;
}

// The internet probe can block for about 19 s on a failing network: up to 15 s for the DNS lookup,
// then 2 s each to connect and to wait for the answer. It runs in its own task, because the task
// watchdog aborts the async web server task after 5 s, and the main loop drives the display and
// the alarms. /api/status only reads the result and asks for a new one when it is more than a
// minute old, so the clock probes only while the settings page is open, and once after connecting.
static volatile bool cachedInternetReachable = false;
static volatile unsigned long lastInternetCheckMs = 0;
static TaskHandle_t internetProbeTask = nullptr;

static void internetProbeLoop(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        // Stamped before the probe, so status requests during it do not ask for another one.
        lastInternetCheckMs = millis();
        cachedInternetReachable = canReachInternet();
#ifdef DEBUG_MEMORY
        DEBUG_PRINTF(
            "[mem] internet probe: %s, stack never used %u",
            cachedInternetReachable ? "reachable" : "unreachable", uxTaskGetStackHighWaterMark(NULL));
#endif
    }
}

void Wifi::startInternetCheck() {
    // Created once, while memory is not yet fragmented, and woken only when a probe is needed.
    if (internetProbeTask == nullptr) {
        xTaskCreate(internetProbeLoop, "internet_probe", 4096, nullptr, 1, &internetProbeTask);
    }
    if (internetProbeTask != nullptr) {
        xTaskNotifyGive(internetProbeTask);
    }
}

bool Wifi::hasInternet() {
    if (internetProbeTask != nullptr && millis() - lastInternetCheckMs > 60000) {
        xTaskNotifyGive(internetProbeTask);
    }
    return cachedInternetReachable;
}
