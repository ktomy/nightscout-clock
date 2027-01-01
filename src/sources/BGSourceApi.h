#ifndef BGSOURCEAPI_H
#define BGSOURCEAPI_H

#include <ArduinoJson.h>

#include <mutex>

#include "sources/BGSource.h"
#include "utilities/Common.h"

class BGSourceApi : public BGSource {
public:
    void tick() override;
    bool hasNewData(unsigned long long epoch) override;
    // Take effect in tick(), because the web server's task calls them while the main loop may be reading
    // the readings.
    void addReadings(const list<GlucoseReading>& readings);
    void clearReadings();

private:
    void setup() override;
    void addRoutes(WebServer& web) override;
    void updateReadings(GlucoseReadings& readings) override;
    void HandleEntriesPost(WebRequest& request, JsonVariant json);
    void handleEntriesDelete(WebRequest& request);
    bool hasNewDataFlag = false;

    std::mutex pendingMutex;
    list<GlucoseReading> pendingReadings;
    // Whether the readings the clock has go before the pending ones are added.
    bool pendingClear = false;
};

#endif  // BGSOURCEAPI_H
