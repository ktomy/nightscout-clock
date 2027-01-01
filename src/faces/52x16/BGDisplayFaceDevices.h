#ifndef BGDISPLAYFACEDEVICES_H
#define BGDISPLAYFACEDEVICES_H

#include "faces/52x16/BGDisplayFaceText.h"
#include "faces/BGDisplayFaceDeviceBase.h"
#include "utilities/Common.h"

// The clock's battery as a number and ten steps, and how long the clock has been running. Disabled by
// default; enable it in the web UI when needed.
class BGDisplayFaceBatteryUptime : public BGDisplayFaceText {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
};

// Base of the faces that show the age of one device beside its picture, over its battery.
class BGDisplayFaceDevice : public BGDisplayFaceDeviceBase {
protected:
    void drawDevice(DeviceAge age, DeviceBattery battery, bool old) const;
    // A part of the device's picture, from the font deviceIcons.
    static void drawIcon(char part, uint16_t color, int x = 0, int y = 0);
};

// The sensor's age and the battery of the phone or other uploader.
class BGDisplayFaceSensor : public BGDisplayFaceDevice {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

// The cannula's age, or the insulin's, and the pump's battery.
class BGDisplayFacePump : public BGDisplayFaceDevice {
protected:
    void showValues(const DeviceValues& values, bool old) const override;
};

// Active insulin in units and active carbs in grams.
class BGDisplayFaceIobCob : public BGDisplayFaceDevice {
protected:
    void showValues(const DeviceValues& values, bool old) const override;

private:
    // The icon at x, and the amount after it, in the digits of the layout.
    void drawIconAndAmount(
        char icon, uint16_t color, string text, bool missing, int x, int layout, bool old) const;
};

#endif
