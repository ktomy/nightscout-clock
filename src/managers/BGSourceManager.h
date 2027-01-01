#ifndef BGSOURCEMANAGER_H
#define BGSOURCEMANAGER_H

#include "enums.h"
#include "managers/DisplayManager.h"
#include "sources/BGSource.h"
#include "sources/BGSourceApi.h"
#include "sources/BGSourceDexcom.h"
#include "sources/BGSourceLibreLinkUp.h"
#include "sources/BGSourceMedtronic.h"
#include "sources/BGSourceMedtrum.h"
#include "sources/BGSourceNightscout.h"
#include "sources/BGSourceNone.h"
#include "utilities/Common.h"

class BGSourceManager_ {
public:
    static BGSourceManager_& getInstance();

    void setup(BG_SOURCE bgSource);
    // Adds the source's own routes to the web server; none before setup().
    void addRoutes(WebServer& web);
    void tick();
    // Stops the data source for good before a firmware update, whichever source it is (BGSource::end).
    // The clock restarts after the update, so nothing starts it again.
    void end();
    bool isStopped() const { return bgSource != nullptr && bgSource->isStopped(); }
    bool hasNewData(unsigned long long epochToCompare);
    const GlucoseReadings& getGlucoseData();
    const DeviceValues& getDeviceValues() const;
    // A copy of the newest reading, for the web server task: the readings change in the main loop.
    GlucoseReading getLatestReading() const { return latestReading; }
    BG_SOURCE getCurrentSourceType() const { return currentSourceType; }
    BGSource* getSource() const { return bgSource; }
    string getSourceStatus() const { return (bgSource) ? bgSource->getStatus() : "unknown"; }

private:
    BGSourceManager_();
    ~BGSourceManager_();

    BGSourceManager_(const BGSourceManager_&) = delete;
    BGSourceManager_& operator=(const BGSourceManager_&) = delete;
    BGSource* bgSource = nullptr;
    BG_SOURCE currentSourceType = BG_SOURCE::NO_SOURCE;
    unsigned long long lastPollEpoch = 0;
    GlucoseReading latestReading{0, BG_TREND::NONE, 0};
};

extern BGSourceManager_& bgSourceManager;  // Declare extern variable

#endif  // BGSOURCEMANAGER_H
