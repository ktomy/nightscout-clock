#ifndef HOST_H
#define HOST_H

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "platform/Buttons.h"
#include "platform/FirmwareSlots.h"
#include "platform/WebServer.h"
#include "platform/Wifi.h"
#include "utilities/Canvas.h"
#include "utilities/Rtttl.h"

// The platform the tests run the firmware on: a clock in memory. src/platform/*.h is how the firmware
// uses it, and this is how a test sets it up and looks at what the firmware did.
//
// Time stands still until something waits: System::delay(), showing a frame, a request, or advance().
namespace Host {
// Thrown in place of a restart. A test that expects one uses CHECK_RESTARTS.
struct Restarted {};

// 2026-01-15 10:42:00 UTC, a Thursday.
constexpr time_t START_TIME = 1768473720;

struct Clock {
    uint64_t ms = 0;
    // UTC in milliseconds; moves on with `ms` unless `frozen`. Unknown until the time server answers.
    bool known = false;
    bool frozen = false;
    uint64_t utcMs = START_TIME * 1000ULL;
    bool timeServerAnswers = true;
    int timeSyncs = 0;
};
extern Clock hostClock;
void advance(uint32_t ms);
// Does something in this many ms, also while the firmware is busy, as with a message that passes.
void later(uint32_t ms, std::function<void()> action);
// Sets the time the clock knows.
void setTime(time_t utc);

// What has been written to the console, and what is there to be read.
extern std::string consoleOutput;
extern std::deque<uint8_t> consoleInput;

struct Panel {
    Rgb frame[MATRIX_WIDTH * MATRIX_HEIGHT] = {};
    uint8_t brightness = 0;
    int shows = 0;
    // How long a frame takes to send, as on the Ulanzi TC001.
    uint32_t showMs = 8;
    Rgb at(int x, int y) const { return frame[y * MATRIX_WIDTH + x]; }
    int litPixels() const;
    // What the LEDs emit, RGB bytes row by row.
    std::vector<uint8_t> light() const;
    // One character per pixel: . for dark, and r g b y c m w for the closest color.
    std::string toText() const;
};
extern Panel panel;

extern bool buttonDown[3];
// Turned and not yet noticed by the firmware; clockwise is positive.
extern int knobSteps;

struct SensorValues {
    bool works = true;
    bool hasLight = true;
    uint8_t batteryPercent = 90;
    uint16_t light = 512;
    float temperature = 21.5f;
    float humidity = 40;
};
extern SensorValues sensors;

struct SpeakerState {
    std::vector<Melody> played;
    bool busy = false;
};
extern SpeakerState speaker;

// The storage. `saved` is the settings entry; empty means that nothing has been saved.
struct Storage {
    std::string saved;
    std::map<std::string, std::string> secrets;
    bool readFails = false;
    bool writeFails = false;
    int writes = 0;
    // Laid over data/config_initial.json, as the factory settings.
    std::string factoryChanges;
};
extern Storage storage;

struct AccessPoint {
    std::string ssid;
    std::string password;
    int rssi = -55;
    uint8_t lastByte = 1;       // of its BSSID
    std::string username = "";  // for an enterprise network
};
struct WifiState {
    std::vector<AccessPoint> around;
    uint32_t joinMs = 1200;
    uint32_t scanMs = 2500;
    bool scanFails = false;
    bool managedBySystem = false;
    bool internet = true;
    // What the firmware has asked for, in order, such as "join home".
    std::vector<std::string> calls;
    bool setupNetwork = false;
    std::string hostname;
    std::vector<uint8_t> mac;
    int count(const std::string& call) const;
};
extern WifiState wifi;
// The connection breaks without the firmware asking for it.
void loseWifi();

struct HttpCall {
    std::string method;
    std::string url;
    std::string body;
    std::map<std::string, std::string> headers;
    bool http10 = false;
    bool follow = false;
    bool keptConnection = false;
    std::string path() const;
};
struct HttpAnswer {
    int status = 200;  // negative: no answer
    std::string body;
    std::map<std::string, std::string> headers;
    bool outOfMemory = false;  // while the body is read
};
// The servers on the internet: answers each request; none set answers nothing (-1).
struct Internet {
    std::function<HttpAnswer(const HttpCall&)> answer;
    std::vector<HttpCall> calls;
    uint32_t requestMs = 300;
    int connectionsOpened = 0;
    int openConnections = 0;
};
extern Internet internet;

struct WebAnswer {
    int status = 0;
    std::string type;
    std::string body;
    std::map<std::string, std::string> headers;
};
// Sends a request to the clock's web server, as a browser would. A body without a content type is JSON.
WebAnswer web(
    HttpMethod method, const std::string& pathAndQuery, const std::string& body = "",
    std::map<std::string, std::string> headers = {});
WebAnswer get(const std::string& path, std::map<std::string, std::string> headers = {});
WebAnswer post(
    const std::string& path, const std::string& json, std::map<std::string, std::string> headers = {});
// Uploads a file in pieces. `sentSize` is what X-Update-Size says; -1 leaves the header out.
WebAnswer upload(
    const std::string& path, const std::string& file, long sentSize,
    const std::function<void()>& betweenPieces = nullptr);
bool webServerRuns();

struct Slots {
    FirmwareSlots::OtherFirmware other = FirmwareSlots::OtherFirmware::NONE;
    std::string otherImage;
    size_t size = 2031616;
    bool receiving = false;
    size_t expected = 0;
    std::string received;
    bool beginFails = false;
    bool writeFails = false;
    bool checkFails = false;
    bool selectFails = false;
    bool otherSelected = false;
    int confirmations = 0;
    // The time of a restart that restartAfter() has planned; 0 when there is none.
    uint64_t restartAt = 0;
};
extern Slots slots;
}  // namespace Host

#endif
