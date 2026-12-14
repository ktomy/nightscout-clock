#include "platform/System.h"

#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "globals.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/Processes.h"
#include "platform/tc002/Restart.h"
#include "platform/tc002/Slots.h"

namespace {
using Clock = std::chrono::steady_clock;

const Clock::time_point startTime = Clock::now();

std::atomic<void (*)()> restartCallback{nullptr};

constexpr int64_t SECONDS_1900_TO_1970 = 2208988800LL;
constexpr int SYNC_INTERVAL_S = 3600;
constexpr int RETRY_INTERVAL_S = 10;

std::mutex timeMutex;
std::condition_variable timeServerChanged;
std::string timeServer;

uint32_t readBigEndian(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) << 24 | static_cast<uint32_t>(bytes[1]) << 16 |
           static_cast<uint32_t>(bytes[2]) << 8 | bytes[3];
}

// Asks the server for the time once (RFC 4330) and sets the system's clock, which the TC002 loses with
// its power.
bool syncTime(const std::string& server) {
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* address = nullptr;
    if (getaddrinfo(server.c_str(), "123", &hints, &address) != 0) {
        return false;
    }
    const int connection = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    const timeval patience = {3, 0};
    setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    const bool connected = connect(connection, address->ai_addr, address->ai_addrlen) == 0;
    freeaddrinfo(address);

    uint8_t packet[48] = {0x23};  // Version 4, client.
    // The server returns this number, which tells its answer from a late one or a forged one.
    System::fillRandom(packet + 40, 8);
    uint8_t answer[48];
    const auto sent = Clock::now();
    const bool ok = connected && send(connection, packet, sizeof(packet), 0) == sizeof(packet) &&
                    recv(connection, answer, sizeof(answer), 0) == sizeof(answer) &&
                    memcmp(answer + 24, packet + 40, 8) == 0 && (answer[0] & 7) == 4 && answer[1] != 0;
    const auto underway = std::chrono::duration<double>(Clock::now() - sent).count();
    close(connection);
    if (!ok) {
        return false;
    }
    const uint32_t seconds = readBigEndian(answer + 40);
    // The 32 bits run over in 2036.
    const int64_t since1970 =
        static_cast<int64_t>(seconds) - SECONDS_1900_TO_1970 + (seconds < 0x80000000U ? 1LL << 32 : 0);
    const double now =
        static_cast<double>(since1970) + readBigEndian(answer + 44) / 4294967296.0 + underway / 2;
    timeval time;
    time.tv_sec = static_cast<time_t>(now);
    time.tv_usec = static_cast<suseconds_t>((now - static_cast<double>(time.tv_sec)) * 1e6);
    return settimeofday(&time, nullptr) == 0;
}

void keepTime() {
    while (true) {
        std::string server;
        {
            std::lock_guard<std::mutex> lock(timeMutex);
            server = timeServer;
        }
        const bool ok = syncTime(server);
        std::unique_lock<std::mutex> lock(timeMutex);
        timeServerChanged.wait_for(
            lock, std::chrono::seconds(ok ? SYNC_INTERVAL_S : RETRY_INTERVAL_S),
            [&server] { return timeServer != server; });
    }
}
}  // namespace

uint32_t System::millis() {
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - startTime).count());
}

uint64_t System::uptimeSeconds() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - startTime).count());
}

void System::delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

time_t System::now() { return time(nullptr); }

tm System::localTime(time_t time) {
    tm result;
    localtime_r(&time, &result);
    return result;
}

void System::setTimezone(const char* posixTimezone) {
    setenv("TZ", posixTimezone, 1);
    tzset();
}

void System::startTimeSync(const char* server) {
    std::lock_guard<std::mutex> lock(timeMutex);
    const bool first = timeServer.empty();
    timeServer = server;
    if (first) {
        std::thread(keepTime).detach();
    }
    timeServerChanged.notify_one();
}

void Restart::before(void (*callback)()) { restartCallback = callback; }

// Starts the firmware again, not the whole system, which would take half a minute. zkgui is the program
// the system starts for the clock's display, and it loads the launcher (Launcher.cpp), which may choose
// another firmware this time.
void System::restart() {
    if (void (*callback)() = restartCallback.exchange(nullptr)) {
        callback();
    }
    Files::write(Slots::RESTART_FILE, "");
    unsetenv("TZ");
    Processes::closeInheritedFiles();
    execl("/bin/zkgui", "/bin/zkgui", static_cast<char*>(nullptr));
    // The system starts zkgui again when it has ended.
    _exit(1);
}

const char* System::startReason() {
    const char* reason = getenv(Slots::REASON_VARIABLE);
    return reason != nullptr ? reason : "hand";
}

void System::fillRandom(uint8_t* data, size_t size) {
    FILE* random = fopen("/dev/urandom", "re");
    if (random == nullptr || fread(data, 1, size, random) != size) {
        abort();
    }
    fclose(random);
}
