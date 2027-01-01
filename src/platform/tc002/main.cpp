#include <signal.h>

#include <cstring>

#include "App.h"
#include "platform/System.h"
#include "platform/Wifi.h"
#include "platform/tc002/Installation.h"
#include "platform/tc002/SystemNetwork.h"
#include "utilities/Common.h"

// What the launcher starts when the firmware keeps failing: it stays in the network and does nothing
// else, so that the clock can be installed again.
static void keepNetworkOnly() {
    string ssid;
    string password;
    Wifi::startStation();
    if (SystemNetwork::read(ssid, password)) {
        Wifi::join(ssid, password);
    }
    while (true) {
        System::delay(1000);
    }
}

int main(int count, char** arguments) {
    // A connection that the other side closes must not end the firmware.
    signal(SIGPIPE, SIG_IGN);
    const char* option = count > 1 ? arguments[1] : "";
    if (strcmp(option, "--network-only") == 0) {
        keepNetworkOnly();
    } else if (strcmp(option, "--install") == 0 && count == 4) {
        return Installation::install(arguments[2], arguments[3]);
    } else if (strcmp(option, "--restore") == 0) {
        return Installation::restore();
    }
    App::setup();
    while (true) {
        App::loop();
    }
}
