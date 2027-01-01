#include "App.h"

#include "globals.h"
#include "managers/BGAlarmManager.h"
#include "managers/BGDisplayManager.h"
#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/FirmwareUpdateManager.h"
#include "managers/PeripheryManager.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"
#include "platform/Memory.h"
#include "platform/System.h"
#include "serial/improv_consume.h"

#ifdef WOKWI
#include "serial/WokwiConsole.h"
#include "utilities/Common.h"
#endif

namespace {
float apModeHintPosition = MATRIX_WIDTH;  // Start the scrolling right after the screen

void showJoinAP() {
    SettingsManager.settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
    DisplayManager.setBrightness(70);
    const string hint = "Join " + SettingsManager.settings.hostname +
                        " Wi-fi network and go to http://" + WifiManager.myIP + "/";

    if (apModeHintPosition < -240) {
        apModeHintPosition = MATRIX_WIDTH;
        DisplayManager.clearMatrix();
    }

    DisplayManager.HSVtext(apModeHintPosition, DisplayManager_::messageY(), hint.c_str(), true, 1);
    apModeHintPosition -= 0.18f;
}

#ifdef DEBUG_MEMORY
// Once a minute, so a long log shows memory running low or fragmenting over hours; and each new low,
// next to the lines around what took that much memory for a moment.
void logMemory() {
    static uint32_t lastMemoryCheck = 0;
    if (System::millis() - lastMemoryCheck >= 60000) {
        lastMemoryCheck = System::millis();
        DEBUG_PRINTF("[mem] %s", Memory::report().c_str());
    }
    static size_t lowestSeen = SIZE_MAX;
    const size_t lowest = Memory::lowestFree();
    if (lowest + 2048 < lowestSeen) {
        DEBUG_PRINTF("[mem] new low: lowest free heap %zu, free heap %zu", lowest, Memory::freeNow());
        lowestSeen = lowest;
    }
}
#endif
}  // namespace

void App::setup() {
    // The middle button held at power-on asks for a factory reset below.
    PeripheryManager.readButtonsAtStart();
    System::delay(2000);
    DEBUG_PRINTF("Nightscout clock %s, restarted by %s", VERSION, System::startReason());

    DisplayManager.setup();
    SettingsManager.setup();
    if (!SettingsManager.loadSettingsFromFile()) {
        DisplayManager.showFatalError("Error loading software, please reinstall");
    }

    DisplayManager.applySettings();

    DisplayManager.HSVtext(3, DisplayManager_::messageY(), "V " VERSION, true, 0);
    System::delay(2000);

    PeripheryManager.setup();

    if (PeripheryManager.isSelectHeldSinceStart()) {
        DEBUG_PRINTLN("Center button pressed, resetting to factory defaults...");
        DisplayManager.scrollColorfulText("Factory reset initiated...");
        DEBUG_PRINTLN("Performing factory reset...");
        // The reset restarts the clock before setup() ends, which would otherwise send a newly
        // installed firmware back to the previous one.
        FirmwareUpdateManager.confirmRunningFirmware();
        SettingsManager.factoryReset();
    }

    WifiManager.setup();
    ServerManager.setup();
    bgSourceManager.setup(SettingsManager.settings.bg_source);
    bgSourceManager.addRoutes(ServerManager.webServer());
    bgDisplayManager.setup();
    bgAlarmManager.setup();
    FirmwareUpdateManager.setup();

    DEBUG_PRINTLN("Setup done");
    if (WifiManager.isConnected) {
#ifndef WOKWI  // Scrolling takes minutes in the slower-than-real-time simulation
        DisplayManager.scrollColorfulText(
            "Nightscout clock | To configure go to http://" + WifiManager.myIP + "/");
#endif

        DisplayManager.showMessage("Connect", COLOR_WHITE);
    } else if (!WifiManager.isInAPMode) {
        // The system joins the networks, and has not joined one yet.
        DisplayManager.showMessage("NO WIFI", COLOR_WHITE);
    }
}

void App::loop() {
#ifdef DEBUG_MEMORY
    logMemory();
#endif

    ServerManager.tick();
    WifiManager.tick();
    FirmwareUpdateManager.tick();
    // During a firmware update the display shows only the update, and nothing else uses the network.
    if (FirmwareUpdateManager.isActive()) {
        return;
    }

    if (WifiManager.isConnected) {
        bgSourceManager.tick();
        Memory::restartIfExhausted();
        bgDisplayManager.tick();
        bgAlarmManager.tick();

    } else if (WifiManager.isInAPMode) {
        showJoinAP();
    }

#ifdef WOKWI
    wokwiConsoleTick();  // Takes the serial input that Improv uses on real hardware
#else
    checckForImprovWifiConnection();
#endif

    DisplayManager.tick();
    PeripheryManager.tick();
}
