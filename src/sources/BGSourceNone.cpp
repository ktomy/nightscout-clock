#include "sources/BGSourceNone.h"

#include "managers/WifiManager.h"
void BGSourceNone::setup() { status = "not_configured"; }

void BGSourceNone::tick() {
    // Pass after pass, as Nightscout says it without an address, but without restarting.
    DisplayManager.showFatalError(
        "Nightscout clock is not configured, please go to http://" + WifiManager.myIP +
            "/ and configure the device",
        false);
}
