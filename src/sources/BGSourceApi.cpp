#include "sources/BGSourceApi.h"

#include "managers/ServerManager.h"
#include "utilities/Common.h"

void BGSourceApi::setup() {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("BGSourceApi::setup");
#endif
    status = "initialized";
}

void BGSourceApi::addRoutes(WebServer& web) {
    web.onJson(
        "/api/v1/entries",
        [this](WebRequest& request, JsonVariant json) { HandleEntriesPost(request, json); },
        RouteMatch::WITH_SUBPATHS);
    web.on(
        "/api/v1/entries", HttpMethod::DELETE,
        [this](WebRequest& request) { handleEntriesDelete(request); }, RouteMatch::WITH_SUBPATHS);
}

void BGSourceApi::handleEntriesDelete(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
        return;
    }
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("BGSourceApi::HandleEntriesDelete");
#endif
    clearReadings();
    request.send(200, "application/json", "{\"status\": \"ok\"}");
}

void BGSourceApi::HandleEntriesPost(WebRequest& request, JsonVariant json) {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("BGSourceApi::HandleEntriesPost");
#endif
    if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
        return;
    }

    if (not json.is<JsonArray>()) {
        request.send(400, "application/json", "{\"status\": \"json parsing error\"}");
        return;
    }
    auto&& data = json.as<JsonArray>();
    list<GlucoseReading> readings;
    for (auto&& entry : data) {
        if (not entry.is<JsonObject>()) {
            request.send(400, "application/json", "{\"status\": \"json parsing error\"}");
            return;
        }
        auto&& entryObj = entry.as<JsonObject>();
        if (entryObj["dateString"].isNull() || entryObj["sgv"].isNull()) {
            request.send(400, "application/json", "{\"status\": \"json parsing error\"}");
            return;
        }
        auto sgv = entryObj["sgv"].as<int>();
        auto direction = entryObj["direction"].as<string>();
        auto trend = entryObj["trend"].as<int>();
        auto date = entryObj["date"].as<unsigned long long>();
        auto glucoseReading = GlucoseReading();
        glucoseReading.sgv = sgv;
        glucoseReading.trend = parseDirection(direction);
        if (glucoseReading.trend == BG_TREND::NONE) {
            glucoseReading.trend = static_cast<BG_TREND>(trend);
        }

        glucoseReading.epoch = date / 1000;
        readings.push_back(glucoseReading);
    }

    addReadings(readings);

    request.send(200, "application/json", "{\"status\": \"ok\"}");
}

void BGSourceApi::addReadings(const list<GlucoseReading>& readings) {
    std::lock_guard<std::mutex> lock(pendingMutex);
    pendingReadings.insert(pendingReadings.end(), readings.begin(), readings.end());
    // The main loop does not take them in setup mode.
    while (pendingReadings.size() > GlucoseReadings::capacity()) {
        pendingReadings.pop_front();
    }
}

void BGSourceApi::clearReadings() {
    std::lock_guard<std::mutex> lock(pendingMutex);
    pendingReadings.clear();
    pendingClear = true;
}

void BGSourceApi::tick() {
    {
        std::lock_guard<std::mutex> lock(pendingMutex);
        if (pendingClear || !pendingReadings.empty()) {
            if (pendingClear) {
                glucoseReadings.clear();
            }
            glucoseReadings.addAll(pendingReadings);
            pendingReadings.clear();
            pendingClear = false;
            hasNewDataFlag = true;
        }
    }
    BGSource::tick();
}

void BGSourceApi::updateReadings(GlucoseReadings& /*readings*/) {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("BGSourceApi::updateReadings");
#endif
    firstConnectionSuccess = true;
}

bool BGSourceApi::hasNewData(unsigned long long epoch) {
    if (hasNewDataFlag) {
        hasNewDataFlag = false;
        return true;
    }
    return false;
}
