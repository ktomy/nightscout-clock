#ifndef PLATFORM_FIRMWARESLOTS_H
#define PLATFORM_FIRMWARESLOTS_H

#include <cstddef>
#include <cstdint>

// The two places firmware can be in: the one running, and the other one, which takes an update and
// keeps the previous firmware for going back.
namespace FirmwareSlots {
enum class OtherFirmware {
    NONE,     // empty, or not a complete firmware
    WORKING,  // can be started
    FAILED    // complete, but did not start when it was tried
};
// Checks the whole firmware in the other slot, which takes a moment.
OtherFirmware checkOther();
// Reads up to `size` bytes of the other slot from `offset` into `buffer`, and returns how many it read:
// fewer at the end of the slot, and 0 after it or when the slot cannot be read.
size_t readOther(size_t offset, uint8_t* buffer, size_t size);

// Writing an update into the other slot. On failure error() says why, as a constant text for the user.
// The other slot starts only after endUpdate() has checked the complete firmware.
bool beginUpdate(size_t size);
bool writeUpdate(const uint8_t* data, size_t size);
size_t missingBytes();
bool endUpdate();
void abandonUpdate();
const char* error();

// Makes the other slot's firmware the one that starts next.
bool selectOther();
// Tells the system that the running firmware works. Until then a restart returns to the previous one.
// Returns false when it could not be recorded; true also when there was nothing to record.
bool confirmRunning();
// Runs `callback` before every restart that the firmware makes itself, but not after a crash.
void beforeRestart(void callback());
// Restarts after `ms`, whatever the main loop is doing.
void restartAfter(uint32_t ms);
}  // namespace FirmwareSlots

#endif
