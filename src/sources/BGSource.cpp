#include "sources/BGSource.h"

#include "managers/BGDisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/Memory.h"
#include "platform/Wifi.h"
#include "utilities/Text.h"

void BGSource::setup() {
    client = HttpClient::create();
    status = "initialized";
}

void BGSource::end() {
    stopped = true;
    client.reset();
    status = "stopped";
}

void BGSource::abandonRequest() {
    if (client) {
        client->close();
    }
    lastCallAttemptEpoch = System::now();
    handleFailedAttempt();
}

bool BGSource::rejectIfStopped(WebRequest& request) const {
    if (!stopped) {
        return false;
    }
    request.send(503, "application/json", "{\"status\": \"stopped\"}");
    return true;
}

void BGSource::handleFailedAttempt() {
    ServerManager.failedAttempts++;
    if (ServerManager.failedAttempts >= 10) {
        ServerManager.reconnectWifi();
    }
}

void BGSource::showConnectionError(const std::string& message, int responseCode) {
    // No answer, or an error on the server's side: the next poll can succeed without a restart.
    bool isTemporary = responseCode <= 0 || responseCode >= HttpStatus::INTERNAL_SERVER_ERROR;
    DisplayManager.showFatalError(message, !isTemporary);
    handleFailedAttempt();
}

void BGSource::logNetworkAndMemoryStats(const char* stage, const char* request) const {
#ifdef DEBUG_MEMORY
    DEBUG_PRINTF("[net] %s %s: %s", stage, request, Memory::report().c_str());
#endif
}

void BGSource::tick() {
    unsigned long long currentTime = ServerManager.getUtcEpoch();
    bool online = Wifi::isConnected();
    if (online && wasOffline) {
        // Back on the network: ask now, rather than up to a minute later. The failures counted while
        // off it are over, and not every source resets them after a successful request.
        wasOffline = false;
        lastCallAttemptEpoch = 0;
        ServerManager.failedAttempts = 0;
        // A connection kept open from before is usually dead by now, and the request would fail on it.
        if (client) {
            client->close();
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
        DEBUG_PRINTF("Deleted %zu old readings", deletedCount);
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
                lastReading.epoch + 5, currentTime, currentTime - (lastReading.epoch + 5));
#endif
            // 5 seconds to save the value
            lastCallAttemptEpoch = lastReading.epoch + 5;
        } else {
#ifdef DEBUG_BG_SOURCE
            DEBUG_PRINTF(
                "BGSource::tick: Not adjusting lastCallAttemptEpoch to last reading %llu from %llu "
                "(delta: %llu)",
                lastReading.epoch, currentTime, currentTime - (lastReading.epoch + 5));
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

BG_TREND BGSource::parseDirection(const std::string& directionInput) {
    const std::string direction = Text::toLower(directionInput);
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
