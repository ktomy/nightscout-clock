#ifndef BGDISPLAYFACESIMPLE_H
#define BGDISPLAYFACESIMPLE_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"

class BGDisplayFaceSimple : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

#endif
