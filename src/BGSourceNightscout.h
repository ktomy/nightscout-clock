#ifndef BGSOURCENIGHTSCOUT_H
#define BGSOURCENIGHTSCOUT_H

#include <LCBUrl.h>

#include "BGSource.h"

class BGSourceNightscout : public BGSource {
public:
private:
    void updateReadings(String baseUrl, String apiKey, bool simplifiedApi, GlucoseReadings& readings);
    std::list<GlucoseReading> retrieveReadings(
        String baseUrl, String apiKey, bool simplifiedApi, unsigned long long lastReadingEpoch,
        unsigned long long readingToEpoch, int numberOfvalues);
    bool requestFailed = false;
    void updateReadings(GlucoseReadings& readings) override;
    // Requests the sensor, pump, insulin and carbs values if a face shows them and they are due.
    // Readings matter more: a failure only leaves the values as they are until the next request is due.
    void updateDeviceValues(const String& baseUrl, const String& apiKey);
    unsigned long long lastDeviceValuesEpoch = 0;
    LCBUrl prepareUrl(
        String baseUrl, unsigned long long readingSinceEpoch, unsigned long long readingToEpoch,
        int numberOfvalues, bool simplifiedApi);
    int initiateCall(LCBUrl url, bool ssl, String apiKey);
};

#endif  // BGSOURCENIGHTSCOUT_H
