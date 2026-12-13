#ifndef BGDISPLAYFACESENSOR_H
#define BGDISPLAYFACESENSOR_H

#include "faces/32x8/BGDisplayFaceDevice.h"

// The sensor's age and the battery of the phone or other uploader.
class BGDisplayFaceSensor : public BGDisplayFaceDevice {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

#endif  // BGDISPLAYFACESENSOR_H
