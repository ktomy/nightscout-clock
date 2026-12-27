

#ifndef BGSOURCEMEDTRUM_H
#define BGSOURCEMEDTRUM_H

#include <ArduinoJson.h>
#include <DisplayManager.h>
#include <ServerManager.h>
#include <SettingsManager.h>

#include "BGSource.h"

// Implements Medtrum Easy Follow glucose data source

class BGSourceMedtrum : public BGSource {
public:
    void updateReadings(GlucoseReadings& readings) override;
    void setup() override;

private:
    String sessionCookie;
    // Polls in a row whose history request failed, and the time after which readings are missing.
    int historyFailures = 0;
    unsigned long long historySince = 0;
    bool login();
    void refuseAnswer(const String& message);
    bool isLoggedIn() const { return sessionCookie != ""; }
    GlucoseReading getCurrentGlucose(String& username, bool& ok);
    std::list<GlucoseReading> getHistory(const String& username, time_t from, time_t to, bool& ok);
};

#endif  // BGSOURCEMEDTRUM_H
