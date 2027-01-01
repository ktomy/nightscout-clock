#ifndef BGDISPLAYFACENYANUNICORN_H
#define BGDISPLAYFACENYANUNICORN_H

#include "faces/32x8/BGDisplayFaceTextBase.h"

class BGDisplayFaceNyanUnicorn : public BGDisplayFaceTextBase {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) override;
    bool needsFrequentRefresh() override;
    unsigned long getFrequentRefreshIntervalMs() override;
    void onActivate() override;

private:
    void drawUnicorn(int16_t x, int16_t y, uint8_t frame);
    void drawNyanRainbow(int16_t startX, int16_t endX, uint8_t waveTick);
};

#endif
