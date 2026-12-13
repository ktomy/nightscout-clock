// Setting up the WiFi from the web installer, over USB.
#include "App.h"
#include "Firmware.h"
#include "globals.h"
#include "managers/ServerManager.h"
#include "managers/WifiManager.h"
#include "serial/ImprovPacket.h"
#include "serial/improv.h"

using namespace Firmware;

namespace {
std::string field(const std::string& text) {
    return std::string(1, static_cast<char>(text.size())) + text;
}

// Sends a command to the clock, and returns the packets it answers with, each as type and data.
std::vector<std::string> command(improv::Command command, const std::string& data, uint32_t ms = 1000) {
    const std::string rpc = std::string(1, static_cast<char>(command)) + field(data);
    for (const uint8_t byte :
         buildImprovPacket(1, improv::TYPE_RPC, std::vector<uint8_t>(rpc.begin(), rpc.end()))) {
        Host::consoleInput.push_back(byte);
    }
    const size_t start = Host::consoleOutput.size();
    run(ms);
    std::vector<std::string> packets;
    const std::string& output = Host::consoleOutput;
    for (size_t at = output.find("\nIMPROV", start); at != std::string::npos;
         at = output.find("\nIMPROV", at + 1)) {
        packets.push_back(
            output.substr(at + 8, 1) + output.substr(at + 10, static_cast<uint8_t>(output[at + 9])));
    }
    return packets;
}

std::string state(improv::State state) { return {improv::TYPE_CURRENT_STATE, static_cast<char>(state)}; }
std::string answer(improv::Command command, const std::string& fields) {
    return std::string{improv::TYPE_RPC_RESPONSE, static_cast<char>(command)} + field(fields);
}
}  // namespace

TEST(improvTellsWhatTheClockIs) {
    App::setup();
    const auto packets = command(improv::GET_DEVICE_INFO, "");
    CHECK_EQUAL(packets.size(), 1u);
    CHECK(
        packets.at(0) == answer(
                             improv::GET_DEVICE_INFO, field("Nightscout clock") + field(VERSION) +
                                                          field("Ulanzi TC001") + field("nsclock")));
}

TEST(improvTellsItsState) {
    App::setup();
    CHECK(command(improv::GET_CURRENT_STATE, "").at(0) == state(improv::STATE_AUTHORIZED));
}

TEST(improvTellsTheAddressOfAConnectedClock) {
    start(R"({"data_source": "api"})");
    const auto packets = command(improv::GET_CURRENT_STATE, "");
    CHECK_EQUAL(packets.size(), 2u);
    CHECK(packets.at(0) == state(improv::STATE_PROVISIONED));
    CHECK(packets.at(1) == answer(improv::GET_CURRENT_STATE, field("http://192.168.1.50")));
}

TEST(improvListsTheNetworks) {
    App::setup();
    Host::wifi.around = {{"home", "secret", -55, 1}, {"cafe", "", -80, 2}};
    const auto packets = command(improv::GET_WIFI_NETWORKS, "");
    CHECK_EQUAL(packets.size(), 3u);
    CHECK(
        packets.at(0) == answer(improv::GET_WIFI_NETWORKS, field("home") + field("-55") + field("YES")));
    CHECK(
        packets.at(1) == answer(improv::GET_WIFI_NETWORKS, field("cafe") + field("-80") + field("NO")));
    CHECK(packets.at(2) == answer(improv::GET_WIFI_NETWORKS, ""));
}

TEST(improvConnectsTheClock) {
    App::setup();
    run(1000);
    CHECK(WifiManager.isInAPMode);
    Host::wifi.around = {{"home", "secret"}};
    const auto packets = command(improv::WIFI_SETTINGS, field("home") + field("secret"), 10000);
    CHECK_EQUAL(packets.size(), 3u);
    CHECK(packets.at(0) == state(improv::STATE_PROVISIONING));
    CHECK(packets.at(1) == state(improv::STATE_PROVISIONED));
    CHECK(packets.at(2) == answer(improv::WIFI_SETTINGS, field("http://192.168.1.50")));
    CHECK_CONTAINS(Host::storage.saved, R"("ssid":"home")");
    CHECK(!WifiManager.isInAPMode);
    CHECK_EQUAL(Host::get("/").status, 200);
}

TEST(improvKeepsTheDataSourcesRoutes) {
    save(R"({"data_source": "api", "ssid": ""})");
    App::setup();
    CHECK_EQUAL(Host::post("/api/v1/entries", "{}").status, 400);
    command(improv::WIFI_SETTINGS, field("home") + field("secret"), 10000);
    CHECK(!WifiManager.isInAPMode);
    CHECK_EQUAL(Host::post("/api/v1/entries", "{}").status, 400);
}

TEST(improvSaysWhenItCannotConnect) {
    App::setup();
    const auto packets = command(improv::WIFI_SETTINGS, field("home") + field("wrong"), 20000);
    CHECK_EQUAL(packets.size(), 3u);
    CHECK(packets.at(1) == state(improv::STATE_STOPPED));
    CHECK((packets.at(2) == std::string{improv::TYPE_ERROR_STATE, improv::ERROR_UNABLE_TO_CONNECT}));
    CHECK(WifiManager.isInAPMode);
}

TEST(improvNeedsANetworkName) {
    App::setup();
    const auto packets = command(improv::WIFI_SETTINGS, field("") + field("secret"));
    CHECK((packets.at(0) == std::string{improv::TYPE_ERROR_STATE, improv::ERROR_INVALID_RPC}));
}

TEST(improvIgnoresOtherInput) {
    App::setup();
    for (const char c : std::string("AT+GMR\r\nIMPROX IMP")) {
        Host::consoleInput.push_back(static_cast<uint8_t>(c));
    }
    CHECK_EQUAL(command(improv::GET_DEVICE_INFO, "").size(), 1u);
}
