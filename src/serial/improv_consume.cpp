#include "serial/improv_consume.h"

#include <string>
#include <vector>

#include "globals.h"
#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "platform/Console.h"
#include "platform/System.h"
#include "platform/Wifi.h"
#include "serial/ImprovPacket.h"
#include "serial/improv.h"

// "IMPROV" + version + type + length + up to 255 data bytes + checksum
uint8_t x_buffer[9 + 255 + 1];
size_t x_position = 0;

static void send_packet(improv::ImprovSerialType type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> packet = buildImprovPacket(improv::IMPROV_SERIAL_VERSION, type, data);
    Console::write(reinterpret_cast<const char*>(packet.data()), packet.size());
}

void set_state(improv::State state) { send_packet(improv::TYPE_CURRENT_STATE, {state}); }

void send_response(std::vector<uint8_t>& response) { send_packet(improv::TYPE_RPC_RESPONSE, response); }

void set_error(improv::Error error) { send_packet(improv::TYPE_ERROR_STATE, {error}); }

void onErrorCallback(improv::Error err) {
    DisplayManager.showFatalError("ImprovWifi error: " + std::to_string(err));
}

void getAvailableWifiNetworks() {
    for (const Wifi::Network& network : Wifi::scanNow()) {
        std::vector<uint8_t> data = improv::build_rpc_response(
            improv::GET_WIFI_NETWORKS,
            std::vector<std::string>{
                network.ssid, std::to_string(network.rssi), network.open ? "NO" : "YES"},
            false);
        send_response(data);
        System::delay(1);
    }
    // final response
    std::vector<uint8_t> data =
        improv::build_rpc_response(improv::GET_WIFI_NETWORKS, std::vector<std::string>{}, false);
    send_response(data);
}

std::vector<std::string> getLocalUrl() {
    return {// URL where user can finish onboarding or use device
            // Recommended to use website hosted by device
            "http://" + WifiManager.myIP};
}

bool onCommandCallback(improv::ImprovCommand cmd) {
    switch (cmd.command) {
        case improv::Command::GET_CURRENT_STATE: {
            if (Wifi::isConnected() && !WifiManager.isInAPMode) {
                set_state(improv::State::STATE_PROVISIONED);
                std::vector<uint8_t> data =
                    improv::build_rpc_response(improv::GET_CURRENT_STATE, getLocalUrl(), false);
                send_response(data);
            } else {
                set_state(improv::State::STATE_AUTHORIZED);
            }

            break;
        }

        case improv::Command::WIFI_SETTINGS: {
            if (cmd.ssid.length() == 0) {
                set_error(improv::Error::ERROR_INVALID_RPC);
                break;
            }

            set_state(improv::STATE_PROVISIONING);

            SettingsManager.settings.ssid = cmd.ssid;
            SettingsManager.settings.wifi_password = cmd.password;
            SettingsManager.saveSettingsToFile();

            ServerManager.stop();
            WifiManager.stop();

            WifiManager.setup();
            ServerManager.setup();

            if (!WifiManager.isInAPMode) {
                set_state(improv::STATE_PROVISIONED);
                std::vector<uint8_t> data =
                    improv::build_rpc_response(improv::WIFI_SETTINGS, getLocalUrl(), false);
                send_response(data);
            } else {
                set_state(improv::STATE_STOPPED);
                set_error(improv::Error::ERROR_UNABLE_TO_CONNECT);
            }

            break;
        }

        case improv::Command::GET_DEVICE_INFO: {
            std::vector<std::string> infos = {
                // Firmware name
                "Nightscout clock",
                // Firmware version
                VERSION,
                // Hardware chip/variant
                "Ulanzi TC001",
                // Device name
                SettingsManager.settings.hostname};
            std::vector<uint8_t> data =
                improv::build_rpc_response(improv::GET_DEVICE_INFO, infos, false);
            send_response(data);
            break;
        }

        case improv::Command::GET_WIFI_NETWORKS: {
            getAvailableWifiNetworks();
            break;
        }

        default: {
            set_error(improv::ERROR_UNKNOWN_RPC);
            return false;
        }
    }

    return true;
}

void checckForImprovWifiConnection() {
    // Take everything that has arrived: the main loop can be slow, and the installer only waits 1.5 s
    for (int next = Console::read(); next >= 0; next = Console::read()) {
        const uint8_t b = static_cast<uint8_t>(next);

        bool accepted =
            x_position < sizeof(x_buffer) &&
            parse_improv_serial_byte(x_position, b, x_buffer, onCommandCallback, onErrorCallback);
        // The checksum byte completes the packet; start over so the next packet's first byte is kept
        bool packetComplete = x_position > 8 && x_position == 9u + x_buffer[8];

        if (accepted && !packetComplete) {
            x_buffer[x_position++] = b;
        } else {
            x_position = 0;
        }
    }
}
