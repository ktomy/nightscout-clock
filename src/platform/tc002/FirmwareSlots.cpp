#include "platform/FirmwareSlots.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "platform/System.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/Restart.h"
#include "platform/tc002/Slots.h"
#include "utilities/Common.h"
#include "utilities/Sha.h"

// Two firmware files, and room to spare for the settings, on an 8 MB partition.
static const size_t MAX_SIZE = 3 * 1024 * 1024;

static int updateFile = -1;
static size_t updateMissing = 0;
static const char* updateError = "";

static char running() {
    const char* slot = getenv(Slots::RUNNING_VARIABLE);
    return slot != nullptr && slot[0] != '\0' ? slot[0] : Slots::INSTALLED;
}

static char updateSlot() { return running() == 'a' ? 'b' : 'a'; }

// The firmware to go back to. The installed one is there for as long as no second update has come.
static char otherSlot() {
    char slot = updateSlot();
    return running() != Slots::INSTALLED && !Files::exists(Slots::path(slot)) ? Slots::INSTALLED : slot;
}

static string updatePath() { return Slots::path(updateSlot()) + ".part"; }

static bool isComplete(string path) {
    string firmware;
    if (!Files::read(path, firmware) || firmware.size() <= Slots::TRAILER_SIZE ||
        firmware.compare(
            0, 4,
            "\x7f"
            "ELF") != 0) {
        return false;
    }
    string trailer = firmware.substr(firmware.size() - Slots::TRAILER_SIZE);
    firmware.resize(firmware.size() - Slots::TRAILER_SIZE);
    auto digest = sha256(firmware);
    return trailer.compare(0, Slots::MARK_SIZE, Slots::MARK) == 0 &&
           memcmp(trailer.data() + Slots::MARK_SIZE, digest.data(), digest.size()) == 0;
}

static bool select(char slot) {
    Slots::State state = Slots::read();
    state.previous = running();
    state.selected = slot;
    state.failed = state.failed == slot ? '-' : state.failed;
    state.trial = Slots::Trial::WAITING;
    return Slots::write(state);
}

FirmwareSlots::OtherFirmware FirmwareSlots::checkOther() {
    char slot = otherSlot();
    if (!isComplete(Slots::path(slot))) {
        return OtherFirmware::NONE;
    }
    return Slots::read().failed == slot ? OtherFirmware::FAILED : OtherFirmware::WORKING;
}

size_t FirmwareSlots::readOther(size_t offset, uint8_t* buffer, size_t size) {
    int file = open(Slots::path(otherSlot()).c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return 0;
    }
    ssize_t read = pread(file, buffer, size, static_cast<off_t>(offset));
    close(file);
    if (read < 0) {
        return 0;
    }
    return static_cast<size_t>(read);
}

bool FirmwareSlots::beginUpdate(size_t size) {
    abandonUpdate();
    if (size > MAX_SIZE) {
        updateError = "the file is too big";
        return false;
    }
    // There is room for two firmware files, not three.
    unlink(Slots::path(updateSlot()).c_str());
    Files::makeDirectory(Slots::DIRECTORY);
    updateFile = open(updatePath().c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0700);
    if (updateFile < 0) {
        updateError = "the storage cannot be written";
        return false;
    }
    updateMissing = size;
    updateError = "";
    return true;
}

bool FirmwareSlots::writeUpdate(const uint8_t* data, size_t size) {
    if (updateFile < 0 || size > updateMissing) {
        updateError = "the file is longer than announced";
        abandonUpdate();
        return false;
    }
    size_t done = 0;
    while (done < size) {
        ssize_t written = write(updateFile, data + done, size - done);
        if (written <= 0) {
            updateError = "the storage is full";
            abandonUpdate();
            return false;
        }
        done += static_cast<size_t>(written);
    }
    updateMissing -= size;
    return true;
}

size_t FirmwareSlots::missingBytes() { return updateMissing; }

bool FirmwareSlots::endUpdate() {
    if (updateFile < 0) {
        return false;
    }
    bool written = updateMissing == 0 && fsync(updateFile) == 0;
    close(updateFile);
    updateFile = -1;
    string path = Slots::path(updateSlot());
    if (!written || !isComplete(updatePath())) {
        updateError = "the file is damaged";
    } else if (rename(updatePath().c_str(), path.c_str()) != 0) {
        updateError = "the storage cannot be written";
    } else {
        Files::syncDirectory(Slots::DIRECTORY);
        if (select(updateSlot())) {
            return true;
        }
        updateError = "the new firmware cannot be selected";
    }
    unlink(updatePath().c_str());
    return false;
}

void FirmwareSlots::abandonUpdate() {
    if (updateFile >= 0) {
        close(updateFile);
        updateFile = -1;
        unlink(updatePath().c_str());
    }
}

const char* FirmwareSlots::error() { return updateError; }

bool FirmwareSlots::selectOther() {
    char slot = otherSlot();
    return isComplete(Slots::path(slot)) && select(slot);
}

bool FirmwareSlots::confirmRunning() {
    Files::write(Slots::STARTS_FILE, "0");
    Slots::State state = Slots::read();
    if (state.trial != Slots::Trial::RUNNING || state.selected != running()) {
        return true;
    }
    state.trial = Slots::Trial::OVER;
    return Slots::write(state);
}

void FirmwareSlots::beforeRestart(void callback()) { Restart::before(callback); }

static void restartLater(uint32_t ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    System::restart();
}

void FirmwareSlots::restartAfter(uint32_t ms) { std::thread(restartLater, ms).detach(); }
