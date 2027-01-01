#ifndef PeripheryManager_h
#define PeripheryManager_h

#include "utilities/Common.h"

class PeripheryManager_ {
public:
    static PeripheryManager_& getInstance();
    void setup();
    void tick();
    void playRTTTLString(const string& rtttl);
    // Whether the middle button is down, and was when the clock started, which asks for a factory reset.
    // A short press during a restart does not.
    bool isSelectHeldSinceStart() const;
    // Call first in the start-up, before anything that takes time.
    void readButtonsAtStart();

private:
    PeripheryManager_() = default;
    bool selectHeldAtStart = false;
};

extern PeripheryManager_& PeripheryManager;
#endif
