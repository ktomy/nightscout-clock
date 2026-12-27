#ifndef BGDISPLAYFACEVALUEANDAGE_H
#define BGDISPLAYFACEVALUEANDAGE_H

#include "BGDisplayFaceTextBase.h"
#include "BGDisplayFaceWithAge.h"
#include "BGSource.h"

class BGDisplayFaceValueAndAge : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    bool ticksEverySecond() const override;
};

#endif
