#ifndef BGDISPLAYFACERACECAR_H
#define BGDISPLAYFACERACECAR_H

#include "enums.h"
#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

// A race car speeds toward the value: speed lines in the glucose color stream past, the road slides back
// and the wheels spin. When data is old the whole race stops, drawn faded in the old-data color.
class BGDisplayFaceRaceCar : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    unsigned long getAnimationStepMillis() override;
    void showAnimationFrame(const GlucoseReadings& readings, unsigned long frame) override;

private:
    void drawRace(int sgv, bool dataIsOld, unsigned long frame);
    void putRacePixel(int x, int y, uint16_t color, bool dataIsOld);
};

#endif  // BGDISPLAYFACERACECAR_H
