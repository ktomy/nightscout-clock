#ifndef BGDISPLAYFACEPUMP_H
#define BGDISPLAYFACEPUMP_H

#include "faces/BGDisplayFaceDeviceBase.h"

// The cannula's age, or the insulin's, and the pump's battery.
class BGDisplayFacePump : public BGDisplayFaceDeviceBase {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

#endif  // BGDISPLAYFACEPUMP_H
