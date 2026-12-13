#ifndef BGSOURCEAPI_H
#define BGSOURCEAPI_H

#include <ArduinoJson.h>

#include "BGSource.h"

class BGSourceApi : public BGSource {
public:
    bool hasNewData(unsigned long long epoch) override;
    void addReadings(const std::list<GlucoseReading>& readings);
    void clearReadings();

private:
    void setup() override;
    void addRoutes(WebServer& web) override;
    void updateReadings(GlucoseReadings& readings) override;
    void HandleEntriesPost(WebRequest& request, JsonVariant json);
    void handleEntriesDelete(WebRequest& request);
    bool hasNewDataFlag = false;
};

#endif  // BGSOURCEAPI_H
