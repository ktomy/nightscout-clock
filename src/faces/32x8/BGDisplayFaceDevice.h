#ifndef BGDISPLAYFACEDEVICE_H
#define BGDISPLAYFACEDEVICE_H

#include "faces/BGDisplayFaceDeviceBase.h"

// Base of the faces that show the age and the battery of one device.
class BGDisplayFaceDevice : public BGDisplayFaceDeviceBase {
protected:
    static const int ICON_WIDTH = 7;

    // An icon ICON_WIDTH wide, the age beside it, and the battery as a bar in the bottom row.
    void showDevice(
        const uint8_t icon[], int iconHeight, const DeviceAge& age, const DeviceBattery& battery,
        bool old) const;
};

#endif  // BGDISPLAYFACEDEVICE_H
