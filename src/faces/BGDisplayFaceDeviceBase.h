#ifndef BGDISPLAYFACEDEVICEBASE_H
#define BGDISPLAYFACEDEVICEBASE_H

#include "faces/BGDisplayFace.h"
#include "readings/DeviceValues.h"

// Base of the faces that show the data source's DeviceValues instead of glucose. They are meant as stops
// in a rotation, off by default, and show dashes for what the data source does not have.
class BGDisplayFaceDeviceBase : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;
    bool showsDeviceValues() const override { return true; }

protected:
    static const int ICON_WIDTH = 7;
    // The colors of an icon's pixels: 1 white, 2 green, 3 cyan, 4 yellow.
    static const uint16_t ICON_PALETTE[];

    // `old` is true once the data source has not answered for as long as makes a reading old.
    virtual void showValues(const DeviceValues& values, bool old) const = 0;
    // An icon ICON_WIDTH wide, the age beside it, and the battery as a bar in the bottom row.
    void showDevice(
        const uint8_t icon[], int iconHeight, const DeviceAge& age, const DeviceBattery& battery,
        bool old) const;
    // The customer's low and urgent low glucose colors, as on the battery and uptime face.
    uint16_t getValueColor(DeviceLevel level, uint16_t okColor, bool old) const;

private:
    void showCurrentValues() const;
};

#endif  // BGDISPLAYFACEDEVICEBASE_H
