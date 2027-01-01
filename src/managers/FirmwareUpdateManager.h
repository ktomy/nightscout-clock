#ifndef FIRMWAREUPDATEMANAGER_H
#define FIRMWAREUPDATEMANAGER_H

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "platform/WebServer.h"
#include "utilities/Common.h"

// Installs firmware uploaded from the settings page into the slot that is not running, and boots the
// other slot when asked to go back. See /api/update* in addRoutes().
class FirmwareUpdateManager_ {
public:
    static FirmwareUpdateManager_& getInstance();

    // Call at the end of setup(): looks in the other slot for the firmware an update replaced, and
    // from then on confirms the running firmware before any restart the firmware itself makes.
    void setup();
    void addRoutes(WebServer& web);
    // Runs the update from the main loop: stops the data source, shows the progress, and restarts.
    // Outside an update it confirms a newly installed firmware once it has run for a minute.
    void tick();
    // True from the start request until the restart. The main loop then runs only the server and
    // this, so the display shows the update and nothing else uses the network.
    bool isActive() { return state != State::IDLE; }
    // For code that never returns to the main loop, such as the fatal-error screen: once an update
    // has started, runs it here, and does not return, because it ends with a restart.
    void takeOverIfStarted();
    // Tells the bootloader the running firmware works, so a restart does not return to the previous
    // one. tick() does this after a minute, and setup() makes every restart after boot do it, so only
    // a crash in the first minute, or a restart during setup(), goes back.
    void confirmRunningFirmware();

    // What its routes do.
    void handleStart(WebRequest& request);
    void handleStatusGet(WebRequest& request);
    void handlePreviousGet(WebRequest& request);
    void handlePreviousPost(WebRequest& request);
    void handleUpload(WebRequest& request, size_t index, const uint8_t* data, size_t len, bool final);
    void finishUploadRequest(WebRequest& request);

private:
    enum class State : uint8_t { IDLE, STOPPING, READY, RECEIVING, SUCCEEDED, FAILED };

    FirmwareUpdateManager_() = default;
    FirmwareUpdateManager_(const FirmwareUpdateManager_&) = delete;
    FirmwareUpdateManager_& operator=(const FirmwareUpdateManager_&) = delete;

    void findPreviousFirmware();
    // Both texts are constants, so the web server task and the main loop can set them without a lock.
    void fail(const char* reason, const char* detail = nullptr);
    // For the main loop's timeouts: fails only if the state is still `current`.
    void failIfStill(State current, const char* reason);
    string failureText();
    void showMessage(const char* text);
    static const char* stateName(State state);

    std::atomic<State> state{State::IDLE};
    uint32_t readySinceMs = 0;
    std::atomic<uint32_t> lastDataMs{0};
    // The upload being installed. Only compared, never used after its request ends.
    const void* uploadRequest = nullptr;
    size_t markerMatched = 0;
    bool markerFound = false;
    std::atomic<const char*> failureReason{nullptr};
    std::atomic<const char*> failureDetail{nullptr};

    std::atomic<bool> confirmed{false};
    // Set after going back, until the restart a timer makes once the answer is out.
    std::atomic<bool> goingBack{false};

    // The firmware in the other slot, found by setup(). One that failed to start is named but not
    // available.
    bool previousAvailable = false;
    bool previousFailed = false;
    string previousVersion;
    bool previousDebug = false;
};

extern FirmwareUpdateManager_& FirmwareUpdateManager;

#endif
