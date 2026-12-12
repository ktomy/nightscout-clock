#ifndef DeviceValuesSchedule_h
#define DeviceValuesSchedule_h

// This header stays free of Arduino dependencies so that test/ can compile it on the host.

// Decides when the Nightscout source requests the DeviceValues: in the pass of the main loop after one
// that received readings. The display and the alarms then already have the new reading when a slow
// answer holds up the loop.
class DeviceValuesSchedule {
public:
    static const unsigned long long INTERVAL_SECONDS = 5 * 60;

    // To be called after each readings request.
    void readingsRequested(bool succeeded) { waiting = succeeded; }

    // To be called at the start of each pass. Returns true when the request should be made now, which
    // also starts the interval, so a failed request is not repeated sooner.
    bool takeDue(bool inUse, unsigned long long nowEpoch) {
        if (!waiting) {
            return false;
        }
        waiting = false;
        if (!inUse || nowEpoch < lastRequestEpoch + INTERVAL_SECONDS) {
            return false;
        }
        lastRequestEpoch = nowEpoch;
        return true;
    }

private:
    bool waiting = false;
    unsigned long long lastRequestEpoch = 0;
};

#endif
