#include "BGSource.h"

#include <esp_heap_caps.h>

#include "BGDisplayManager.h"
#include "ServerManager.h"
#include "TlsMemory.h"

unsigned long lastCallAttemptMills = 0;

void BGSource::setup() {
    client = new HTTPClient();
    wifiSecureClient = new WiFiClientSecure();
    wifiSecureClient->setInsecure();
    // The default handshake timeout is 120 s. A handshake that stalls blocks the main loop, so the
    // display, alarms and polling stop for that long; a normal one takes one or two seconds.
    wifiSecureClient->setHandshakeTimeout(15);
    // A response is read through Stream, which waits 1 s for each byte by default: the setTimeout of
    // WiFiClientSecure, which HTTPClient calls, sets only the connection's timeout. A pause of over a
    // second in a large response, seen a few times a day with CareLink, made the read fail.
    wifiSecureClient->Stream::setTimeout(5000);
    status = "initialized";
}

void BGSource::end() {
    stopped = true;
    // HTTPClient's destructor stops the connection it kept for reuse, so it goes first, while that
    // connection still exists.
    delete client;
    client = nullptr;
    if (wifiSecureClient != nullptr) {
        wifiSecureClient->stop();
        delete wifiSecureClient;
        wifiSecureClient = nullptr;
    }
    status = "stopped";
}

bool BGSource::rejectIfStopped(AsyncWebServerRequest* request) const {
    if (!stopped) {
        return false;
    }
    request->send(503, "application/json", "{\"status\": \"stopped\"}");
    return true;
}

void BGSource::handleFailedAttempt() {
    ServerManager.failedAttempts++;
    if (ServerManager.failedAttempts >= 10) {
        ServerManager.reconnectWifi();
    }
}

void BGSource::showConnectionError(const String& message, int responseCode) {
    // No answer, or an error on the server's side: the next poll can succeed without a restart.
    bool isTemporary = responseCode <= 0 || responseCode >= HTTP_CODE_INTERNAL_SERVER_ERROR;
    DisplayManager.showFatalError(message, !isTemporary);
    handleFailedAttempt();
}

void BGSource::logNetworkAndMemoryStats(const char* stage, const char* request) const {
#ifdef DEBUG_MEMORY
    // The memory malloc() can use; see the [mem] line in main.cpp.
    multi_heap_info_t heap;
    heap_caps_get_info(&heap, MALLOC_CAP_8BIT);
    DEBUG_PRINTF(
        "[net] %s %s: RSSI %d dBm, free heap %u, largest block %u, lowest free heap %u, free blocks "
        "%u; %s",
        stage, request, WiFi.RSSI(), heap.total_free_bytes, heap.largest_free_block,
        heap.minimum_free_bytes, heap.free_blocks, TlsMemory::stats().c_str());
#endif
}

void BGSource::tick() {
    unsigned long long currentTime = ServerManager.getUtcEpoch();
    bool online = WiFi.status() == WL_CONNECTED;
    if (online && wasOffline) {
        // Back on the network: ask now, rather than up to a minute later. The failures counted while
        // off it are over, and not every source resets them after a successful request.
        wasOffline = false;
        lastCallAttemptEpoch = 0;
        ServerManager.failedAttempts = 0;
        // A connection kept open from before is usually dead by now, and the request would fail on it.
        if (wifiSecureClient != nullptr) {
            wifiSecureClient->stop();
        }
        DEBUG_PRINTLN("Back on the network, requesting data now");
    }
    if (lastCallAttemptEpoch == 0 || currentTime > lastCallAttemptEpoch + 60) {
        if (!online) {
            // Off the network a request can only fail. It counts as a failed one, so after 10 the WiFi
            // is still restarted.
            DEBUG_PRINTLN("Off the network, the data request waits until the clock is back");
            wasOffline = true;
            lastCallAttemptEpoch = currentTime;
            handleFailedAttempt();
            return;
        }
#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTF(
            "BGSource::tick: Collecting data as > 60 seconds since last reading. Current time: %llu, "
            "last call attempt "
            "time: %llu (delta: %llu)",
            currentTime, lastCallAttemptEpoch, currentTime - lastCallAttemptEpoch);
#endif

        // delete readings older than now - 3 hours
        [[maybe_unused]] size_t deletedCount =
            glucoseReadings.removeOlderThan(currentTime - BG_BACKFILL_SECONDS);
#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTF("Deleted %u old readings", deletedCount);
#endif

        const bool wasConnected = firstConnectionSuccess;
        if (!wasConnected) {
            DisplayManager.clearMatrix();
            // A big-text face may have left the large font (yAdvance 8) active;
            // at the y=6 baseline it renders shifted up and clipped. Pin the
            // small font (yAdvance 6) this baseline is centered for.
            DisplayManager.setFont(FONT_TYPE::SMALL);
            DisplayManager.printText(0, 6, "To API", TEXT_ALIGNMENT::CENTER, 0);
            DisplayManager.update();
        }

        updateReadings(glucoseReadings);

        if (!wasConnected && firstConnectionSuccess && glucoseReadings.empty()) {
            // Connected, but the source has no readings, for example while no sensor is worn. Faces are
            // drawn when a reading arrives, so "To API" would stay until then.
            bgDisplayManager.maybeRrefreshScreen(true);
        }

        auto lastReading =
            glucoseReadings.size() > 0 ? glucoseReadings.back() : GlucoseReading{0, BG_TREND::NONE, 0};
        if (lastReading.epoch > currentTime - 60 && lastReading.epoch < currentTime) {
#ifdef DEBUG_BG_SOURCE
            DEBUG_PRINTF(
                "BGSource::tick: Adjusting lastCallAttemptEpoch to %llu from %llu (delte %llu)",
                lastReading.epoch + 5, currentTime, currentTime - (lastReading.epoch + 5))
#endif
            // 5 seconds to save the value
            lastCallAttemptEpoch = lastReading.epoch + 5;
        } else {
#ifdef DEBUG_BG_SOURCE
            DEBUG_PRINTF(
                "BGSource::tick: Not adjusting lastCallAttemptEpoch to last reading %llu from %llu "
                "(delta: %llu)",
                lastReading.epoch, currentTime, currentTime - (lastReading.epoch + 5))
#endif
            lastCallAttemptEpoch = currentTime;
        }

    } else {
        // #ifdef DEBUG_BG_SOURCE

        //         // print debug message containing current time and last call attempt time
        //         DEBUG_PRINTF("BGSource::tick: Not collecting data as < 60 seconds since last reading.
        //         Current time: %llu, last call "
        //                      "attempt time: %llu",
        //                      currentTime, lastCallAttemptEpoch);

        // #endif
    }
}

bool BGSource::hasNewData(unsigned long long epochToCompare) {
    auto lastReadingEpoch = glucoseReadings.size() > 0 ? glucoseReadings.back().epoch : 0;
    return lastReadingEpoch > epochToCompare;
}

const GlucoseReadings& BGSource::getGlucoseData() const { return glucoseReadings; }

BG_TREND BGSource::parseDirection(String directionInput) {
    auto direction = directionInput;
    direction.toLowerCase();
    BG_TREND trend = BG_TREND::NONE;
    if (direction == "doubleup") {
        trend = BG_TREND::DOUBLE_UP;
    } else if (direction == "singleup") {
        trend = BG_TREND::SINGLE_UP;
    } else if (direction == "fortyfiveup") {
        trend = BG_TREND::FORTY_FIVE_UP;
    } else if (direction == "flat") {
        trend = BG_TREND::FLAT;
    } else if (direction == "fortyfivedown") {
        trend = BG_TREND::FORTY_FIVE_DOWN;
    } else if (direction == "singledown") {
        trend = BG_TREND::SINGLE_DOWN;
    } else if (direction == "doubledown") {
        trend = BG_TREND::DOUBLE_DOWN;
    } else if (direction == "not_computable") {
        trend = BG_TREND::NOT_COMPUTABLE;
    } else if (direction == "rate_out_of_range") {
        trend = BG_TREND::RATE_OUT_OF_RANGE;
    }

    return trend;
}
