#ifndef BGSOURCENIGHTSCOUT_H
#define BGSOURCENIGHTSCOUT_H

#include <LCBUrl.h>

#include "BGSource.h"
#include "DeviceValuesSchedule.h"

class BGSourceNightscout : public BGSource {
public:
    void tick() override;

private:
    void updateReadings(String baseUrl, String apiKey, bool simplifiedApi, GlucoseReadings& readings);
    std::list<GlucoseReading> retrieveReadings(
        String baseUrl, String apiKey, bool simplifiedApi, unsigned long long lastReadingEpoch,
        unsigned long long readingToEpoch, int numberOfvalues);
    bool requestFailed = false;
    void updateReadings(GlucoseReadings& readings) override;
    // Requests the sensor, pump, insulin and carbs values. Readings matter more: a failure only leaves
    // the values as they are until the next request is due.
    void updateDeviceValues();
    DeviceValuesSchedule deviceValuesSchedule;
    LCBUrl prepareUrl(
        String baseUrl, unsigned long long readingSinceEpoch, unsigned long long readingToEpoch,
        int numberOfvalues, bool simplifiedApi);
    int initiateCall(LCBUrl url, bool ssl, String apiKey);
};

#endif  // BGSOURCENIGHTSCOUT_H
