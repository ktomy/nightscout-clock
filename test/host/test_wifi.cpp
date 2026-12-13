// Joining, keeping and leaving WiFi networks.
#include "App.h"
#include "Firmware.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"

using namespace Firmware;

namespace {
const char* SETTINGS = R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/"})";
bool isConnected() { return Wifi::isConnected(); }
}  // namespace

TEST(wifiJoinsTheSecondNetwork) {
    Host::internet.answer = [](const auto&) { return json("[]"); };
    save(
        R"({"data_source": "api", "additional_wifi_enable": true, "additional_wifi_type": "wpa_psk",
            "additional_ssid": "phone", "additional_wifi_password": "1234"})");
    Host::wifi.around = {{"phone", "1234"}};
    App::setup();
    CHECK_EQUAL(Host::wifi.count("join home"), 1);
    CHECK_EQUAL(Host::wifi.count("join phone"), 1);
    CHECK(!Host::wifi.setupNetwork);
    CHECK_CONTAINS(Host::get("/api/status").body, "\"isConnected\": true, \"hasInternet\": true");
}

TEST(wifiJoinsAnEnterpriseNetwork) {
    save(
        R"({"data_source": "api", "ssid": "", "additional_wifi_enable": true,
            "additional_wifi_type": "wpa_eap", "additional_ssid": "campus",
            "additional_wifi_username": "jane", "additional_wifi_password": "1234"})");
    Host::wifi.around = {{"campus", "1234", -60, 1, "jane"}};
    App::setup();
    CHECK_EQUAL(Host::wifi.count("join enterprise campus"), 1);
    CHECK(WifiManager.isConnected);
}

TEST(wifiUsesTheConfiguredAddressAndName) {
    start(
        R"({"data_source": "api", "custom_mac": "02:00:00:aa:bb:cc", "custom_hostname_enable": true,
            "custom_hostname": "bedroom"})");
    CHECK_EQUAL(Host::wifi.hostname, "bedroom");
    CHECK((Host::wifi.mac == std::vector<uint8_t>{2, 0, 0, 0xaa, 0xbb, 0xcc}));
}

TEST(wifiOpensTheSetupNetworkWhenItCannotJoin) {
    save(SETTINGS);
    Host::wifi.around.clear();
    App::setup();
    run(5000);
    CHECK(Host::wifi.setupNetwork);
    CHECK_EQUAL(Host::wifi.count("setup network nsclock"), 1);
    CHECK_EQUAL(WifiManager.myIP, "192.168.4.1");
    CHECK(Host::internet.calls.empty());
    CHECK_EQUAL(Host::post("/api/face/next", "").status, 503);
    CHECK_EQUAL(Host::post("/api/brightness", R"({"value": "red"})").status, 503);
    // The radio refuses to scan while it tries to join a network.
    const int disconnects = Host::wifi.count("disconnect");
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 202);
    CHECK_EQUAL(Host::wifi.count("disconnect"), disconnects + 1);
}

TEST(wifiOfTheSystemIsLeftAlone) {
    Host::internet.answer = [](const auto&) {
        return json("[" + nightscoutEntry(120, "Flat", 10) + "]");
    };
    save(R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/", "ssid": ""})");
    Host::wifi.managedBySystem = true;
    Host::wifi.around = {{"home", "secret", -80, 1}, {"home", "secret", -50, 2}};
    Wifi::join("home", "secret");
    Host::wifi.calls.clear();
    App::setup();
    CHECK_EQUAL(WifiManager.myIP, "192.168.1.50");
    run(3000);
    CHECK_EQUAL(newest(), "120 FLAT");

    // Neither many failed requests nor a lost network make the clock touch it.
    Host::internet.answer = [](const auto&) { return json("", -1); };
    run(15 * 60000, 100);
    Host::loseWifi();
    run(15 * 60000, 100);
    CHECK(Host::wifi.calls.empty());
    CHECK(!WifiManager.isInAPMode);
}

TEST(wifiOfTheSystemCanComeLater) {
    Host::internet.answer = [](const auto&) {
        return json("[" + nightscoutEntry(120, "Flat", 10) + "]");
    };
    save(R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/", "ssid": ""})");
    Host::wifi.managedBySystem = true;
    App::setup();
    run(120000);
    CHECK(!Host::wifi.setupNetwork);
    CHECK(!WifiManager.isConnected);
    CHECK_EQUAL(Host::get("/api/wifi/scan").status, 503);
    Host::wifi.around = {{"home", "secret"}};
    Wifi::join("home", "secret");
    run(5000);
    CHECK_EQUAL(WifiManager.myIP, "192.168.1.50");
    CHECK_EQUAL(newest(), "120 FLAT");
    CHECK_CONTAINS(Host::get("/api/status").body, "\"isConnected\": true, \"hasInternet\": true");
}

TEST(wifiIsAskedForAgainEvery30Seconds) {
    start(SETTINGS);
    run(3000);
    const auto network = Host::wifi.around;
    Host::wifi.around.clear();
    run(100000);
    const int retries = Host::wifi.count("reconnect");
    CHECK(retries >= 2 && retries <= 3);
    CHECK(!Host::wifi.setupNetwork);
    Host::wifi.around = network;
    CHECK(runUntil(35000, isConnected));
}

TEST(wifiMovesToAStrongerAccessPoint) {
    start(SETTINGS);
    Host::wifi.around = {{"home", "secret", -77, 1}, {"home", "secret", -59, 2}, {"other", "", -40, 3}};
    run(4 * 60000);
    CHECK_EQUAL(Host::wifi.count("scan"), 0);
    run(2 * 60000);
    CHECK_EQUAL(Host::wifi.count("scan"), 1);
    CHECK_EQUAL(Host::wifi.count("reconnect"), 1);
    CHECK_EQUAL(Wifi::rssi(), -59);
    run(10 * 60000);
    CHECK_EQUAL(Host::wifi.count("scan"), 1);
}

TEST(wifiStaysWhenNoAccessPointIsMuchStronger) {
    start(SETTINGS);
    Host::wifi.around = {{"home", "secret", -77, 1}, {"home", "secret", -69, 2}};
    run(6 * 60000);
    CHECK_EQUAL(Host::wifi.count("scan"), 1);
    CHECK_EQUAL(Host::wifi.count("reconnect"), 0);
}

TEST(wifiLostAndFoundAsksForDataAtOnce) {
    Host::internet.answer = [](const auto&) {
        return json("[" + nightscoutEntry(120, "Flat", 10) + "]");
    };
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(newest(), "120 FLAT");
    const auto network = Host::wifi.around;
    Host::wifi.around.clear();
    run(130000);
    const size_t calls = Host::internet.calls.size();
    Host::wifi.around = network;
    CHECK(runUntil(40000, isConnected));
    run(1500);
    CHECK_EQUAL(Host::internet.calls.size(), calls + 1);
}

TEST(wifiIsRestartedAfterManyFailedRequests) {
    Host::internet.answer = [](const auto&) {
        return json("[" + nightscoutEntry(120, "Flat", 10) + "]");
    };
    start(SETTINGS);
    run(3000);
    Host::internet.answer = [](const auto&) { return json("", -1); };
    const int joins = Host::wifi.count("join home");
    run(15 * 60000, 100);
    CHECK(Host::wifi.count("join home") > joins);
    CHECK(!Host::wifi.setupNetwork);
}

TEST(timeIsAskedForOnceADay) {
    Host::hostClock.timeServerAnswers = false;
    start(R"({"data_source": "api", "tz_libc": "EET-2EEST,M3.5.0/3,M10.5.0/4"})");
    run(20000);
    CHECK_EQUAL(ServerManager.getTimezonedTime().tm_year, 70);
    Host::hostClock.timeServerAnswers = true;
    run(20000);
    CHECK_EQUAL(ServerManager.getTimezonedTime().tm_hour, 12);
    const int syncs = Host::hostClock.timeSyncs;
    run(23 * 3600000, 10000);
    CHECK_EQUAL(Host::hostClock.timeSyncs, syncs);
    run(2 * 3600000, 10000);
    CHECK_EQUAL(Host::hostClock.timeSyncs, syncs + 1);
}
