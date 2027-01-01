#ifndef BGDISPLAYFACEPUMP_H
#define BGDISPLAYFACEPUMP_H

#include "faces/32x8/BGDisplayFaceDevice.h"

// The cannula's age, or the insulin's, and the pump's battery.
class BGDisplayFacePump : public BGDisplayFaceDevice {
protected:
    void showValues(DeviceValues values, bool old) override;
};

#endif  // BGDISPLAYFACEPUMP_H
