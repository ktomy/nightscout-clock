#ifndef TC002_SUPPLICANT_H
#define TC002_SUPPLICANT_H

#include <string>
#include <vector>

#include "platform/Wifi.h"

// wpa_supplicant, the system's program that joins WiFi networks, is told what to do with short texts
// over a socket. There can be one of these at a time.
class Supplicant {
public:
    Supplicant() = default;
    ~Supplicant() { disconnect(); }
    Supplicant(const Supplicant&) = delete;
    Supplicant& operator=(const Supplicant&) = delete;

    // `socketPath` is the program's. False when it does not answer.
    bool connect(const std::string& socketPath);
    void disconnect();
    bool isConnected() const { return connection >= 0; }

    // The answer, or an empty text when there is none.
    std::string ask(const std::string& command);
    // Whether the answer was OK.
    bool tell(const std::string& command) { return ask(command) == "OK\n"; }

    // The value after `name`= in an answer of such lines, or an empty text.
    static std::string field(const std::string& answer, const std::string& name);
    // The networks in the answer to SCAN_RESULTS.
    static std::vector<Wifi::Network> parseScanResults(const std::string& answer);
    static std::string hex(const std::string& bytes);
    static bool parseMac(const std::string& text, uint8_t (&mac)[6]);

private:
    int connection = -1;
};

#endif
