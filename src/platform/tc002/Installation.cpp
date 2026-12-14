#include "platform/tc002/Installation.h"

#include <fcntl.h>
#include <mtd/mtd-user.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

#include "platform/System.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/Processes.h"
#include "platform/tc002/Slots.h"
#include "utilities/Sha.h"

namespace {
constexpr size_t PARTITION_SIZE = 8 * 1024 * 1024;
constexpr size_t ERASE_SIZE = 64 * 1024;
constexpr size_t KEPT_AT = PARTITION_SIZE / 2;
constexpr size_t NOTE_AT = KEPT_AT - ERASE_SIZE;
constexpr const char* MAGIC = "NSCLOCK KEPT 1\n";

std::string hexDigest(const std::string& data) {
    std::string text;
    for (const uint8_t byte : sha256(data)) {
        char digits[3];
        snprintf(digits, sizeof(digits), "%02x", byte);
        text += digits;
    }
    return text;
}

// Everything goes to the computer that runs install.py, line by line.
int fail(const char* reason) {
    printf("FAILED: %s\n", reason);
    return 1;
}

void report(const char* step) {
    printf("%s\n", step);
    fflush(stdout);
}

class Partition {
public:
    ~Partition() {
        if (file >= 0) {
            close(file);
        }
    }

    // Finds the partition by its name, and makes sure that it is the one this firmware knows.
    bool open() {
        std::string table;
        Files::read("/proc/mtd", table);
        std::istringstream lines(table);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.find("\"res\"") != std::string::npos) {
                file = ::open(
                    ("/dev/mtd/" + line.substr(0, line.find(':'))).c_str(), O_RDWR | O_SYNC | O_CLOEXEC);
            }
        }
        mtd_info_user info;
        return file >= 0 && ioctl(file, MEMGETINFO, &info) == 0 && info.size == PARTITION_SIZE &&
               info.erasesize == ERASE_SIZE;
    }
    std::string read(size_t at, size_t size) const {
        std::string data(size, '\0');
        size_t done = 0;
        while (done < size) {
            const ssize_t got = pread(file, &data[done], size - done, static_cast<off_t>(at + done));
            if (got <= 0) {
                return "";
            }
            done += static_cast<size_t>(got);
        }
        return data;
    }
    // Block by block, each read back, and again when that does not match.
    bool write(size_t at, const std::string& data) const {
        for (size_t done = 0; done < data.size(); done += ERASE_SIZE) {
            std::string block = data.substr(done, ERASE_SIZE);
            block.resize(ERASE_SIZE, '\xFF');
            bool ok = false;
            for (int attempt = 0; attempt < 3 && !ok; attempt++) {
                ok = read(at + done, ERASE_SIZE) == block || writeBlock(at + done, block);
            }
            if (!ok) {
                return false;
            }
        }
        return true;
    }

private:
    bool writeBlock(size_t at, const std::string& block) const {
        erase_info_user area = {static_cast<uint32_t>(at), ERASE_SIZE};
        return ioctl(file, MEMERASE, &area) == 0 &&
               pwrite(file, block.data(), block.size(), static_cast<off_t>(at)) ==
                   static_cast<ssize_t>(block.size()) &&
               read(at, ERASE_SIZE) == block;
    }

    int file = -1;
};

// The size that a squashfs file system gives in its first block; 0 when it is none.
size_t squashfsSize(const std::string& start) {
    uint64_t size = 0;
    if (start.compare(0, 4, "hsqs") == 0 && start.size() >= 48) {
        memcpy(&size, start.data() + 40, sizeof(size));
    }
    return static_cast<size_t>(std::min<uint64_t>(size, PARTITION_SIZE + 1));
}

// The file system that was there before NSClock, or an empty text.
std::string readKept(const Partition& partition) {
    const std::string note = partition.read(NOTE_AT, ERASE_SIZE);
    if (note.compare(0, strlen(MAGIC), MAGIC) != 0) {
        return "";
    }
    const std::string digest = note.substr(strlen(MAGIC), 64);
    const size_t size = squashfsSize(partition.read(KEPT_AT, ERASE_SIZE));
    const std::string kept = size > 0 && size <= KEPT_AT ? partition.read(KEPT_AT, size) : "";
    return !kept.empty() && hexDigest(kept) == digest ? kept : "";
}

bool keepCurrent(const Partition& partition) {
    const size_t size = squashfsSize(partition.read(0, ERASE_SIZE));
    const std::string current = size > 0 && size <= KEPT_AT ? partition.read(0, size) : "";
    // The note comes last, when the copy is complete.
    return !current.empty() && partition.write(KEPT_AT, current) &&
           partition.write(NOTE_AT, MAGIC + hexDigest(current) + "\n");
}

// The connection to the computer can end at any moment, which must not end this program.
void detach() {
    signal(SIGHUP, SIG_IGN);
    setsid();
}

// Nothing may use /res while it changes.
bool releasePartition() {
    Processes::setProperty("ctl.stop", "zkswe");
    for (int i = 0; i < 50; i++) {
        if (umount("/res") == 0 || umount2("/res", MNT_DETACH) == 0) {
            return true;
        }
        std::string mounts;
        if (Files::read("/proc/mounts", mounts) && mounts.find(" /res ") == std::string::npos) {
            return true;
        }
        System::delay(100);
    }
    return false;
}

int replace(const Partition& partition, const std::string& image) {
    report("Writing...");
    if (!partition.write(0, image)) {
        return fail("writing the flash failed; do not switch the clock off, and try again");
    }
    report("DONE, the clock restarts");
    sync();
    // The answer has to reach the computer.
    System::delay(500);
    reboot(RB_AUTOBOOT);
    return 0;
}
}  // namespace

int Installation::install(const std::string& image, const std::string& digest) {
    detach();
    std::string data;
    Partition partition;
    if (!Files::read(image, data) || hexDigest(data) != digest) {
        return fail("the file system did not arrive as it was sent");
    }
    if (squashfsSize(data) == 0 || squashfsSize(data) > data.size()) {
        return fail("this is not a file system for the clock");
    }
    if (data.size() > NOTE_AT) {
        return fail("the file system is too big");
    }
    if (!partition.open()) {
        return fail("this is not a TC002 as this version of NSClock knows it");
    }
    // A copy from an earlier installation stays, unless another firmware was installed since then. With
    // nothing in /res, the last installation was interrupted.
    const bool hasOther = Files::exists("/res/lib") && !Files::exists("/res/bin/nsclock");
    const bool isKept = !hasOther && !readKept(partition).empty();
    if (!releasePartition()) {
        return fail("the clock's current firmware does not let go of its files");
    }
    if (!isKept) {
        report("Keeping a copy of the current firmware...");
        if (!keepCurrent(partition)) {
            return fail("the current firmware could not be kept in the clock");
        }
    }
    // The installed firmware starts, not an older update.
    Processes::run({"/bin/busybox", "rm", "-r", Slots::DIRECTORY});
    return replace(partition, data);
}

int Installation::restore() {
    detach();
    Partition partition;
    if (!partition.open()) {
        return fail("this is not a TC002 as this version of NSClock knows it");
    }
    const std::string kept = readKept(partition);
    if (kept.empty()) {
        return fail("the clock has no copy of an earlier firmware");
    }
    if (!releasePartition()) {
        return fail("the clock's current firmware does not let go of its files");
    }
    return replace(partition, kept);
}
