#ifndef BGDISPLAYFACESIMPLEDARK_H
#define BGDISPLAYFACESIMPLEDARK_H

#include "faces/32x8/BGDisplayFaceTextBase.h"
#include "sources/BGSource.h"

// Simple for a dark room: the number in one configured color, the glucose range color on the
// trend arrow, and no age bars.
class BGDisplayFaceSimpleDark : public BGDisplayFaceTextBase {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;

protected:
    // Draws the number at the face's placement, font and color, and the trend arrow, as every dark face
    // does.
    void showDarkReading(
        const GlucoseReading& reading, bool dataIsOld, int16_t x, int16_t y, TEXT_ALIGNMENT alignment,
        FONT_TYPE font, DISPLAY_COLOR numberColor) const;
};

#endif
