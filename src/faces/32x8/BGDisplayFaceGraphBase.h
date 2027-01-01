#ifndef BGDISPLAYFACEGRAPHBASE_H
#define BGDISPLAYFACEGRAPHBASE_H

#include "faces/BGDisplayFace.h"
#include "sources/BGSource.h"

class BGDisplayFaceGraphBase : virtual public BGDisplayFace {
protected:
    void showGraph(
        uint8_t x_position, uint8_t length, uint16_t forMinutes, const GlucoseReadings& readings);
};

#endif  // BGDISPLAYFACEGRAPHBASE_H
