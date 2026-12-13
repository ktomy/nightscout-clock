#ifndef BGDISPLAYFACESENSOR_H
#define BGDISPLAYFACESENSOR_H

#include "faces/BGDisplayFaceDeviceBase.h"

// The sensor's age and the battery of the phone or other uploader.
class BGDisplayFaceSensor : public BGDisplayFaceDeviceBase {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

#endif  // BGDISPLAYFACESENSOR_H
