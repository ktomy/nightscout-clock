#include "sources/BGSourceDexcom.h"

#include <ArduinoJson.h>

#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "utilities/Text.h"

void BGSourceDexcom::updateReadings(GlucoseReadings& readings) {
    auto dexcomServer = SettingsManager.settings.dexcom_server;
    auto dexcomUsername = SettingsManager.settings.dexcom_username;
    auto dexcomPassword = SettingsManager.settings.dexcom_password;

    updateReadings(dexcomServer, dexcomUsername, dexcomPassword, readings);
}

void BGSourceDexcom::updateReadings(
    DEXCOM_SERVER dexcomServer, const std::string& dexcomUsername, const std::string& dexcomPassword,
    GlucoseReadings& readings) {
    // set last epoch to now - 3 hours (we don't want to get too many readings)
    unsigned long long lastReadingEpoch = System::now() - BG_BACKFILL_SECONDS;
    // get last epoch from existing readings if it is newer than default one
    if (readings.size() > 0 && readings.back().epoch > lastReadingEpoch) {
        lastReadingEpoch = readings.back().epoch;
    }

    int forMinutes = (System::now() - lastReadingEpoch) / 60;
    int readingsCount = forMinutes / 5 + 2;  // 2 is just for safety :)
    DEBUG_PRINTLN(
        "Updating Dexcom values since epoch: " + std::to_string(lastReadingEpoch) + " (-" +
        std::to_string(forMinutes) + "m), readings count: " + std::to_string(readingsCount));

    auto retrievedReadings =
        retrieveReadings(dexcomServer, dexcomUsername, dexcomPassword, forMinutes, readingsCount);

#ifdef DEBUG_BG_SOURCE
    if (!retrievedReadings.empty()) {
        DEBUG_PRINTLN(
            "Retrieved readings: " + std::to_string(retrievedReadings.size()) +
            ", last reading epoch: " + std::to_string(retrievedReadings.back().epoch) + " (-" +
            std::to_string((System::now() - retrievedReadings.back().epoch) / 60) + "m)" +
            " Difference between first reading and last reading in minutes: " +
            std::to_string((retrievedReadings.back().epoch - retrievedReadings.front().epoch) / 60));
    }
#endif

    // Readings the clock already has are left out.
    if (readings.addAll(retrievedReadings) == 0) {
        DEBUG_PRINTLN("No new readings");
        return;
    }

    // set lastReadingEpoch to the last reading epoch
    lastReadingEpoch = readings.back().epoch;

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN(
        "Existing readings: " + std::to_string(readings.size()) +
        ", last reading epoch: " + std::to_string(lastReadingEpoch) + " Difference to now is: " +
        std::to_string((System::now() - lastReadingEpoch) / 60) + " minutes");
#endif
}

std::list<GlucoseReading> BGSourceDexcom::retrieveReadings(
    DEXCOM_SERVER dexcomServer, const std::string& dexcomUsername, const std::string& dexcomPassword,
    int forMinutes, int readingsCount, bool isRetry) {
    std::list<GlucoseReading> readings;
    if (accountId.length() == 0) {
        accountId = getAccountId(dexcomServer, dexcomUsername, dexcomPassword);
    }
    if (accountId.length() == 0) {
        DEBUG_PRINTLN("Cannot retrieve Dexcom account Id");
        return readings;
    }
    if (sessionId.length() == 0) {
        sessionId = getSessionId(dexcomServer, accountId, dexcomPassword);
    }
    if (sessionId.length() == 0) {
        DEBUG_PRINTLN("Cannot retrieve Dexcom session Id");
        return readings;
    }

    std::string readingsUrl = "";
    switch (dexcomServer) {
        case DEXCOM_SERVER::US:
            readingsUrl += DEXCOM_US_SERVER;
            break;
        case DEXCOM_SERVER::NON_US:
            readingsUrl += DEXCOM_NON_US_SERVER;
            break;
        case DEXCOM_SERVER::JAPAN:
            readingsUrl += DEXCOM_JAPAN_SERVER;
            break;
        default:
            DisplayManager.showFatalError(
                "Invalid Dexcom server " + std::to_string((uint8_t)dexcomServer));
            return readings;
    }

    readingsUrl += DEXCOM_GET_GLUCOSE_READINGS_PATH;
    readingsUrl += "?sessionId=" + sessionId;
    readingsUrl += "&minutes=" + std::to_string(forMinutes);
    readingsUrl += "&maxCount=" + std::to_string(readingsCount);

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Getting Dexcom readings, URL: " + readingsUrl);
#endif

    client->begin(readingsUrl);
    client->followRedirects();
    client->addHeader("Accept", "application/json");
    client->addHeader("User-Agent", "Nightscout-clock");
    logNetworkAndMemoryStats("before", "Dexcom readings");
    auto responseCode = client->get();
    logNetworkAndMemoryStats("after", "Dexcom readings");
    if (responseCode == HttpStatus::OK) {
        JsonDocument doc;

        std::string responseContent = client->body();

        DeserializationError error = deserializeJson(doc, responseContent);

#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTLN("Response: " + responseContent);
#endif

        if (error) {
            DEBUG_PRINTF(
                "Error deserializing dexcom response: %s\nFailed on string: %s\n", error.c_str(),
                responseContent.c_str());
            if (!firstConnectionSuccess) {
                status = "invalid_response";
                DisplayManager.showFatalError(
                    std::string("Invalid Dexcom Share response: ") + error.c_str());
            }

            doc.clear();
            return readings;
        }

        if (doc.is<JsonArray>()) {
            JsonArray jsonArray = doc.as<JsonArray>();
            for (JsonVariant v : jsonArray) {
                GlucoseReading reading;
                reading.sgv = v["Value"].as<int>();
                auto epochString = v["ST"].as<std::string>();
                // Trim Date(1703182152000) to 1703182152
                epochString = Text::strip(epochString, 5, 4);
                // convert to unsigned long long
                reading.epoch = strtoull(epochString.c_str(), NULL, 10);
                if (v["Trend"].is<std::string>()) {
                    reading.trend = parseDirection(v["Trend"].as<std::string>());
                } else {
                    reading.trend = BG_TREND::NONE;
                }

                readings.push_front(reading);
            }

            status = "connected";
            firstConnectionSuccess = true;

            // Sort readings by epoch (no idea if they come sorted from the API)
            readings.sort([](const GlucoseReading& a, const GlucoseReading& b) -> bool {
                return a.epoch < b.epoch;
            });

#ifdef DEBUG_BG_SOURCE
            std::string debugLog = "Received readings: ";
            for (auto& reading : readings) {
                debugLog += " " + std::to_string(reading.sgv) + " -" +
                            std::to_string(reading.getSecondsAgo() / 60) + "m " +
                            toString(reading.trend) + ", ";
            }

            debugLog += "\n";
            DEBUG_PRINTLN(debugLog);
#endif
        } else {
            DEBUG_PRINTLN("Dexcom response is not an array");
        }

        doc.clear();

        WifiManager.failedAttempts = 0;  // Reset failed attempts counter
    } else {
        DEBUG_PRINTF("Error getting readings %d\n", responseCode);
        if (responseCode == HttpStatus::INTERNAL_SERVER_ERROR) {
            auto errorResponseString = client->body();
            if (errorResponseString.find("Session") != std::string::npos) {
                // Once: a new session that is refused as well is asked for again on the next poll.
                sessionId = "";
                if (!isRetry) {
                    return retrieveReadings(
                        dexcomServer, dexcomUsername, dexcomPassword, forMinutes, readingsCount, true);
                }
            }
        }
        if (!firstConnectionSuccess) {
            status = "connection_error";
            showConnectionError(
                "Error connecting to Dexcom server: " + std::to_string(responseCode), responseCode);
        } else if (responseCode < 0) {
            handleFailedAttempt();
        }
        return readings;
    }

    client->end();
    return readings;
}

std::string BGSourceDexcom::getAccountId(
    DEXCOM_SERVER dexcomServer, const std::string& dexcomUsername, const std::string& dexcomPassword) {
    std::string accountId = "";
    std::string getAccountIdUrl = "";
    switch (dexcomServer) {
        case DEXCOM_SERVER::US:
            getAccountIdUrl += DEXCOM_US_SERVER;
            break;
        case DEXCOM_SERVER::NON_US:
            getAccountIdUrl += DEXCOM_NON_US_SERVER;
            break;
        case DEXCOM_SERVER::JAPAN:
            getAccountIdUrl += DEXCOM_JAPAN_SERVER;
            break;
        default:
            DisplayManager.showFatalError(
                "Invalid Dexcom server " + std::to_string((uint8_t)dexcomServer));
            return "";
    }

    getAccountIdUrl += DEXCOM_GET_ACCOUNT_ID_PATH;

    // create JSON body having username, password and applicationId
    JsonDocument doc;
    doc["accountName"] = dexcomUsername;
    doc["password"] = dexcomPassword;
    doc["applicationId"] =
        (dexcomServer == DEXCOM_SERVER::JAPAN) ? DEXCOM_APPLICATION_ID_JAPAN : DEXCOM_APPLICATION_ID;

    std::string body;
    serializeJson(doc, body);

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Getting account Id, Url: " + getAccountIdUrl + ", body: " + body);
#endif

    // Do the POST call
    client->begin(getAccountIdUrl);
    client->addHeader("Content-Type", "application/json");
    client->addHeader("Accept", "application/json");
    client->addHeader("User-Agent", "Nightscout-clock");
    logNetworkAndMemoryStats("before", "Dexcom account id");
    auto responseCode = client->post(body);
    logNetworkAndMemoryStats("after", "Dexcom account id");
    if (responseCode != HttpStatus::OK) {
        DEBUG_PRINTF("Error getting account id %d\n", responseCode);
        if (responseCode == HttpStatus::INTERNAL_SERVER_ERROR) {
            auto errorResponseString = client->body();
            if (errorResponseString.find("AccountPasswordInvalid") != std::string::npos) {
                status = "invalid_credentials";
                DisplayManager.showFatalError(
                    "Invalid Dexcom username/email or password. Go to http://" + WifiManager.myIP +
                    "/ to fix.");
            }
        }
        if (!firstConnectionSuccess) {
            status = "connection_error";
            showConnectionError(
                "Error connecting to Dexcom server: " + std::to_string(responseCode), responseCode);
        } else if (responseCode < 0) {
            handleFailedAttempt();
        }

        client->end();
        return "";
    }

    std::string response = client->body();

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Account Id call response: " + response);
#endif

    client->end();

    return Text::strip(response, 1, 1);  // the quotes
}

std::string BGSourceDexcom::getSessionId(
    DEXCOM_SERVER dexcomServer, const std::string& accountId, const std::string& dexcomPassword) {
    std::string sessionId = "";
    std::string getSessionIdUrl = "";
    switch (dexcomServer) {
        case DEXCOM_SERVER::US:
            getSessionIdUrl += DEXCOM_US_SERVER;
            break;
        case DEXCOM_SERVER::NON_US:
            getSessionIdUrl += DEXCOM_NON_US_SERVER;
            break;
        case DEXCOM_SERVER::JAPAN:
            getSessionIdUrl += DEXCOM_JAPAN_SERVER;
            break;
        default:
            DisplayManager.showFatalError(
                "Invalid Dexcom server " + std::to_string((uint8_t)dexcomServer));
            return "";
    }

    getSessionIdUrl += DEXCOM_GET_SESSION_ID_PATH;

    // create JSON body having accountId, password and applicationId
    JsonDocument doc;
    doc["accountId"] = accountId;
    doc["password"] = dexcomPassword;
    doc["applicationId"] =
        (dexcomServer == DEXCOM_SERVER::JAPAN) ? DEXCOM_APPLICATION_ID_JAPAN : DEXCOM_APPLICATION_ID;

    std::string body;
    serializeJson(doc, body);

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Getting session Id, Url: " + getSessionIdUrl + ", body: " + body);
#endif

    // Do the POST call
    client->begin(getSessionIdUrl);
    client->addHeader("Content-Type", "application/json");
    client->addHeader("Accept", "application/json");
    client->addHeader("User-Agent", "Nightscout-clock");
    logNetworkAndMemoryStats("before", "Dexcom session id");
    auto responseCode = client->post(body);
    logNetworkAndMemoryStats("after", "Dexcom session id");
    if (responseCode != HttpStatus::OK) {
        DEBUG_PRINTF("Error getting session id %d\n", responseCode);
        if (!firstConnectionSuccess) {
            status = "connection_error";
            showConnectionError(
                "Error connecting to Dexcom server: " + std::to_string(responseCode), responseCode);
        } else if (responseCode < 0) {
            handleFailedAttempt();
        }

        client->end();
        return "";
    }

    std::string response = client->body();

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Session Id call response: " + response);
#endif

    client->end();

    return Text::strip(response, 1, 1);  // the quotes
}
