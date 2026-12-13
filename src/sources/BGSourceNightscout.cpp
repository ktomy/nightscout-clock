#include "sources/BGSourceNightscout.h"

#include <ArduinoJson.h>

#include "globals.h"
#include "managers/BGDisplayManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "sources/NightscoutProperties.h"
#include "utilities/Sha.h"
#include "utilities/Text.h"

void BGSourceNightscout::tick() {
    if (deviceValuesSchedule.takeDue(bgDisplayManager.usesDeviceValues(), ServerManager.getUtcEpoch())) {
        updateDeviceValues();
        return;
    }
    BGSource::tick();
}

void BGSourceNightscout::updateReadings(GlucoseReadings& readings) {
    auto baseUrl = SettingsManager.settings.nightscout_url;
    auto apiKey = SettingsManager.settings.nightscout_api_key;
    bool simplifiedApi = SettingsManager.settings.nightscout_simplified_api;

    updateReadings(baseUrl, apiKey, simplifiedApi, readings);

    // The simplified API has no such values.
    deviceValuesSchedule.readingsRequested(!requestFailed && !simplifiedApi);
}

void BGSourceNightscout::updateDeviceValues() {
    const auto& settings = SettingsManager.settings;
    Url url;
    if (!Url::parse(settings.nightscout_url + NIGHTSCOUT_PROPERTIES_PATH, url)) {
        return;
    }
    // Read as it arrives, because a looping app's status can be large. HTTP/1.0, so the body is never
    // chunked.
    client->useHttp10(true);
    const int responseCode = initiateCall(url, settings.nightscout_api_key);
    if (responseCode != HttpStatus::OK) {
        DEBUG_PRINTF("Nightscout properties: request failed with %d", responseCode);
    } else if (!readNightscoutProperties(client->stream(), ServerManager.getUtcEpoch(), deviceValues)) {
        DEBUG_PRINTLN("Nightscout properties: unreadable answer");
    }
    client->end();
    client->useHttp10(false);
}

void BGSourceNightscout::updateReadings(
    const std::string& baseUrl, const std::string& apiKey, bool simplifiedApi,
    GlucoseReadings& readings) {
    unsigned long long currentEpoch = ServerManager.getUtcEpoch();
    // set last epoch to now - 3 hours (we don't want to get too many readings)
    unsigned long long lastReadingEpoch = currentEpoch - BG_BACKFILL_SECONDS;
    // get last epoch from existing readings if it is newer than default one
    if (readings.size() > 0 && readings.back().epoch > lastReadingEpoch) {
        lastReadingEpoch = readings.back().epoch;
    }
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN(
        "Updating NS values since epoch: " + std::to_string(lastReadingEpoch) + " (-" +
        std::to_string((currentEpoch - lastReadingEpoch) / 60) + "m)");
#endif
    // retrieve new readings until there are no new readings or until we reach
    // the point of now - 5 minutes (as we don't want readings from the future)
    do {
        // retrieve readings since lastReadingEpoch until lastReadingEpoch + 1 hour
        unsigned long long readToEpoch = lastReadingEpoch + 60 * 60;
        if (readToEpoch > currentEpoch) {
            readToEpoch = currentEpoch;
        }

        // retrieve readings starting from the last reading plus one second (to not include the existing
        // reading)
        std::list<GlucoseReading> retrievedReadings =
            retrieveReadings(baseUrl, apiKey, simplifiedApi, lastReadingEpoch + 1, readToEpoch, 30);

        // if we didn't get any readings and the last reading is older than now, try to get the last
        // readings this is the case when there are gaps in readings for more than one hour for e.g.
        // sensor change
        if (retrievedReadings.size() == 0 && readToEpoch < currentEpoch && !requestFailed) {
            DEBUG_PRINTLN("Second try to get readings");
            retrievedReadings =
                retrieveReadings(baseUrl, apiKey, simplifiedApi, lastReadingEpoch + 1, currentEpoch, 30);
        }

#ifdef DEBUG_BG_SOURCE
        if (retrievedReadings.size() == 0) {
            DEBUG_PRINTLN("Retrieved no readings");
        } else {
            DEBUG_PRINTLN(
                "Retrieved readings: " + std::to_string(retrievedReadings.size()) +
                ", last reading epoch: " + std::to_string(retrievedReadings.back().epoch) + " (-" +
                std::to_string((currentEpoch - retrievedReadings.back().epoch) / 60) + "m)" +
                " Difference between first reading and last reading in minutes: " +
                std::to_string((retrievedReadings.back().epoch - retrievedReadings.front().epoch) / 60));
        }
#endif

        // Readings the clock already has are left out, because some servers (Gluroo) don't process
        // from-to in an expected way.
        if (readings.addAll(retrievedReadings) == 0) {
            DEBUG_PRINTLN("No new readings");
            break;
        }
        lastReadingEpoch = readings.back().epoch;

#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTLN(
            "Existing readings: " + std::to_string(readings.size()) +
            ", last reading epoch: " + std::to_string(lastReadingEpoch) + " Difference to now is: " +
            std::to_string((currentEpoch - lastReadingEpoch) / 60) + " minutes");
#endif

    } while (lastReadingEpoch < currentEpoch - 5 * 60);
}

std::list<GlucoseReading> BGSourceNightscout::retrieveReadings(
    const std::string& baseUrl, const std::string& apiKey, bool simplifiedApi,
    unsigned long long readingSinceEpoch, unsigned long long readingToEpoch, int numberOfvalues) {
    std::list<GlucoseReading> lastReadings;

    const Url url =
        prepareUrl(baseUrl, readingSinceEpoch, readingToEpoch, numberOfvalues, simplifiedApi);

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN(url.https ? "SSL Active" : "No SSL");
#endif

    auto responseCode = initiateCall(url, apiKey);
    requestFailed = responseCode != HttpStatus::OK;
    std::string responseContent = client->body();
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Response: " + responseContent);
#endif

    if (responseCode == HttpStatus::OK) {
        JsonDocument doc;

        JsonDocument filter;
        filter[0]["sgv"] = true;
        filter[0]["date"] = true;
        filter[0]["trend"] = true;
        filter[0]["direction"] = true;

        DeserializationError error =
            deserializeJson(doc, responseContent, DeserializationOption::Filter(filter));

        if (error) {
            DEBUG_PRINTF(
                "Error deserializing NS response: %s\nFailed on string: %s\n", error.c_str(),
                responseContent.c_str());
            if (!firstConnectionSuccess) {
                status = "deserialization_error";
                DisplayManager.showFatalError(
                    std::string("Invalid Nightscout response: ") + error.c_str());
            }

            return lastReadings;
        }

        if (doc.is<JsonArray>()) {
            JsonArray jsonArray = doc.as<JsonArray>();
            for (JsonVariant v : jsonArray) {
                GlucoseReading reading;
                reading.sgv = v["sgv"].as<int>();
                reading.epoch = v["date"].as<unsigned long long>() / 1000;
                // sensor.epoch = v["mills"].as<unsigned long>();
                if (v["trend"].is<int>()) {
                    reading.trend = (BG_TREND)(v["trend"].as<int>());
                } else if (v["direction"].is<std::string>()) {
                    reading.trend = parseDirection(v["direction"].as<std::string>());
                } else {
                    reading.trend = BG_TREND::NONE;
                }

                lastReadings.push_front(reading);
            }

            firstConnectionSuccess = true;
            status = "connected";

            // Sort readings by epoch (no idea if they come sorted from the API)
            lastReadings.sort([](const GlucoseReading& a, const GlucoseReading& b) -> bool {
                return a.epoch < b.epoch;
            });

#ifdef DEBUG_BG_SOURCE
            if (lastReadings.size() == 0) {
                DEBUG_PRINTLN("No readings received");
            } else {
                std::string debugLog = "Received readings: ";
                for (auto& reading : lastReadings) {
                    debugLog += " " + std::to_string(reading.sgv) + " -" +
                                std::to_string(reading.getSecondsAgo() / 60) + "m " +
                                toString(reading.trend) + ", ";
                }

                debugLog += "\n";
                DEBUG_PRINTLN(debugLog);
            }
#endif
        }
        WifiManager.failedAttempts = 0;  // Reset failed attempts counter
    } else {
        DEBUG_PRINTF("Error getting readings %d\n", responseCode);
        if (!firstConnectionSuccess) {
            status = "connection_error";
            std::string reason = std::to_string(responseCode);
            if (responseCode == HttpStatus::UNAUTHORIZED) {
                reason = "Missing API secret";
            } else if (responseCode == HttpStatus::FORBIDDEN) {
                reason = "Invalid API secret";
            }
            showConnectionError("Error connecting to Nightscout: " + reason, responseCode);
        } else if (responseCode < 0) {
            handleFailedAttempt();
        }
    }

    client->end();
    return lastReadings;
}

Url BGSourceNightscout::prepareUrl(
    const std::string& baseUrl, unsigned long long readingSinceEpoch, unsigned long long readingToEpoch,
    int numberOfvalues, bool simplifiedApi) {
    unsigned long long currentEpoch = ServerManager.getUtcEpoch();

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN(
        "Getting NS values. Reading since epoch: " + std::to_string(readingSinceEpoch) + " (-" +
        std::to_string((currentEpoch - readingSinceEpoch) / 60) + "m)" + ", number of values: " +
        std::to_string(numberOfvalues) + ", reading to epoch: " + std::to_string(readingToEpoch) +
        " (-" + std::to_string((currentEpoch - readingToEpoch) / 60) + "m)");
#endif

    if (baseUrl == "") {
        status = "not_configured";
        DisplayManager.showFatalError(
            "Nightscout clock is not configured, please go to http://" + WifiManager.myIP +
            "/ and configure the device");
    }

    Url url;
    std::string urlString;

    if (simplifiedApi) {
        // simplified API does not use from/to, just count of last readings.
        // We'll calculate the count based on readingSinceEpoch
        unsigned long long secondsDiff = currentEpoch - readingSinceEpoch;
        int count = secondsDiff / 5 / 60 + 1;  // assuming reading every 5 minutes
        urlString = baseUrl + "sgv.json?brief_mode=Y&count=" + std::to_string(count);
    } else {
        // Full-blown Nightscout API, supporting from/to parameters
        std::string sinceEpoch = std::to_string(readingSinceEpoch * 1000);
        std::string toEpoch = std::to_string(readingToEpoch * 1000);

        urlString = baseUrl + "api/v1/entries?find[date][$gt]=" + sinceEpoch +
                    "&find[date][$lte]=" + toEpoch + "&count=" + std::to_string(numberOfvalues);
    }

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("URL: " + urlString);
#endif

    if (!Url::parse(urlString, url)) {
        status = "invalid_url";
        DisplayManager.showFatalError("Invalid Nightscout URL: " + urlString);
    }
    return url;
}

int BGSourceNightscout::initiateCall(const Url& url, const std::string& apiKey) {
    client->begin(url.toString());

    client->followRedirects();
    client->addHeader("Accept", "application/json");

    if (apiKey != "") {
        const auto digest = sha1(apiKey);
        const std::string hashedApiKey = Text::toHex(digest.data(), digest.size());
        client->addHeader("api-secret", hashedApiKey);
#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTLN("API Key: " + apiKey);
        DEBUG_PRINTLN("Hashed API Key: " + hashedApiKey);
#endif
    }

    logNetworkAndMemoryStats("before", "Nightscout");
    auto responseCode = client->get();
    logNetworkAndMemoryStats("after", "Nightscout");
    return responseCode;
}
