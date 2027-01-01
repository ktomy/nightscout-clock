#ifndef BGDISPLAYFACETEXTBASE_H
#define BGDISPLAYFACETEXTBASE_H

#include "faces/BGDisplayFace.h"
#include "sources/BGSource.h"
#include "utilities/Common.h"

class BGDisplayFaceTextBase : virtual public BGDisplayFace {
public:
    virtual void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const = 0;

protected:
    // Draws the arrow in freshColor, or in the old-data color once the data is old.
    void showTrendArrow(
        const GlucoseReading reading, int16_t x, int16_t y, bool dataIsOld,
        uint16_t freshColor = static_cast<uint16_t>(DISPLAY_COLOR::WHITE)) const;
    void showTrendVerticalLine(int x, BG_TREND trend, bool dataIsOld) const;
    void showReading(
        const GlucoseReading reading, int16_t x, int16_t y, TEXT_ALIGNMENT alignment, FONT_TYPE fontType,
        bool isOld = false) const;
    // Prints the reading in the current text color.
    void printReading(
        const GlucoseReading& reading, int16_t x, int16_t y, TEXT_ALIGNMENT alignment,
        FONT_TYPE font) const;
    uint16_t getColorByBGValue(const GlucoseReading& reading) const;
    string getPrintableReading(const int sgv, FONT_TYPE font) const;
    // How far HI or LOW in the large font moves in from where the widest value starts, so it sits in
    // that value's middle; 0 for any other reading.
    int16_t getLimitShift(int sgv, FONT_TYPE font) const;
};

#endif  // BGDISPLAYFACETEXTBASE_H
