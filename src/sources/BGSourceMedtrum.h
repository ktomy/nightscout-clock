

#ifndef BGSOURCEMEDTRUM_H
#define BGSOURCEMEDTRUM_H

#include <ArduinoJson.h>

#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "sources/BGSource.h"

// Implements Medtrum Easy Follow glucose data source

class BGSourceMedtrum : public BGSource {
public:
    void updateReadings(GlucoseReadings& readings) override;
    void setup() override;

private:
    std::string sessionCookie;
    // Polls in a row whose history request failed, and the time after which readings are missing.
    int historyFailures = 0;
    unsigned long long historySince = 0;
    bool login();
    void refuseAnswer(const std::string& message);
    bool isLoggedIn() const { return sessionCookie != ""; }
    GlucoseReading getCurrentGlucose(std::string& username, bool& ok);
    std::list<GlucoseReading> getHistory(const std::string& username, time_t from, time_t to, bool& ok);
};

#endif  // BGSOURCEMEDTRUM_H
