#include "managers/FirmwareUpdateManager.h"

#include <cstdlib>
#include <utility>

#include "globals.h"
#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "managers/WifiManager.h"
#include "platform/FirmwareSlots.h"
#include "platform/System.h"
#include "utilities/Common.h"

#ifdef DEBUG
#define FIRMWARE_KIND "debug"
#else
#define FIRMWARE_KIND "release"
#endif

// Every firmware that can be installed over the air carries this text, so an upload without it is not
// one: a random file, one for another clock, or an NSClock version from before updates, which expects
// another flash layout.
// It also names the version and kind, which is how the clock knows what its other slot holds.
#ifndef FIRMWARE_FAMILY
#define FIRMWARE_FAMILY "OTA"  // the Ulanzi TC001's, from when there was no other
#endif
#define MARKER_PREFIX "NSCLOCK-" FIRMWARE_FAMILY "-1:"
const char firmwareMarker[] __attribute__((used)) = MARKER_PREFIX VERSION ":" FIRMWARE_KIND;
// The prefix as a literal only inside sizeof, so the marker is its only copy in the firmware.
static constexpr size_t MARKER_PREFIX_LENGTH = sizeof(MARKER_PREFIX) - 1;
static constexpr size_t MARKER_TEXT_MAX = 47;

// The page asks to start, then has this long to begin the upload.
static constexpr uint32_t READY_TIMEOUT_MS = 60000;
// An upload that sends nothing for this long has stalled, for example because the page was closed.
static constexpr uint32_t STALL_TIMEOUT_MS = 15000;
// A newly installed firmware that runs this long, connected or in setup mode, is kept.
static constexpr uint32_t CONFIRM_AFTER_MS = 60000;
static constexpr uint32_t SUCCESS_SHOWN_MS = 2000;
static constexpr uint32_t FAILURE_SHOWN_MS = 3000;

FirmwareUpdateManager_& FirmwareUpdateManager_::getInstance() {
    static FirmwareUpdateManager_ instance;
    return instance;
}

FirmwareUpdateManager_& FirmwareUpdateManager = FirmwareUpdateManager_::getInstance();

// Advances a search for the marker's prefix by one byte; true when the prefix is complete. The
// prefix's first character appears nowhere else in it, so a mismatch can only restart the match.
static bool matchMarkerByte(size_t& matched, uint8_t byte) {
    if (byte == static_cast<uint8_t>(firmwareMarker[matched])) {
        matched++;
    } else {
        matched = byte == static_cast<uint8_t>(firmwareMarker[0]) ? 1 : 0;
    }
    if (matched == MARKER_PREFIX_LENGTH) {
        matched = 0;
        return true;
    }
    return false;
}

// Runs before a restart that the firmware chose, such as after a data source's login or a factory
// reset, which does not mean that the firmware fails. Not after a crash.
static void confirmBeforeRestart() { FirmwareUpdateManager.confirmRunningFirmware(); }

void FirmwareUpdateManager_::setup() {
    FirmwareSlots::beforeRestart(confirmBeforeRestart);
    findPreviousFirmware();
}

void FirmwareUpdateManager_::findPreviousFirmware() {
    // The other slot is empty after an install that erased the flash, and an update that failed leaves
    // a partial or corrupt firmware there.
    FirmwareSlots::OtherFirmware other = FirmwareSlots::checkOther();
    if (other == FirmwareSlots::OtherFirmware::NONE) {
        DEBUG_PRINTLN("The other firmware slot holds no complete firmware");
        return;
    }

    // Looks for "<prefix><version>:<kind>" and the zero that ends it.
    size_t matched = 0;
    bool inText = false;
    string text;
    vector<uint8_t> piece(4096);
    size_t offset = 0;
    bool found = false;
    while (!found) {
        size_t size = FirmwareSlots::readOther(offset, piece.data(), piece.size());
        if (size == 0) {
            break;
        }
        offset += size;
        for (size_t i = 0; i < size && !found; i++) {
            uint8_t byte = piece[i];
            if (!inText) {
                inText = matchMarkerByte(matched, byte);
                text.clear();
                continue;
            }
            if (byte != 0 && text.size() < MARKER_TEXT_MAX) {
                text += static_cast<char>(byte);
                continue;
            }
            inText = false;
            size_t colon = text.rfind(':');
            string kind;
            if (colon != string::npos) {
                kind = text.substr(colon + 1);
            }
            if (colon != 0 && (kind == "debug" || kind == "release")) {
                previousVersion = text.substr(0, colon);
                previousDebug = kind == "debug";
                found = true;
            }
        }
    }
    if (previousVersion.empty()) {
        return;
    }
    // A version that failed to start is not offered again, but the page warns before installing it.
    previousFailed = other == FirmwareSlots::OtherFirmware::FAILED;
    previousAvailable = !previousFailed;
    DEBUG_PRINTF(
        "The other firmware slot holds %s (%s)%s", previousVersion.c_str(),
        previousDebug ? "debug" : "release", previousFailed ? ", which failed to start" : "");
}

const char* FirmwareUpdateManager_::stateName(State state) {
    switch (state) {
        case State::IDLE:
            return "idle";
        case State::STOPPING:
            return "stopping";
        case State::READY:
            return "ready";
        case State::RECEIVING:
            return "receiving";
        case State::SUCCEEDED:
            return "succeeded";
        case State::FAILED:
            return "failed";
    }
    return "unknown";
}

static void startUpdate(WebRequest& request) { FirmwareUpdateManager.handleStart(request); }
static void getUpdateStatus(WebRequest& request) { FirmwareUpdateManager.handleStatusGet(request); }
static void receiveUpdate(
    WebRequest& request, size_t index, const uint8_t* data, size_t len, bool final) {
    FirmwareUpdateManager.handleUpload(request, index, data, len, final);
}
static void finishUpdate(WebRequest& request) { FirmwareUpdateManager.finishUploadRequest(request); }
static void getPrevious(WebRequest& request) { FirmwareUpdateManager.handlePreviousGet(request); }
static void goBackToPrevious(WebRequest& request) { FirmwareUpdateManager.handlePreviousPost(request); }

void FirmwareUpdateManager_::addRoutes(WebServer& web) {
    web.on("/api/update/start", HttpMethod::POST, startUpdate, RouteMatch::EXACT);
    web.on("/api/update/status", HttpMethod::GET, getUpdateStatus, RouteMatch::EXACT);
    // The firmware file, as a multipart upload, with its size in X-Update-Size.
    web.onUpload("/api/update", receiveUpdate, finishUpdate);
    web.on("/api/update/previous", HttpMethod::GET, getPrevious, RouteMatch::EXACT);
    web.on("/api/update/previous", HttpMethod::POST, goBackToPrevious, RouteMatch::EXACT);
}

// Stops the data source and shows UPDATE; the page polls /api/update/status until "ready".
void FirmwareUpdateManager_::handleStart(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    // Not after going back either: the upload would overwrite the slot the restart boots.
    State expected = State::IDLE;
    if (goingBack || !state.compare_exchange_strong(expected, State::STOPPING)) {
        request.send(
            409, "application/json",
            string("{\"status\": \"error\", \"state\": \"") + stateName(expected) + "\"}");
        return;
    }
    // A firmware that receives an update works. If this one is new and still unconfirmed, a failed
    // update must not make the bootloader return to the slot the update overwrites.
    confirmRunningFirmware();
    request.send(202, "application/json", "{\"status\": \"ok\", \"state\": \"stopping\"}");
}

void FirmwareUpdateManager_::handleStatusGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    State current = state;
    string body = string("{\"state\": \"") + stateName(current) + "\"";
    if (current == State::FAILED) {
        body += ", \"error\": \"" + failureText() + "\"";
    }
    body += "}";
    request.send(200, "application/json", body);
}

void FirmwareUpdateManager_::handlePreviousGet(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    string body = string("{\"available\": ") + (previousAvailable ? "true" : "false");
    if (previousAvailable || previousFailed) {
        body += string(", \"failed\": ") + (previousFailed ? "true" : "false");
        body += ", \"version\": \"" + previousVersion + "\", \"debug\": ";
        body += previousDebug ? "true" : "false";
    }
    body += "}";
    request.send(200, "application/json", body);
}

// Starts the firmware in the other slot, which is checked once more before it is selected.
void FirmwareUpdateManager_::handlePreviousPost(WebRequest& request) {
    if (!ServerManager.enforceAuthentication(request)) {
        return;
    }
    if (state != State::IDLE || !previousAvailable || goingBack) {
        request.send(
            409, "application/json", "{\"status\": \"error\", \"error\": \"no previous version\"}");
        return;
    }
    // While this firmware is unconfirmed, switching the boot slot would leave it recorded as one that
    // failed, and the newer version could not be chosen again.
    confirmRunningFirmware();
    if (!FirmwareSlots::selectOther()) {
        DEBUG_PRINTLN("The previous firmware could not be selected");
        request.send(
            409, "application/json",
            "{\"status\": \"error\", \"error\": \"the previous version is damaged\"}");
        return;
    }
    DEBUG_PRINTF("Going back to %s", previousVersion.c_str());
    request.send(200, "application/json", "{\"status\": \"ok\"}");
    // After the answer has gone out, and not from the main loop, which can be busy with a data source's
    // request for several seconds.
    goingBack = true;
    FirmwareSlots::restartAfter(1000);
}

void FirmwareUpdateManager_::handleUpload(
    WebRequest& request, size_t index, const uint8_t* data, size_t len, bool final) {
    if (index == 0) {
        // Only one upload, from a page that may change settings, once the source has stopped.
        if (!ServerManager.isAuthorized(request)) {
            return;
        }
        // Before RECEIVING is visible, or the main loop could compare it with an old time and declare
        // the upload stalled. A refused second upload sets it too, which only postpones a stall once.
        lastDataMs = System::millis();
        State expected = State::READY;
        if (!state.compare_exchange_strong(expected, State::RECEIVING)) {
            return;
        }
        uploadRequest = request.id();
        markerMatched = 0;
        markerFound = false;
        // The file's size, without the multipart framing around it. begin() refuses a file bigger than
        // the slot, and end() one that arrived shorter.
        long size = atol(request.header("X-Update-Size").c_str());
        if (size <= 0) {
            fail("the upload did not give the firmware's size");
            return;
        }
        DEBUG_PRINTF("Receiving firmware, %ld bytes", size);
        if (!FirmwareSlots::beginUpdate(static_cast<size_t>(size))) {
            fail("the update could not start", FirmwareSlots::error());
            return;
        }
    }
    if (request.id() != uploadRequest || state != State::RECEIVING) {
        return;
    }
    lastDataMs = System::millis();
    for (size_t i = 0; i < len && !markerFound; i++) {
        markerFound = matchMarkerByte(markerMatched, data[i]);
    }
    if (!FirmwareSlots::writeUpdate(data, len)) {
        fail("writing the firmware failed", FirmwareSlots::error());
        return;
    }
    if (!final) {
        return;
    }
    if (!markerFound) {
        FirmwareSlots::abandonUpdate();
        fail("this is not an NSClock firmware that supports updates");
        return;
    }
    if (FirmwareSlots::missingBytes() > 0) {
        FirmwareSlots::abandonUpdate();
        fail("the upload ended before the whole firmware arrived");
        return;
    }
    if (!FirmwareSlots::endUpdate()) {
        fail("the firmware did not pass its check", FirmwareSlots::error());
        return;
    }
    DEBUG_PRINTF("Firmware installed, %zu bytes", index + len);
    state = State::SUCCEEDED;
}

void FirmwareUpdateManager_::finishUploadRequest(WebRequest& request) {
    if (request.id() != uploadRequest) {
        if (!ServerManager.enforceAuthentication(request)) {
            return;
        }
        request.send(
            409, "application/json", "{\"status\": \"error\", \"error\": \"start the update first\"}");
        return;
    }
    if (state == State::SUCCEEDED) {
        request.send(200, "application/json", "{\"status\": \"ok\"}");
    } else {
        request.send(
            500, "application/json", "{\"status\": \"error\", \"error\": \"" + failureText() + "\"}");
    }
}

void FirmwareUpdateManager_::fail(const char* reason, const char* detail) {
    // Set before the state, which is what other code reads first.
    failureReason = reason;
    failureDetail = detail;
    state = State::FAILED;
    DEBUG_PRINTF("Firmware update failed: %s", failureText().c_str());
}

void FirmwareUpdateManager_::failIfStill(State current, const char* reason) {
    if (!state.compare_exchange_strong(current, State::FAILED)) {
        return;
    }
    // Set after the state here, so it cannot replace the reason of an upload that failed meanwhile. A
    // status request in between reads "unknown".
    failureReason = reason;
    failureDetail = nullptr;
    DEBUG_PRINTF("Firmware update failed: %s", reason);
}

string FirmwareUpdateManager_::failureText() {
    const char* reason = failureReason;
    const char* detail = failureDetail;
    string text = reason != nullptr ? reason : "unknown";
    if (detail != nullptr && detail[0] != '\0') {
        text += string(" (") + detail + ")";
    }
    return text;
}

void FirmwareUpdateManager_::showMessage(const char* text) {
    DisplayManager.setPower(true);
    DisplayManager.showMessage(text, COLOR_WHITE);
}

void FirmwareUpdateManager_::confirmRunningFirmware() {
    if (confirmed.exchange(true)) {
        return;
    }
    if (FirmwareSlots::confirmRunning()) {
        DEBUG_PRINTF("Firmware %s confirmed", VERSION);
    } else {
        DEBUG_PRINTF("Firmware %s could not be confirmed", VERSION);
    }
}

void FirmwareUpdateManager_::takeOverIfStarted() {
    if (!isActive()) {
        return;
    }
    // The caller may be the data source that tick() stops, which is safe only because control never
    // returns to it.
    while (true) {
        ServerManager.tick();
        WifiManager.tick();
        tick();
        System::delay(1);
    }
}

void FirmwareUpdateManager_::tick() {
    switch (state.load()) {
        case State::IDLE: {
            if (!confirmed && System::millis() > CONFIRM_AFTER_MS &&
                (WifiManager.isConnected || WifiManager.isInAPMode)) {
                confirmRunningFirmware();
            }
            return;
        }
        case State::STOPPING:
            // In the main loop, where the source runs, so it is not in the middle of a request.
            bgSourceManager.end();
            showMessage("UPDATE");
            readySinceMs = System::millis();
            state = State::READY;
            DEBUG_PRINTLN("Ready for the firmware upload");
            return;
        case State::READY:
            if (System::millis() - readySinceMs > READY_TIMEOUT_MS) {
                // Only if the upload has not started meanwhile.
                failIfStill(State::READY, "no upload arrived");
            }
            return;
        case State::RECEIVING: {
            // Read before System::millis(): the upload task updates it, and a value newer than the
            // System::millis() read would make the difference wrap around.
            uint32_t lastData = lastDataMs;
            if (System::millis() - lastData > STALL_TIMEOUT_MS) {
                // Only if the upload has not ended meanwhile, with its own outcome.
                failIfStill(State::RECEIVING, "the upload stalled");
            }
            return;
        }
        case State::SUCCEEDED:
            showMessage("SUCCESS");
            // Also lets the answer to the upload go out.
            System::delay(SUCCESS_SHOWN_MS);
            System::restart();
            return;
        case State::FAILED:
            // The other slot is not bootable: Update writes an image's first bytes last, and the boot
            // slot changes only when an upload is complete and checked.
            showMessage("FAILED");
            System::delay(FAILURE_SHOWN_MS);
            System::restart();
            return;
    }
}
