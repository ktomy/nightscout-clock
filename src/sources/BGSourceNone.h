#ifndef BGSOURCENONE_H
#define BGSOURCENONE_H

#include "sources/BGSource.h"

// The source of a clock whose settings choose none, as the factory settings do: it reads nothing,
// and asks for the settings page instead of restarting the clock, which would also drop the setup
// network that a phone may be using.
class BGSourceNone : public BGSource {
public:
    void setup() override;
    void tick() override;

private:
    void updateReadings(GlucoseReadings& readings) override {}
};

#endif  // BGSOURCENONE_H
