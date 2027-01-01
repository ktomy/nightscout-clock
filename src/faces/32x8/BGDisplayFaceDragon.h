#ifndef BGDISPLAYFACEDRAGON_H
#define BGDISPLAYFACEDRAGON_H

#include "enums.h"
#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

// A little dragon breathing fire at the glucose value in the glucose colors while the reading is fresh.
// When data is old the fire is out and the dragon is drawn faded in the old-data color.
class BGDisplayFaceDragon : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;

private:
    void drawDragon(bool dataIsOld);
    void drawFlame(int sgv, unsigned long frame);
};

#endif  // BGDISPLAYFACEDRAGON_H
