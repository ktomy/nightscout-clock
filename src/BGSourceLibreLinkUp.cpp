#include "BGSourceLibreLinkUp.h"

#include "LibreLinkUpTimestamp.h"
#include "Sha.h"
#include "Text.h"

#define TIMESTAMP_FIELD "FactoryTimestamp"

bool BGSourceLibreLinkUp::hasValidAuthentication() {
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF(
        "Checking if authentication is valid, token: %s, expires: %llu, now: %llu\n",
        authTicket.token.c_str(), authTicket.expires, (unsigned long long)System::now());
#endif

    if (authTicket.token == "") {
        return false;
    }
    if (authTicket.expires < System::now()) {
        return false;
    }

    return true;
}
void BGSourceLibreLinkUp::deleteAuthTicket() {
    authTicket.token = "";
    authTicket.expires = 0;
    authTicket.duration = 0;
    authTicket.accountId = "";
    authTicket.patientId = "";
}

void BGSourceLibreLinkUp::setup() {
    BGSource::setup();
    // The connections request keeps its connection open for the next poll, and the server keeps an
    // idle one for several minutes. A new connection needs a TLS handshake, which takes a second or
    // two of the main loop and about 45 KB of memory at its peak, and was done every minute. A kept
    // connection holds about 41 KB the whole time instead, and a request on it takes a tenth of a
    // second and about 5 KB.
    //
    // The login has a connection of its own, closed after its answer: in 1.1.0 the connections
    // request went out on the login's connection and, for one account, never got an answer (#253).
    // If requests on a kept connection fail MAX_KEPT_CONNECTION_FAILURES times in a row, every
    // request gets a new connection, as before.
    client->setReuse(keepConnection);

    // add handler to retrieve patients list

    ServerManager.webServer().onJson(
        "/api/llu/patients", [this](WebRequest& request, JsonVariant) { handlePatientsGet(request); },
        RouteMatch::WITH_SUBPATHS);
}

void BGSourceLibreLinkUp::handlePatientsGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request) || rejectIfStopped(request)) {
        return;
    }
    std::string response = "[";
    bool first = true;
    for (const auto& patient : patients) {
        if (!first)
            response += ",";
        response += "{";
        response += "\"patientId\":\"" + patient.patientId + "\",";
        response += "\"firstName\":\"" + patient.firstName + "\",";
        response += "\"lastName\":\"" + patient.lastName + "\"";
        response += "}";
        first = false;
    }
    response += "]";
    request.send(200, "application/json", response);
}

AuthTicket BGSourceLibreLinkUp::login() {
    if (libreEndpoints.find(SettingsManager.settings.librelinkup_region) == libreEndpoints.end()) {
        DEBUG_PRINTF("Invalid region %s\n", SettingsManager.settings.librelinkup_region.c_str());
        DisplayManager.showFatalError("Invalid LibreLinkUp region, please check settings");
    }

    std::string url =
        "https://" + libreEndpoints[SettingsManager.settings.librelinkup_region] + "/llu/auth/login";

    // A connection of its own (see setup()).
    closeConnection();
    client->begin(url);
    client->setTimeout(15000);  // Set timeout to 15 seconds (15000 milliseconds)
    for (auto& header : standardHeaders) {
        client->addHeader(header.first, header.second);
    }

    std::string body = "{\"email\":\"" + SettingsManager.settings.librelinkup_email +
                       "\",\"password\":\"" + SettingsManager.settings.librelinkup_password + "\"}";

    logNetworkAndMemoryStats("before", "LibreLinkUp login");
    auto responseCode = client->post(body);
    logNetworkAndMemoryStats("after", "LibreLinkUp login");
    if (responseCode != HttpStatus::OK) {
        DEBUG_PRINTF("Error logging in to LibreLinkUp %d\n", responseCode);
        status = "login_failed";
        closeConnection();
        handleFailedRequest("Error logging in to LibreLinkUp: ", responseCode);
        return AuthTicket();
    }

    std::string response = client->body();
    closeConnection();

    // #ifdef DEBUG_BG_SOURCE
    //     DEBUG_PRINTLN("Response: " + response);
    // #endif

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
        DEBUG_PRINTF(
            "Error deserializing LibreLinkUp login response: %s\nFailed on string: %s\n", error.c_str(),
            response.c_str());
        status = "login_failed";
        retryCount += 1;
        if (firstConnectionSuccess && retryCount <= MAX_RETRY_COUNT) {
            return AuthTicket();
        }
        DisplayManager.showFatalError(
            std::string("Invalid LibreLinkUp login response: ") + error.c_str());
    }

    // Status 4 = server demands a step (currently Terms-of-Use re-accept).
    // Seen since the LibreLinkUp 5.0.0 rollout. Accept the step, then reboot
    // into a clean login. Note: the status-4 response carries a short-lived
    // authTicket but NO user.id, so there is no account-id to send — the
    // continue endpoint validates the Bearer token only.
    if (doc["status"].as<int>() == 4) {
        std::string stepType = doc["data"]["step"]["type"].as<std::string>();
        std::string stepToken = doc["data"]["authTicket"]["token"].as<std::string>();
        DEBUG_PRINTF("Login requires step: %s\n", stepType.c_str());

        std::string url = "https://" + libreEndpoints[SettingsManager.settings.librelinkup_region] +
                          "/auth/continue/" + stepType;

        client->begin(url);
        client->setTimeout(15000);
        for (auto& header : standardHeaders) {
            client->addHeader(header.first, header.second);
        }
        client->addHeader("Authorization", "Bearer " + stepToken);

        logNetworkAndMemoryStats("before", "LibreLinkUp login step");
        auto stepResponseCode = client->post("{}");
        logNetworkAndMemoryStats("after", "LibreLinkUp login step");
        DEBUG_PRINTF("Step accept response: %d\n", stepResponseCode);
        closeConnection();

        if (stepResponseCode == HttpStatus::OK) {
            DisplayManager.clearMatrix();
            DisplayManager.setTextColor(COLOR_CYAN);
            DisplayManager.printText(0, 6, "Accept", TEXT_ALIGNMENT::CENTER, 0);
            DisplayManager.update();
            System::delay(2000);
            System::restart();
        }
        status = "login_step_failed";
        DisplayManager.showFatalError("LibreLinkUp requires action in the LibreLinkUp app");
    }

    if (doc["status"].as<int>() != 0) {
        DEBUG_PRINTF("Failed to login to LibreLinkUp, non-zero status %s\n", response.c_str());
        status = "login_failed";
        DisplayManager.showFatalError("Failed to login to LibreLinkUp, check credentials");
    }

    if (doc["data"]["redirect"].as<bool>()) {
        std::string region = doc["data"]["region"].as<std::string>();
        region = Text::toUpper(region);
        SettingsManager.settings.librelinkup_region = region;
        SettingsManager.saveSettingsToFile();
        DEBUG_PRINTF("Redirecting to region %s\n", region.c_str());
        doc.clear();
        DisplayManager.clearMatrix();
        DisplayManager.setTextColor(COLOR_CYAN);
        DisplayManager.printText(0, 6, "Redirect", TEXT_ALIGNMENT::CENTER, 0);
        DisplayManager.update();
        System::delay(2000);
        System::restart();
    }

    std::string token = doc["data"]["authTicket"]["token"].as<std::string>();
    unsigned long long expires = doc["data"]["authTicket"]["expires"].as<unsigned long long>();
    unsigned long long duration = doc["data"]["authTicket"]["duration"].as<unsigned long long>();
    std::string accountId = doc["data"]["user"]["id"].as<std::string>();
    auto authTicket = AuthTicket(token, expires, duration, accountId);
    if (token == "") {
        status = "login_failed";
        DisplayManager.showFatalError("Failed to login to LibreLinkUp, check credentials");
    }

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF(
        "Logged in to LibreLinkUp, token: %s, expires: %llu, duration: %llu, accountId %s\n",
        token.c_str(), expires, duration, accountId.c_str());
#endif

    return authTicket;
}

BG_TREND trendFromLibreTrend(int trend) {
    switch (trend) {
        case 5:
            return BG_TREND::SINGLE_UP;
        case 4:
            return BG_TREND::FORTY_FIVE_UP;
        case 3:
            return BG_TREND::FLAT;
        case 2:
            return BG_TREND::FORTY_FIVE_DOWN;
        case 1:
            return BG_TREND::SINGLE_DOWN;
        default:
            return BG_TREND::NONE;
    }
}

void BGSourceLibreLinkUp::closeConnection() {
    // end() keeps the connection open when reuse is on.
    client->close();
}

void BGSourceLibreLinkUp::handleFailedRequest(const std::string& message, int responseCode) {
    if (!firstConnectionSuccess) {
        showConnectionError(message + std::to_string(responseCode), responseCode);
        return;
    }
    if (responseCode < 0) {
        handleFailedAttempt();
        return;
    }
    if (responseCode == HttpStatus::UNAUTHORIZED) {
        // The login is no longer accepted: the next poll logs in again.
        deleteAuthTicket();
    }
    retryCount += 1;
    if (retryCount > MAX_RETRY_COUNT) {
        DisplayManager.showFatalError(message + std::to_string(responseCode));
    }
}

int BGSourceLibreLinkUp::requestConnections(const std::string& url) {
    client->begin(url);
    client->setTimeout(15000);  // Set timeout to 15 seconds (15000 milliseconds)
    for (auto& header : standardHeaders) {
        client->addHeader(header.first, header.second);
    }

    client->addHeader("Authorization", "Bearer " + authTicket.token);
    client->addHeader("account-id", encodeSHA256(authTicket.accountId));

    logNetworkAndMemoryStats("before", "LibreLinkUp connection");
    auto responseCode = client->get();
    logNetworkAndMemoryStats("after", "LibreLinkUp connection");
    return responseCode;
}

GlucoseReading BGSourceLibreLinkUp::getLibreLinkUpConnection() {
    std::string url =
        "https://" + libreEndpoints[SettingsManager.settings.librelinkup_region] + "/llu/connections";

    // isConnected() also finds out whether the server has closed the kept connection.
    bool kept = client->isConnected();
    auto responseCode = requestConnections(url);
    if (kept) {
        if (responseCode > 0) {
            keptConnectionFailures = 0;
        } else {
            // No answer on the kept connection, for example because it broke without the server
            // closing it. Try once more on a new one.
            keptConnectionFailures++;
            DEBUG_PRINTF(
                "LibreLinkUp request on the kept connection failed with %d (failure %d), trying a "
                "new connection\n",
                responseCode, keptConnectionFailures);
            if (keptConnectionFailures >= MAX_KEPT_CONNECTION_FAILURES) {
                DEBUG_PRINTLN("LibreLinkUp: a new connection for every request from now on");
                keepConnection = false;
                client->setReuse(false);
            }
            closeConnection();
            responseCode = requestConnections(url);
        }
    }

    // A failed request or an unreadable answer is usually a passing network or server problem.
    // Keep the readings the clock has and try again on the next poll; show an error only after
    // MAX_RETRY_COUNT failures in a row, or for an HTTP error before the first connection. A request
    // without an answer never stops the clock: a restart would not bring the network back.
    if (responseCode != HttpStatus::OK) {
#ifdef DEBUG_BG_SOURCE
        // The body of an HTTP error, such as a 429 or 5xx page, is usually not JSON, so it is
        // only logged.
        std::string errorBody = client->body();
        DEBUG_PRINTF(
            "Error getting connections from LibreLinkUp %d: %.200s\n", responseCode, errorBody.c_str());
#endif
        // Not kept: the error's body may still be unread.
        closeConnection();
        status = "get_connections_failed";
        handleFailedRequest("Error getting connections from LibreLinkUp: ", responseCode);
        return GlucoseReading();  // return empty reading to indicate no data
    }

    std::string response = client->body();
    client->end();

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Connection Response: " + response);
#endif

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error) {
        // Empty, cut short or not JSON
        retryCount += 1;
        DEBUG_PRINTF(
            "Error deserializing LibreLinkUp connections response (failure %d): %s\n"
            "Failed on string: %s\n",
            retryCount, error.c_str(), response.c_str());
        if (retryCount <= MAX_RETRY_COUNT) {
            return GlucoseReading();  // return empty reading to indicate no data
        }
        status = "get_connections_failed";
        DisplayManager.showFatalError(
            std::string("Invalid LibreLinkUp connections response: ") + error.c_str());
    }

    if (doc["status"].as<int>() != 0) {
        DEBUG_PRINTF(
            "Failed to get connections from LibreLinkUp, non-zero status %s\n", response.c_str());
        status = "get_connections_failed";
        retryCount += 1;
        if (firstConnectionSuccess && retryCount <= MAX_RETRY_COUNT) {
            deleteAuthTicket();
            return GlucoseReading();
        }
        DisplayManager.showFatalError("Failed to get connections from LibreLinkUp, please restart");
    }

    int patientsCount = doc["data"].size();

    if (patientsCount == 0) {
        DEBUG_PRINTLN("No LibreLinkUp connections found");
        status = "no_connections";
        DisplayManager.showFatalError(
            "No LibreLinkUp connections/patients found. Add followers in the LibreLink Up app");
    }

    int patientIndex = 0;
    bool patientFound = false;
    patients.clear();

    // find patient index by patient id
    for (int i = 0; i < patientsCount; i++) {
        std::string patientId = doc["data"][i]["patientId"].as<std::string>();
        std::string firstName = doc["data"][i]["firstName"].as<std::string>();
        std::string lastName = doc["data"][i]["lastName"].as<std::string>();
        patients.push_back({patientId, firstName, lastName});

        if (SettingsManager.settings.librelinkup_patient_id != "" &&
            patientId == SettingsManager.settings.librelinkup_patient_id) {
            patientIndex = i;
            patientFound = true;
        }
    }

    if (!patientFound && patientsCount > 1) {
        DEBUG_PRINTF(
            "Configured patient id \"%s\" not found among %d patients\n",
            SettingsManager.settings.librelinkup_patient_id.c_str(), patientsCount);
        status = "multiple_patients_no_match";
        DisplayManager.showFatalError(
            "Multiple patients detected, go to http://" + ServerManager.myIP + "/ to select a patient");
    }

    authTicket.patientId = doc["data"][patientIndex]["patientId"].as<std::string>();

    GlucoseReading reading;
    reading.sgv = doc["data"][patientIndex]["glucoseMeasurement"]["ValueInMgPerDl"].as<int>();
    reading.epoch = LibreLinkUpTimestamp::toEpoch(
        doc["data"][patientIndex]["glucoseMeasurement"][TIMESTAMP_FIELD].as<const char*>());
    reading.trend =
        trendFromLibreTrend(doc["data"][patientIndex]["glucoseMeasurement"]["TrendArrow"].as<int>());

    retryCount = 0;
    ServerManager.failedAttempts = 0;
    firstConnectionSuccess = true;
    status = "connected";

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF(
        "Got LibreLinkUp connection, patientId: %s, last reading: %s\n", authTicket.patientId.c_str(),
        reading.toString().c_str());
#endif

    return reading;
}

std::string BGSourceLibreLinkUp::encodeSHA256(const std::string& toEncode) {
    const auto digest = sha256(toEncode);
    return Text::toHex(digest.data(), digest.size());
}

void BGSourceLibreLinkUp::updateReadings(GlucoseReadings& readings) {
    if (!hasValidAuthentication()) {
        deleteAuthTicket();
        auto newAuthTicket = login();
        if (newAuthTicket.token == "") {
            // Already handled; the next poll logs in again.
            return;
        }

        authTicket = newAuthTicket;
    }

    unsigned long long lastReadingEpoch = readings.size() > 0 ? readings.back().epoch : 0;

    // Readings the clock already has are left out.
    if (readings.addAll(getReadings(lastReadingEpoch)) == 0) {
        DEBUG_PRINTLN("No new readings");
        return;
    }

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN(
        "Existing readings: " + std::to_string(readings.size()) +
        ", last reading epoch: " + std::to_string(readings.back().epoch) + " Difference to now is: " +
        std::to_string((System::now() - readings.back().epoch) / 60) + " minutes");

    // print 5 last readings if they exist in format: "SGV - minutes ago, trend, "
    if (readings.size() > 0) {
        std::string debugLog = "Received readings: ";
        int count = 0;
        for (auto it = readings.rbegin(); it != readings.rend() && count < 5; ++it, ++count) {
            debugLog += " " + std::to_string(it->sgv) + " -" + std::to_string(it->getSecondsAgo() / 60) +
                        "m " + toString(it->trend) + ", ";
        }

        debugLog += "\n";
        DEBUG_PRINTLN(debugLog);
    }
#endif
}

std::list<GlucoseReading> BGSourceLibreLinkUp::getReadings(unsigned long long lastReadingEpoch) {
    auto readingFromConnection = getLibreLinkUpConnection();

    // Compare with the newest stored reading, not with the time of the last poll: a reading
    // reaches LibreLinkUp some time after the sensor takes it, often after the clock has polled.
    bool retryHistory = historyFailures > 0 && historyFailures <= MAX_HISTORY_RETRIES;
    if (readingFromConnection.isEmpty() ||
        (lastReadingEpoch >= readingFromConnection.epoch && !retryHistory)) {
#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTF("No readings needed, last reading epoch %llu is already in\n", lastReadingEpoch);
#endif
        return std::list<GlucoseReading>();
    }

    bool isGap = lastReadingEpoch < readingFromConnection.epoch - 60 * 5;
    if (isGap) {
        historyFailures = 0;
    } else if (!retryHistory) {
#ifdef DEBUG_BG_SOURCE
        DEBUG_PRINTF(
            "No historical data needed, last reading is %llu seconds older then the current reading\n",
            readingFromConnection.epoch - lastReadingEpoch);
#endif
        return std::list<GlucoseReading>{readingFromConnection};
    }

    std::string url = "https://" + libreEndpoints[SettingsManager.settings.librelinkup_region] +
                      "/llu/connections/" + authTicket.patientId + "/graph";

#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF("Getting glucose from LibreLinkUp, url: %s\n", url.c_str());
#endif

    client->begin(url);
    // The graph answer is about 30 KB. body() needed twice that in free memory, and when
    // memory ran out or the connection dropped it returned the body cut short, without an error.
    // The JSON is parsed straight from the connection instead, keeping only the fields in the
    // filter. HTTP/1.0 keeps the server from sending the body in chunks, whose size lines would
    // break the JSON.
    client->useHttp10(true);
    client->setTimeout(15000);  // Set timeout to 15 seconds (15000 milliseconds)
    for (auto& header : standardHeaders) {
        client->addHeader(header.first, header.second);
    }

    client->addHeader("Authorization", "Bearer " + authTicket.token);
    client->addHeader("account-id", encodeSHA256(authTicket.accountId));

    JsonDocument filter;
    filter["data"]["graphData"][0]["ValueInMgPerDl"] = true;
    filter["data"]["graphData"][0][TIMESTAMP_FIELD] = true;
    filter["status"] = true;

    DeserializationOption::Filter filterOption(filter);

    JsonDocument doc;
    DeserializationError error = DeserializationError::Ok;

    historyFailures++;  // Until it turns out to have worked.
    logNetworkAndMemoryStats("before", "LibreLinkUp graph");
    auto responseCode = client->get();
    logNetworkAndMemoryStats("after", "LibreLinkUp graph");
    int responseSize = client->size();  // -1 without a Content-Length header
    if (responseCode == HttpStatus::OK) {
        error = deserializeJson(doc, client->stream(), filterOption);
    }
    // HTTP/1.0 closes the connection after the answer.
    client->end();
    // Back to HTTP/1.1 for the other requests.
    client->useHttp10(false);

    // The graph only fills in the history. If it fails, keep the current reading from the
    // connections request; the next polls request the graph again.
    if (responseCode != HttpStatus::OK) {
        DEBUG_PRINTF(
            "Error getting graph from LibreLinkUp %d, using the current reading only\n", responseCode);
        return std::list<GlucoseReading>{readingFromConnection};
    }

    if (error) {
        DEBUG_PRINTF(
            "Error deserializing LibreLinkUp glucose response (Content-Length %d): %s, using the "
            "current reading only\n",
            responseSize, error.c_str());
        return std::list<GlucoseReading>{readingFromConnection};
    }

    if (doc["status"].as<int>() != 0) {
        DEBUG_PRINTF(
            "Failed to get glucose from LibreLinkUp, non-zero status %d, using the current reading "
            "only\n",
            doc["status"].as<int>());
        return std::list<GlucoseReading>{readingFromConnection};
    }
    historyFailures = 0;
    auto values = doc["data"]["graphData"].as<JsonArray>();
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF("Got %zu glucose values from LibreLinkUp\n", values.size());
#endif
    std::list<GlucoseReading> glucoseReadings;
    glucoseReadings.push_front(readingFromConnection);

    // The graph covers about 12 hours, but only the last 3 are kept: older readings were added here
    // and deleted on the next poll, leaving a hole in the heap for each.
    long long now = System::now();
    unsigned long long oldestKept = now > (BG_BACKFILL_SECONDS) ? now - (BG_BACKFILL_SECONDS) : 0;
    for (JsonVariant v : values) {
        const char* dateString = v[TIMESTAMP_FIELD].as<const char*>();
        GlucoseReading reading;
        reading.sgv = v["ValueInMgPerDl"].as<int>();
        reading.trend = BG_TREND::NONE;
        reading.epoch = LibreLinkUpTimestamp::toEpoch(dateString);

        if (reading.epoch < oldestKept) {
            continue;
        }
        if (reading.getSecondsAgo() < 0) {
            DEBUG_PRINTF(
                "Reading from the future: %s: %s: %lld\n", dateString, reading.toString().c_str(),
                static_cast<long long>(System::now()));
        }

        glucoseReadings.push_front(reading);
    }

    glucoseReadings.sort(
        [](const GlucoseReading& a, const GlucoseReading& b) { return a.epoch < b.epoch; });

#ifdef DEBUG_BG_SOURCE
    std::string debug_read_values = "Read values: ";
    for (auto& reading : glucoseReadings) {
        debug_read_values +=
            std::to_string(reading.sgv) + ":(" + std::to_string(reading.getSecondsAgo()) + "), ";
    }
    DEBUG_PRINTLN(debug_read_values);
#endif

    doc.clear();

    return glucoseReadings;
}
