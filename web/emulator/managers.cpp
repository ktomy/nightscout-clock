// The parts of the managers left out of the preview that the display code calls: those for the network, the
// data sources and firmware updates.
#include <string>

#include "managers/BGSourceManager.h"
#include "managers/FirmwareUpdateManager.h"
#include "managers/ServerManager.h"
#include "serial/improv_consume.h"
#include "platform/System.h"
#include "readings.h"

GlucoseReadings previewReadings;

// There is no serial port to take WiFi credentials from, and there are no updates.
void checckForImprovWifiConnection() {}
FirmwareUpdateManager_& FirmwareUpdateManager_::getInstance() {
    static FirmwareUpdateManager_ instance;
    return instance;
}
FirmwareUpdateManager_& FirmwareUpdateManager = FirmwareUpdateManager_::getInstance();
void FirmwareUpdateManager_::takeOverIfStarted() {}

ServerManager_& ServerManager_::getInstance() {
    static ServerManager_ instance;
    return instance;
}
ServerManager_& ServerManager = ServerManager_::getInstance();
unsigned long ServerManager_::getUtcEpoch() { return static_cast<unsigned long>(System::now()); }
tm ServerManager_::getTimezonedTime() { return System::localTime(System::now()); }
bool ServerManager_::tryGetTimezonedTime(tm& timeinfo) {
    timeinfo = getTimezonedTime();
    return true;
}

BGSourceManager_::BGSourceManager_() = default;
BGSourceManager_::~BGSourceManager_() = default;
BGSourceManager_& BGSourceManager_::getInstance() {
    static BGSourceManager_ instance;
    return instance;
}
BGSourceManager_& bgSourceManager = BGSourceManager_::getInstance();
bool BGSourceManager_::hasNewData(unsigned long long epochToCompare) {
    return previewReadings.size() > 0 && previewReadings.back().epoch > epochToCompare;
}
const GlucoseReadings& BGSourceManager_::getGlucoseData() { return previewReadings; }

// The same sample at any time: a sensor 4d1h old, a cannula 2d5h old, and batteries that need no charging.
const DeviceValues& BGSourceManager_::getDeviceValues() const {
    static DeviceValues values;
    const unsigned long long now = ServerManager.getUtcEpoch();
    values.sensor.known = true;
    values.sensor.changedEpoch = now - 97 * 3600;
    values.cannula.known = true;
    values.cannula.changedEpoch = now - 53 * 3600;
    values.uploader.kind = BatteryKind::PERCENT;
    values.uploader.percent = 80;
    values.pump.kind = BatteryKind::PERCENT;
    values.pump.percent = 64;
    values.iob = 2.1f;
    values.cob = 30;
    values.updatedEpoch = now;
    return values;
}
