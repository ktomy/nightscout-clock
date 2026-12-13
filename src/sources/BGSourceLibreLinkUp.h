#ifndef BGSOURCELIBRELINKUP_H
#define BGSOURCELIBRELINKUP_H

#include <map>
#include <mutex>
#include <string>

#include "managers/SettingsManager.h"
#include "sources/BGSource.h"

#define LIBRE_LINK_UP_VERSION "4.16.0"
#define LIBRE_LINK_UP_PRODUCT "llu.ios"
#define USER_AGENT                                                                              \
    "Mozilla/5.0 (iPhone; CPU OS 17_4.1 like Mac OS X) AppleWebKit/536.26 (KHTML, like Gecko) " \
    "Version/17.4.1 "                                                                           \
    "Mobile/10A5355d "                                                                          \
    "Safari/8536.25"

#define MAX_RETRY_COUNT 10
// Failures in a row on a kept connection before every request gets a new connection.
#define MAX_KEPT_CONNECTION_FAILURES 3

class AuthTicket {
public:
    AuthTicket() = default;
    AuthTicket(
        std::string token, unsigned long long expires, unsigned long long duration,
        std::string accountId)
        : token(token), expires(expires), duration(duration), accountId(accountId) {}
    std::string token;
    unsigned long long expires = 0;
    unsigned long long duration = 0;
    std::string accountId;
    std::string patientId;
};

class BGSourceLibreLinkUp : public BGSource {
public:
    void updateReadings(GlucoseReadings& readings) override;
    void setup() override;
    void addRoutes(WebServer& web) override;

private:
    int retryCount = 0;
    // See setup().
    bool keepConnection = true;
    int keptConnectionFailures = 0;
    // Graph requests that failed in a row since the last gap; the readings before it are missing.
    int historyFailures = 0;
    void closeConnection();
    void handlePatientsGet(WebRequest& request);
    int requestConnections(const std::string& url);
    void handleFailedRequest(const std::string& message, int responseCode);
    bool hasValidAuthentication();
    void deleteAuthTicket();
    AuthTicket login();
    AuthTicket authTicket;
    std::list<GlucoseReading> getReadings(unsigned long long lastReadingEpoch);
    GlucoseReading getLibreLinkUpConnection();
    std::string encodeSHA256(const std::string& toEncode);
    std::map<std::string, std::string> standardHeaders = {
        {"User-Agent", USER_AGENT},
        // {"Accept", "application/json"},
        {"Content-Type", "application/json;charset=UTF-8"},
        {"version", LIBRE_LINK_UP_VERSION},
        {"product", LIBRE_LINK_UP_PRODUCT}};
    std::map<std::string, std::string> libreEndpoints = {
        {"AE", "api-ae.libreview.io"},   {"AP", "api-ap.libreview.io"}, {"AU", "api-au.libreview.io"},
        {"CA", "api-ca.libreview.io"},   {"DE", "api-de.libreview.io"}, {"EU", "api-eu.libreview.io"},
        {"EU2", "api-eu2.libreview.io"}, {"FR", "api-fr.libreview.io"}, {"JP", "api-jp.libreview.io"},
        {"US", "api-us.libreview.io"},   {"LA", "api-la.libreview.io"}, {"RU", "api.libreview.ru"}};
    // The answer of /api/llu/patients, which the web server task reads while the main loop sets it.
    std::mutex patientsMutex;
    std::string patientsJson = "[]";
};

#endif  // BGSOURCELIBRELINKUP_H
