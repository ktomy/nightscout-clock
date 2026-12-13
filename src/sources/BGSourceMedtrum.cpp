
#include "sources/BGSourceMedtrum.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>

#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "readings/GlucoseUnits.h"
#include "utilities/Url.h"

#define MEDTRUM_LOGIN_URL "https://easyview.medtrum.eu/mobile/ajax/login"
#define MEDTRUM_MONITOR_URL "https://easyview.medtrum.eu/mobile/ajax/monitor?flag=monitor_list"
#define MEDTRUM_HISTORY_URL "https://easyview.medtrum.eu/mobile/ajax/download?flag=sg"

void BGSourceMedtrum::setup() {
    BGSource::setup();
    status = "initialized";
    sessionCookie = "";
}

bool BGSourceMedtrum::login() {
    std::string email = SettingsManager.settings.medtrum_email;
    std::string password = SettingsManager.settings.medtrum_password;
    if (email == "" || password == "") {
        status = "not_configured";
        DisplayManager.showFatalError(
            "Medtrum credentials not set, go to http://" + WifiManager.myIP + "/ to configure");

        return false;
    }
    client->begin(MEDTRUM_LOGIN_URL);
    client->setTimeout(15000);
    client->addHeader("DevInfo", "Android 12;Xiamoi vayu;Android 12");
    client->addHeader("AppTag", "v=1.2.70(112);n=eyfo;p=android");
    client->addHeader("User-Agent", "okhttp/3.5.0");
    client->addHeader("Content-Type", "application/x-www-form-urlencoded");
    std::string body = "apptype=Follow&user_name=" + Url::encode(email) +
                       "&password=" + Url::encode(password) + "&platform=google&user_type=M";

    client->collectHeader("Set-Cookie");

    logNetworkAndMemoryStats("before", "Medtrum login");
    int responseCode = client->post(body);
    logNetworkAndMemoryStats("after", "Medtrum login");
    if (responseCode != HttpStatus::OK) {
        status = "login_failed";
        if (!firstConnectionSuccess) {
            showConnectionError(
                "Medtrum login failed: HTTP " + std::to_string(responseCode), responseCode);
        } else {
            handleFailedAttempt();
        }

        client->end();
        return false;
    }

    std::string response = client->body();
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error && firstConnectionSuccess) {
        // Cut short or not from Medtrum: the login itself was not refused.
        DEBUG_PRINTF("Medtrum: unreadable login answer: %s", error.c_str());
        status = "login_failed";
        client->end();
        handleFailedAttempt();
        return false;
    }
    if (error || doc["res"].as<std::string>() != "OK") {
        status = "login_failed";
        std::string detail =
            doc["resdetail"].isNull() ? "Unknown error" : doc["resdetail"].as<std::string>();
        DisplayManager.showFatalError("Medtrum login failed: " + detail);
        client->end();
        sessionCookie = "";
        return false;
    }

    sessionCookie = client->header("Set-Cookie");

    if (sessionCookie == "") {
        status = "login_failed";
        DisplayManager.showFatalError("Medtrum login failed: No session cookie received");
        client->end();
        sessionCookie = "";
        return false;
    }
    client->end();
    return true;
}

// An answer that is cut short, or an error such as an expired session. Once the clock has been
// connected, the next poll logs in again instead of stopping for the message and a restart.
void BGSourceMedtrum::refuseAnswer(const std::string& message) {
    if (!firstConnectionSuccess) {
        DisplayManager.showFatalError(message);
        return;
    }
    DEBUG_PRINTLN(message);
    sessionCookie = "";
    handleFailedAttempt();
}

BG_TREND parseTrendFromGlucoseRate(int glucoseRate) {
    BG_TREND trend = BG_TREND::NONE;
    switch (glucoseRate) {
        case 0:
        case 8:
            trend = BG_TREND::FLAT;
            break;
        case 1:
            trend = BG_TREND::FORTY_FIVE_UP;
            break;
        case 2:
            trend = BG_TREND::SINGLE_UP;
            break;
        case 3:
            trend = BG_TREND::DOUBLE_UP;
            break;
        case 4:
            trend = BG_TREND::FORTY_FIVE_DOWN;
            break;
        case 5:
            trend = BG_TREND::SINGLE_DOWN;
            break;
        case 6:
            trend = BG_TREND::DOUBLE_DOWN;
            break;
        default:
            trend = BG_TREND::NONE;
            break;
    }
    return trend;
}

GlucoseReading BGSourceMedtrum::getCurrentGlucose(std::string& username, bool& ok) {
    GlucoseReading reading;
    ok = false;
    client->begin(MEDTRUM_MONITOR_URL);
    client->addHeader("DevInfo", "Android 12;Xiamoi vayu;Android 12");
    client->addHeader("AppTag", "v=1.2.70(112);n=eyfo;p=android");
    client->addHeader("User-Agent", "okhttp/3.5.0");
    client->addHeader("Cookie", sessionCookie);
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTLN("Cookie: " + sessionCookie);
#endif
    logNetworkAndMemoryStats("before", "Medtrum glucose");
    int responseCode = client->get();
    logNetworkAndMemoryStats("after", "Medtrum glucose");
    if (responseCode != HttpStatus::OK) {
        status = "get_glucose_failed";
        if (!firstConnectionSuccess) {
            showConnectionError(
                "Medtrum get glucose failed: HTTP " + std::to_string(responseCode), responseCode);
        } else {
            handleFailedAttempt();
            if (responseCode > 0) {
                // It may be the session: the next poll logs in again.
                sessionCookie = "";
            }
        }
        client->end();
        return reading;
    }
    std::string response = client->body();
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error || doc["res"].as<std::string>() != "OK") {
        status = "get_glucose_failed";
        std::string detail =
            doc["resdetail"].isNull() ? "Unknown error" : doc["resdetail"].as<std::string>();
        client->end();
        refuseAnswer("Medtrum get glucose failed: " + detail);
        return reading;
    }
    double glucose = doc["monitorlist"][0]["sensor_status"]["glucose"].as<double>();
    int glucoseRate = doc["monitorlist"][0]["sensor_status"]["glucoseRate"].as<int>();
    username = doc["monitorlist"][0]["username"].as<std::string>();
    unsigned long long glucoseTimestamp =
        doc["monitorlist"][0]["sensor_status"]["updateTime"].as<unsigned long long>();
    int glucosemgdl;
    if (glucose < 30.0) {
        glucosemgdl = (int)std::floor(glucose * MGDL_PER_MMOL + 0.5);
    } else {
        glucosemgdl = int(glucose);
    }

    auto trend = parseTrendFromGlucoseRate(glucoseRate);

    reading.sgv = glucosemgdl;
    reading.trend = trend;
    reading.epoch = glucoseTimestamp;
    client->end();
    WifiManager.failedAttempts = 0;
    ok = true;
    return reading;
}

std::list<GlucoseReading> BGSourceMedtrum::getHistory(
    const std::string& username, time_t from, time_t to, bool& ok) {
    std::list<GlucoseReading> readings;
    ok = false;
    char st[32], et[32];
    strftime(st, sizeof(st), "%Y-%m-%d%%20%H:%M:%S", gmtime(&from));
    strftime(et, sizeof(et), "%Y-%m-%d%%20%H:%M:%S", gmtime(&to));
    std::string url = std::string(MEDTRUM_HISTORY_URL) + "&st=" + st + "&et=" + et +
                      "&user_name=" + Url::encode(username);
    client->begin(url);
    client->addHeader("DevInfo", "Android 12;Xiamoi vayu;Android 12");
    client->addHeader("AppTag", "v=1.2.70(112);n=eyfo;p=android");
    client->addHeader("User-Agent", "okhttp/3.5.0");
    client->addHeader("Cookie", sessionCookie);
    logNetworkAndMemoryStats("before", "Medtrum history");
    int responseCode = client->get();
    logNetworkAndMemoryStats("after", "Medtrum history");
    if (responseCode != HttpStatus::OK) {
        status = "get_history_failed";
        handleFailedAttempt();
        if (responseCode > 0) {
            // It may be the session: the next poll logs in again.
            sessionCookie = "";
        }
        client->end();
        return readings;
    }
    std::string response = client->body();
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, response);
    if (error || doc["res"].as<std::string>() != "OK") {
        status = "get_history_failed";
        std::string detail =
            doc["resdetail"].isNull() ? "Unknown error" : doc["resdetail"].as<std::string>();
        client->end();
        refuseAnswer("Medtrum get history failed: " + detail);
        return readings;
    }
    for (JsonVariant entry : doc["data"].as<JsonArray>()) {
        unsigned long long ts = entry[1].as<unsigned long long>();
        double g = entry[3].as<double>();
        int mgdl;
        if (g < 30.0)
            mgdl = (int)std::floor(g * MGDL_PER_MMOL + 0.5);
        else
            mgdl = int(g);
        GlucoseReading r;
        r.sgv = mgdl;
        r.trend = BG_TREND::NONE;
        r.epoch = ts;
        readings.push_back(r);
    }
    client->end();
    ok = true;
    return readings;
}

void BGSourceMedtrum::updateReadings(GlucoseReadings& readings) {
    // Only login if not already logged in
    if (!isLoggedIn()) {
        if (!login()) {
            return;
        }
    }

    // Get current glucose
    std::string username;
    bool ok = false;
    GlucoseReading currentReading = getCurrentGlucose(username, ok);
    if (!ok) {
        return;
    }

    // From here on there is a reading to show, so a failed history request is not worth an error.
    firstConnectionSuccess = true;

    // Determine if we need to fetch history
    bool needHistory = historyFailures > 0 && historyFailures <= MAX_HISTORY_RETRIES;
    unsigned long long lastEpoch = readings.size() > 0 ? readings.back().epoch : 0;
    if (readings.size() == 0 || (currentReading.epoch - lastEpoch) > 5 * 60) {
        needHistory = true;
        if (historyFailures == 0) {
            // Otherwise an earlier gap is still open, and the request starts from there.
            historySince = lastEpoch;
        }
        historyFailures = 0;
    }

    std::list<GlucoseReading> newReadings;

    if (needHistory) {
        // we will cycle through getting history in pirces of 1h unles we fill the gap
        // We create an array of intervals to fetch and call getHistory for each interval
        unsigned long long oldestKept = currentReading.epoch - BG_BACKFILL_SECONDS;
        time_t from = std::max(historySince, oldestKept) + 1;
        time_t to = from + 60 * 60;  // 1 hour intervals
        time_t now = System::now();
        // A reading can be a little ahead of the clock's time, and nothing is asked for past it.
        while (from < currentReading.epoch && from < now) {
            if (to > now) {
                to = now;
            }
            std::list<GlucoseReading> intervalReadings = getHistory(username, from, to, ok);
            if (!ok) {
                break;
            }
            newReadings.insert(newReadings.end(), intervalReadings.begin(), intervalReadings.end());
            historySince = to;
            from = to + 1;
            to = from + 60 * 60;
        }
        // What is missing is requested again at the next poll.
        historyFailures = ok ? 0 : historyFailures + 1;
    }

    newReadings.push_back(currentReading);

    // Readings the clock already has are left out.
    readings.addAll(newReadings);
#ifdef DEBUG_BG_SOURCE
    DEBUG_PRINTF(
        "Existing readings: %zu, history requests failed in a row: %d", readings.size(),
        historyFailures);
#endif

    status = "connected";
}
