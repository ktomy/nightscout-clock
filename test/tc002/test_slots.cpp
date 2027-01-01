// Which firmware the launcher starts, and how updates change that.
#include <cstdlib>
#include <string>

#include "Test.h"
#include "platform/FirmwareSlots.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/Slots.h"
#include "utilities/Sha.h"

namespace {
std::string firmware(const std::string& content) {
    const std::string program =
        "\x7f"
        "ELF" +
        content;
    const auto digest = sha256(program);
    return program + Slots::MARK + std::string(digest.begin(), digest.end());
}

// What the launcher does.
char start() {
    const char slot = Slots::choose();
    setenv(Slots::RUNNING_VARIABLE, std::string(1, slot).c_str(), 1);
    return slot;
}

void setUp() {
    static const std::string installed = std::string(DATA_DIRECTORY) + "-installed";
    setenv(Slots::INSTALLED_PATH_VARIABLE, installed.c_str(), 1);
    CHECK(Files::write(installed, firmware("installed")));
    CHECK_EQUAL(std::system(("rm -rf " + std::string(Slots::DIRECTORY)).c_str()), 0);
    CHECK_EQUAL(start(), Slots::INSTALLED);
}

bool update(std::string file) {
    return FirmwareSlots::beginUpdate(file.size()) &&
           FirmwareSlots::writeUpdate(reinterpret_cast<const uint8_t*>(file.data()), file.size()) &&
           FirmwareSlots::endUpdate();
}
}  // namespace

TEST(updatesTakeTurnsInTheSlots) {
    setUp();
    CHECK(FirmwareSlots::checkOther() == FirmwareSlots::OtherFirmware::NONE);
    CHECK(update(firmware("1")));
    CHECK_EQUAL(start(), 'a');
    CHECK(FirmwareSlots::confirmRunning());
    CHECK_EQUAL(start(), 'a');
    // Before the second update, the one to go back to is the installed firmware.
    CHECK(FirmwareSlots::checkOther() == FirmwareSlots::OtherFirmware::WORKING);

    CHECK(update(firmware("2")));
    CHECK_EQUAL(start(), 'b');
    CHECK(FirmwareSlots::confirmRunning());
    std::string previous;
    uint8_t piece[1000];
    size_t read;
    while ((read = FirmwareSlots::readOther(previous.size(), piece, sizeof(piece))) > 0) {
        previous.append(reinterpret_cast<const char*>(piece), read);
    }
    CHECK_EQUAL(previous.substr(4, 1), "1");
    CHECK(FirmwareSlots::selectOther());
    CHECK_EQUAL(start(), 'a');
}

TEST(aFirmwareThatFailsIsNotStartedAgain) {
    setUp();
    CHECK(update(firmware("1")));
    CHECK_EQUAL(start(), 'a');
    // It crashes before it was confirmed.
    CHECK_EQUAL(start(), Slots::INSTALLED);
    CHECK_EQUAL(start(), Slots::INSTALLED);
    CHECK(FirmwareSlots::checkOther() == FirmwareSlots::OtherFirmware::FAILED);
    // The next one gets its chance.
    CHECK(update(firmware("2")));
    CHECK_EQUAL(start(), 'a');
    CHECK(FirmwareSlots::confirmRunning());
    CHECK_EQUAL(start(), 'a');
}

TEST(refusesADamagedFirmware) {
    setUp();
    std::string damaged = firmware("1");
    damaged[5] ^= 1;
    CHECK(!update(damaged));
    CHECK_EQUAL(std::string(FirmwareSlots::error()), "the file is damaged");
    CHECK(!update("not a program"));
    CHECK(!FirmwareSlots::beginUpdate(100 * 1024 * 1024));
    CHECK_EQUAL(start(), Slots::INSTALLED);

    // Also when it was damaged after it had been installed.
    CHECK(update(firmware("1")));
    CHECK_EQUAL(start(), 'a');
    CHECK(FirmwareSlots::confirmRunning());
    CHECK(Files::write(Slots::path(Slots::INSTALLED), "broken"));
    CHECK(!FirmwareSlots::selectOther());
    CHECK_EQUAL(start(), 'a');
}
