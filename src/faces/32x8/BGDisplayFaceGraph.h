#ifndef BGDISPLAYFACEGRAPH_H
#define BGDISPLAYFACEGRAPH_H

#include "faces/32x8/BGDisplayFaceGraphBase.h"

class BGDisplayFaceGraph : public BGDisplayFaceGraphBase {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

#endif
