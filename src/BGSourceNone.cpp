#include "BGSourceNone.h"

void BGSourceNone::setup() { status = "not_configured"; }

void BGSourceNone::tick() {
    // Pass after pass, as Nightscout says it without an address, but without restarting.
    DisplayManager.showFatalError(
        "Nightscout clock is not configured, please go to http://" + ServerManager.myIP.toString() +
            "/ and configure the device",
        false);
}
