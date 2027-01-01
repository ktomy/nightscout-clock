#include "platform/Sensors.h"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <mutex>
#include <thread>

#include "utilities/Common.h"

// A microcontroller beside the main processor looks after the battery. It answers requests over a serial
// line. A message is FF 55, the command, the number of bytes that follow, these bytes, and the sum of
// all that, high byte first.
static const uint8_t BATTERY = 0x03;
static const size_t HEADER_SIZE = 4;
static const int INTERVAL_MS = 30000;

static std::mutex mutex;
static bool hasBattery = false;
static uint8_t batteryPercent = 0;
static uint16_t batteryRaw = 0;

static uint16_t sum(const uint8_t* data, size_t size) {
    uint16_t total = 0;
    for (size_t i = 0; i < size; i++) {
        total += data[i];
    }
    return total;
}

static void take(uint8_t command, const uint8_t* payload, size_t size) {
    if (command != BATTERY || size < 1) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex);
    hasBattery = true;
    batteryPercent = payload[0] > 100 ? 100 : payload[0];
    batteryRaw = size >= 3 ? static_cast<uint16_t>(payload[1] << 8 | payload[2]) : 0;
}

// Takes the complete messages from what has arrived, and leaves the rest.
static void takeMessages(vector<uint8_t>& bytes) {
    size_t at = 0;
    while (bytes.size() - at >= HEADER_SIZE + 2) {
        if (bytes[at] != 0xFF || bytes[at + 1] != 0x55) {
            at++;
            continue;
        }
        size_t size = HEADER_SIZE + bytes[at + 3];
        if (bytes.size() - at < size + 2) {
            break;
        }
        uint16_t expected = static_cast<uint16_t>(bytes[at + size] << 8 | bytes[at + size + 1]);
        if (sum(&bytes[at], size) != expected) {
            at++;
            continue;
        }
        take(bytes[at + 2], &bytes[at + HEADER_SIZE], size - HEADER_SIZE);
        at += size + 2;
    }
    bytes.erase(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
}

static void watchBattery(int port) {
    vector<uint8_t> received;
    while (true) {
        uint8_t request[HEADER_SIZE + 2] = {0xFF, 0x55, BATTERY, 0};
        uint16_t check = sum(request, HEADER_SIZE);
        request[HEADER_SIZE] = static_cast<uint8_t>(check >> 8);
        request[HEADER_SIZE + 1] = static_cast<uint8_t>(check);
        if (write(port, request, sizeof(request)) != sizeof(request)) {
            return;
        }
        auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(INTERVAL_MS);
        while (std::chrono::steady_clock::now() < until) {
            pollfd wait = {port, POLLIN, 0};
            uint8_t piece[256];
            if (poll(&wait, 1, 1000) > 0) {
                ssize_t size = read(port, piece, sizeof(piece));
                if (size <= 0) {
                    return;
                }
                received.insert(received.end(), piece, piece + size);
                takeMessages(received);
            }
        }
    }
}

void Sensors::setup() {
    int port = open("/dev/ttyS1", O_RDWR | O_NOCTTY | O_CLOEXEC);
    termios settings;
    if (port < 0 || tcgetattr(port, &settings) != 0) {
        return;
    }
    cfmakeraw(&settings);
    settings.c_cflag = CS8 | CREAD | CLOCAL;
    cfsetspeed(&settings, B1500000);
    tcsetattr(port, TCSANOW, &settings);
    std::thread(watchBattery, port).detach();
}

bool Sensors::readBattery(uint8_t& percent, uint16_t& raw) {
    std::lock_guard<std::mutex> lock(mutex);
    if (hasBattery) {
        percent = batteryPercent;
        raw = batteryRaw;
    }
    return hasBattery;
}

bool Sensors::hasLightSensor() { return false; }
bool Sensors::readLight(uint16_t&) { return false; }
bool Sensors::readClimate(float&, float&) { return false; }
