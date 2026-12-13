#ifndef BGSOURCENIGHTSCOUT_H
#define BGSOURCENIGHTSCOUT_H

#include "sources/BGSource.h"
#include "sources/DeviceValuesSchedule.h"
#include "utilities/Url.h"

class BGSourceNightscout : public BGSource {
public:
    void tick() override;

private:
    void updateReadings(
        const std::string& baseUrl, const std::string& apiKey, bool simplifiedApi,
        GlucoseReadings& readings);
    std::list<GlucoseReading> retrieveReadings(
        const std::string& baseUrl, const std::string& apiKey, bool simplifiedApi,
        unsigned long long lastReadingEpoch, unsigned long long readingToEpoch, int numberOfvalues);
    bool requestFailed = false;
    void updateReadings(GlucoseReadings& readings) override;
    // Requests the sensor, pump, insulin and carbs values. Readings matter more: a failure only leaves
    // the values as they are until the next request is due.
    void updateDeviceValues();
    DeviceValuesSchedule deviceValuesSchedule;
    Url prepareUrl(
        const std::string& baseUrl, unsigned long long readingSinceEpoch,
        unsigned long long readingToEpoch, int numberOfvalues, bool simplifiedApi);
    int initiateCall(const Url& url, const std::string& apiKey);
};

#endif  // BGSOURCENIGHTSCOUT_H
