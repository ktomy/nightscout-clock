#ifndef BGSOURCE_H
#define BGSOURCE_H

#include <atomic>
#include <memory>

#include "enums.h"
#include "globals.h"
#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/HttpClient.h"
#include "platform/System.h"
#include "platform/WebServer.h"
#include "readings/DeviceValues.h"
#include "readings/GlucoseReadingBuffer.h"
#include "utilities/Common.h"

// 3 hours and a second, because readings are asked for from a second after this time.
constexpr int BG_BACKFILL_SECONDS = 3 * 60 * 60 + 1;

struct GlucoseReading {
public:
    int sgv;
    BG_TREND trend;
    unsigned long long epoch;

    int getSecondsAgo() const { return System::now() - epoch; }

    bool isEmpty() const { return sgv == 0 && trend == BG_TREND::NONE && epoch == 0; }

    string toString() const {
        return to_string(sgv) + "," + ::toString(trend) + "," + to_string(epoch) + "(" +
               to_string(getSecondsAgo()) + ")";
    }
};

// For sorting readings by their time.
inline bool isEarlier(GlucoseReading a, GlucoseReading b) { return a.epoch < b.epoch; }

// Three hours of one-minute readings are 181, plus room for readings that arrive a little early.
// The data source and the display each keep one, 3 KB each.
using GlucoseReadings = GlucoseReadingBuffer<GlucoseReading, 192>;

class BGSource {
public:
    virtual ~BGSource() = default;
    virtual void setup();
    // The source's own web routes, for each new web server.
    virtual void addRoutes(WebServer&) {}
    virtual void tick();
    // Stops the source for good before a firmware update: closes its connection and frees the HTTP
    // client. A source that holds more memory frees it in an override. The object itself
    // stays, so the web handlers a source added keep a valid `this`; they answer 503 from then on.
    virtual void end();
    // After running out of memory during tick(): gives up the request it was in, until the next poll.
    void abandonRequest();
    bool isStopped() { return stopped; }
    virtual bool hasNewData(unsigned long long epochToCompare);
    virtual const GlucoseReadings& getGlucoseData();
    // Empty unless the source fills them.
    DeviceValues getDeviceValues() { return deviceValues; }
    virtual string getStatus() { return status; }

protected:
    std::unique_ptr<HttpClient> client;
    // Read by the web server task, set by the main loop.
    std::atomic<bool> stopped{false};
    // For the web handlers a source adds: true, after answering 503, once the source is stopped.
    bool rejectIfStopped(WebRequest& request);
    unsigned long long lastCallAttemptEpoch = 0;
    // A request was due while the clock was off the network.
    bool wasOffline = false;
    bool firstConnectionSuccess = false;
    GlucoseReadings glucoseReadings;
    DeviceValues deviceValues;
    // Requests the readings newer than the newest in `readings` and adds them.
    virtual void updateReadings(GlucoseReadings& readings) = 0;
    BG_TREND parseDirection(string directionInput);
    void handleFailedAttempt();
    // For a request that failed before the first connection. A refused request (HTTP 4xx) is usually a
    // setting to correct, so its message stays until the clock restarts. Without an answer (a negative
    // code), for example when the clock started before the router was online after a power cut, or with
    // a server error (HTTP 5xx), the message passes once and the next poll tries again.
    void showConnectionError(string message, int responseCode);
    // With DEBUG_MEMORY, logs the WiFi signal and free memory around each request, so a log tells
    // a weak signal apart from memory too fragmented for the TLS handshake.
    void logNetworkAndMemoryStats(const char* stage, const char* request);
    // How often history that could not be read is requested again, once per poll. After that only a
    // new gap requests it.
    static constexpr int MAX_HISTORY_RETRIES = 5;
    string status = "not_initialized";
};

#endif  // BGSOURCE_H
