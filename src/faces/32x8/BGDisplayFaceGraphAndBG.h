// same as BGDisplayFaceGraph.h but with glucose value
#ifndef BGDISPLAYFACEGRAPHANDBG_H
#define BGDISPLAYFACEGRAPHANDBG_H

#include "faces/32x8/BGDisplayFaceGraphBase.h"
#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"

class BGDisplayFaceGraphAndBG : public BGDisplayFaceGraphBase,
                                public BGDisplayFaceTextBase,
                                public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
};

#endif  // BGDISPLAYFACEGRAPHANDBG_H
