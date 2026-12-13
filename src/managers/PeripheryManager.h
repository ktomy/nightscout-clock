#ifndef PeripheryManager_h
#define PeripheryManager_h

#include <string>

class PeripheryManager_ {
public:
    static PeripheryManager_& getInstance();
    void setup();
    void tick();
    void playRTTTLString(const std::string& rtttl);
    // Whether the middle button was held while the clock started, which asks for a factory reset.
    bool isButtonSelectPressed() const;
    // Call first in the start-up, before anything that takes time.
    void readButtonsAtStart();

private:
    PeripheryManager_() = default;
    bool selectHeldAtStart = false;
};

extern PeripheryManager_& PeripheryManager;
#endif
