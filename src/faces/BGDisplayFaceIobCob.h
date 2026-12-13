#ifndef BGDISPLAYFACEIOBCOB_H
#define BGDISPLAYFACEIOBCOB_H

#include "faces/BGDisplayFaceDeviceBase.h"

// Active insulin in units and active carbs in grams.
class BGDisplayFaceIobCob : public BGDisplayFaceDeviceBase {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

#endif  // BGDISPLAYFACEIOBCOB_H
