#include "BGSourceApi.h"

#include "ServerManager.h"

void BGSourceApi::setup() {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("BGSourceApi::setup");
#endif

    WebServer& web = ServerManager.webServer();
    web.onJson(
        "/api/v1/entries",
        [this](WebRequest& request, JsonVariant json) { HandleEntriesPost(request, json); },
        RouteMatch::WITH_SUBPATHS);
    web.on(
        "/api/v1/entries", HttpMethod::DELETE,
        [this](WebRequest& request) { handleEntriesDelete(request); }, RouteMatch::WITH_SUBPATHS);

    status = "initialized";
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
    std::list<GlucoseReading> readings;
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
        auto direction = entryObj["direction"].as<std::string>();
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

void BGSourceApi::addReadings(const std::list<GlucoseReading>& readings) {
    glucoseReadings.addAll(readings);
    hasNewDataFlag = true;
}

void BGSourceApi::clearReadings() {
    glucoseReadings.clear();
    hasNewDataFlag = true;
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
