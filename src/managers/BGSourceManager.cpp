#include "managers/BGSourceManager.h"

#include <new>

#include "managers/ServerManager.h"

// Define the static getInstance method
BGSourceManager_& BGSourceManager_::getInstance() {
    static BGSourceManager_ instance;
    return instance;
}

// Define the constructor
BGSourceManager_::BGSourceManager_() {}

// Define the destructor
BGSourceManager_::~BGSourceManager_() {}

// Define the extern variable
BGSourceManager_& bgSourceManager = BGSourceManager_::getInstance();

void BGSourceManager_::setup(BG_SOURCE bgSourceType) {
    switch (bgSourceType) {
        case BG_SOURCE::NIGHTSCOUT:
            bgSource = new BGSourceNightscout();
            break;
        case BG_SOURCE::DEXCOM:
            bgSource = new BGSourceDexcom();
            break;
        case BG_SOURCE::API:
            bgSource = new BGSourceApi();
            break;
        case BG_SOURCE::LIBRELINKUP:
            bgSource = new BGSourceLibreLinkUp();
            break;
        case BG_SOURCE::MEDTRONIC:
            bgSource = new BGSourceMedtronic();
            break;
        case BG_SOURCE::MEDTRUM:
            bgSource = new BGSourceMedtrum();
            break;
        default:
            // None chosen, as in the factory settings, or one this firmware does not know.
            DEBUG_PRINTLN("BGSourceManager_::setup: no data source: " + toString(bgSourceType));
            bgSource = new BGSourceNone();
            bgSourceType = BG_SOURCE::NO_SOURCE;
    }
    bgSource->setup();
    currentSourceType = bgSourceType;
}

void BGSourceManager_::addRoutes(WebServer& web) {
    if (bgSource != nullptr) {
        bgSource->addRoutes(web);
    }
}

void BGSourceManager_::end() {
    if (bgSource != nullptr) {
        bgSource->end();
    }
}

void BGSourceManager_::tick() {
    if (bgSource->isStopped()) {
        return;
    }
    try {
        bgSource->tick();
    } catch (const std::bad_alloc&) {
        // Such as for a large answer: the next poll can work, so it is no reason to crash.
        DEBUG_PRINTLN("Out of memory in the data source");
        bgSource->abandonRequest();
    }
    const auto& readings = bgSource->getGlucoseData();
    latestReading = readings.empty() ? GlucoseReading{0, BG_TREND::NONE, 0} : readings.back();
}

bool BGSourceManager_::hasNewData(unsigned long long epochToCompare) {
    return bgSource->hasNewData(epochToCompare);
}

const GlucoseReadings& BGSourceManager_::getGlucoseData() { return bgSource->getGlucoseData(); }

const DeviceValues& BGSourceManager_::getDeviceValues() const { return bgSource->getDeviceValues(); }
