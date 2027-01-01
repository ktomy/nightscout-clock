#ifndef BGDISPLAYFACEVALUEANDDIFF_H
#define BGDISPLAYFACEVALUEANDDIFF_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "faces/BGDisplayFaceWithAge.h"
#include "sources/BGSource.h"
#include "utilities/Common.h"

class BGDisplayFaceValueAndDiff : public BGDisplayFaceTextBase, public BGDisplayFaceWithAge {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;

private:
    string getDiff(const GlucoseReadings& readings) const;
};

#endif
