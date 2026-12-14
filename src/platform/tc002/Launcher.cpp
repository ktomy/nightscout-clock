// libzkgui.so: how the firmware starts. The clock's Linux system starts /bin/zkgui, which loads this
// library (data/tc002/EasyUI.cfg names it) and calls onEasyUIInit(). That replaces zkgui with the
// firmware. When the firmware ends for any reason, the system starts zkgui again.
#include <dlfcn.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

#include "platform/tc002/Files.h"
#include "platform/tc002/Processes.h"
#include "platform/tc002/Slots.h"

namespace {
// A firmware that worked once can still fail later, such as with settings it cannot handle. After this
// many starts in a row without a minute of work, the launcher tries the installed firmware, and then one
// that only joins the network, so that the clock can be installed again.
constexpr int STARTS_BEFORE_INSTALLED = 5;
constexpr int STARTS_BEFORE_NETWORK_ONLY = 10;

// The directory that this library's own "lib" directory is in: /res, or one in memory for a test.
std::string ownRoot() {
    Dl_info info;
    if (dladdr(reinterpret_cast<void*>(&ownRoot), &info) == 0) {
        return "/res";
    }
    const std::string library = info.dli_fname;
    const size_t lib = library.rfind("/lib/");
    return lib != std::string::npos ? library.substr(0, lib) : "/res";
}

void startFirmware() {
    std::string text;
    int starts = 0;
    const char* reason = "power-on";
    if (Files::read(Slots::STARTS_FILE, text)) {
        starts = atoi(text.c_str());
        reason = "a crash";
    }
    if (unlink(Slots::RESTART_FILE) == 0) {
        reason = "a software restart";
    }
    starts++;
    Files::write(Slots::STARTS_FILE, std::to_string(starts));

    const std::string installed = ownRoot() + "/bin/nsclock";
    setenv(Slots::INSTALLED_PATH_VARIABLE, installed.c_str(), 1);
    setenv(Slots::REASON_VARIABLE, reason, 1);

    const char slot = starts <= STARTS_BEFORE_INSTALLED ? Slots::choose() : Slots::INSTALLED;
    const char* option = starts <= STARTS_BEFORE_NETWORK_ONLY ? nullptr : "--network-only";
    Processes::closeInheritedFiles();
    for (const char candidate : {slot, Slots::INSTALLED}) {
        const std::string path = Slots::path(candidate);
        setenv(Slots::RUNNING_VARIABLE, std::string(1, candidate).c_str(), 1);
        execl(path.c_str(), path.c_str(), option, static_cast<char*>(nullptr));
    }
    _exit(1);
}
}  // namespace

#define EXPORTED extern "C" __attribute__((visibility("default")))

EXPORTED void onEasyUIInit(void*) {
    // The system waits for this to call the clock's start complete.
    Processes::setProperty("sys.zkapp.state", "running");
    startFirmware();
}
EXPORTED void onEasyUIDeinit(void*) {}
EXPORTED const char* onStartupApp(void*) { return "mainActivity"; }
