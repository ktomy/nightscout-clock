// Installing firmware from the settings page, and going back.
#include "App.h"
#include "Firmware.h"
#include "globals.h"
#include "managers/FirmwareUpdateManager.h"

using namespace Firmware;

namespace {
const char* SETTINGS = R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/"})";
// What a firmware carries to be recognized, as the settings page also looks for it.
const std::string IMAGE =
    std::string(5000, 'x') + "NSCLOCK-OTA-1:2.0.0:debug" + std::string(1, '\0') + std::string(5000, 'y');

std::string state() { return Host::get("/api/update/status").body; }

void getReady() {
    start(SETTINGS);
    run(1000);
    CHECK_EQUAL(Host::post("/api/update/start", "").status, 202);
    CHECK_EQUAL(state(), R"({"state": "stopping"})");
    run(200);
    CHECK_EQUAL(state(), R"({"state": "ready"})");
}

void checkFailure(const std::string& reason) {
    CHECK_EQUAL(state(), R"({"state": "failed", "error": ")" + reason + "\"}");
    CHECK(!Host::slots.otherSelected);
    CHECK_RESTARTS(run(5000));
}
}  // namespace

TEST(updateInstallsAFirmware) {
    getReady();
    const Host::WebAnswer answer = Host::upload("/api/update", IMAGE, IMAGE.size());
    CHECK_EQUAL(answer.status, 200);
    CHECK(Host::slots.received == IMAGE);
    CHECK(Host::slots.otherSelected);
    CHECK_EQUAL(state(), R"({"state": "succeeded"})");
    CHECK_RESTARTS(run(3000));
}

TEST(updateStopsTheDataSource) {
    getReady();
    const size_t calls = Host::internet.calls.size();
    run(50000);
    CHECK_EQUAL(Host::internet.calls.size(), calls);
    CHECK_EQUAL(Host::internet.openConnections, 0);
    CHECK_EQUAL(status(), "stopped");
    CHECK(Host::panel.litPixels() > 0);
    CHECK_EQUAL(Host::post("/api/update/start", "").status, 409);
}

TEST(updateNeedsToBeStarted) {
    start(SETTINGS);
    CHECK_EQUAL(Host::upload("/api/update", IMAGE, IMAGE.size()).status, 409);
    CHECK(Host::slots.received.empty());
}

TEST(updateNeedsThePassword) {
    start(R"({"data_source": "api", "web_auth_enable": true, "web_auth_password": "open"})");
    CHECK_EQUAL(Host::upload("/api/update", IMAGE, IMAGE.size()).status, 401);
    CHECK_EQUAL(Host::post("/api/update/start", "").status, 401);
}

TEST(updateRefusesOtherFiles) {
    getReady();
    CHECK_EQUAL(Host::upload("/api/update", std::string(9000, 'x'), 9000).status, 500);
    checkFailure("this is not an NSClock firmware that supports updates");
}

TEST(updateNeedsTheWholeFile) {
    getReady();
    Host::upload("/api/update", IMAGE, IMAGE.size() + 1);
    checkFailure("the upload ended before the whole firmware arrived");
}

TEST(updateNeedsTheSize) {
    getReady();
    Host::upload("/api/update", IMAGE, -1);
    checkFailure("the upload did not give the firmware's size");
}

TEST(updateMustFitTheSlot) {
    getReady();
    Host::upload("/api/update", IMAGE, 3000000);
    checkFailure("the update could not start (the flash says no)");
}

TEST(updateReportsWhatTheFlashSays) {
    getReady();
    Host::slots.writeFails = true;
    Host::upload("/api/update", IMAGE, IMAGE.size());
    checkFailure("writing the firmware failed (the flash says no)");
}

TEST(updateIsChecked) {
    getReady();
    Host::slots.checkFails = true;
    Host::upload("/api/update", IMAGE, IMAGE.size());
    checkFailure("the firmware did not pass its check (the flash says no)");
}

TEST(updateWithoutAnUploadEnds) {
    getReady();
    run(55000);
    CHECK_EQUAL(state(), R"({"state": "ready"})");
    CHECK_RESTARTS(run(15000));
    CHECK_CONTAINS(Host::consoleOutput, "no upload arrived");
}

TEST(firmwareIsConfirmedAfterAMinute) {
    start(SETTINGS);
    while (Host::hostClock.ms < 59000) {
        run(500);
    }
    CHECK_EQUAL(Host::slots.confirmations, 0);
    run(5000);
    CHECK_EQUAL(Host::slots.confirmations, 1);
    run(60000);
    CHECK_EQUAL(Host::slots.confirmations, 1);
}

TEST(firmwareIsConfirmedBeforeARestartItChose) {
    start(SETTINGS);
    CHECK_RESTARTS(Host::post("/api/reset", ""));
    CHECK_EQUAL(Host::slots.confirmations, 1);
}

TEST(goingBackToThePreviousFirmware) {
    Host::slots.other = FirmwareSlots::OtherFirmware::WORKING;
    Host::slots.otherImage = IMAGE;
    start(SETTINGS);
    CHECK_EQUAL(
        Host::get("/api/update/previous").body,
        R"({"available": true, "failed": false, "version": "2.0.0", "debug": true})");
    CHECK_EQUAL(Host::post("/api/update/previous", "").status, 200);
    CHECK(Host::slots.otherSelected);
    CHECK_EQUAL(Host::slots.confirmations, 1);
    CHECK_EQUAL(Host::post("/api/update/start", "").status, 409);
    CHECK_RESTARTS(run(1500));
}

TEST(previousFirmwareThatFailedIsNotOffered) {
    Host::slots.other = FirmwareSlots::OtherFirmware::FAILED;
    Host::slots.otherImage = IMAGE;
    start(SETTINGS);
    CHECK_CONTAINS(Host::get("/api/update/previous").body, R"({"available": false, "failed": true)");
    CHECK_EQUAL(Host::post("/api/update/previous", "").status, 409);
}

TEST(previousFirmwareWithoutAMarkerIsNotOffered) {
    Host::slots.other = FirmwareSlots::OtherFirmware::WORKING;
    Host::slots.otherImage = std::string(20000, 'x');
    start(SETTINGS);
    CHECK_EQUAL(Host::get("/api/update/previous").body, R"({"available": false})");
}

TEST(damagedPreviousFirmwareIsNotStarted) {
    Host::slots.other = FirmwareSlots::OtherFirmware::WORKING;
    Host::slots.otherImage = IMAGE;
    Host::slots.selectFails = true;
    start(SETTINGS);
    CHECK_EQUAL(Host::post("/api/update/previous", "").status, 409);
    run(3000);
}

TEST(updateThatStallsEnds) {
    getReady();
    CHECK_RESTARTS(Host::upload("/api/update", IMAGE, IMAGE.size(), [] { run(20000); }));
    CHECK_CONTAINS(Host::consoleOutput, "the upload stalled");
    CHECK(!Host::slots.otherSelected);
}

TEST(updateMayArriveSlowly) {
    getReady();
    CHECK_EQUAL(Host::upload("/api/update", IMAGE, IMAGE.size(), [] { run(14000); }).status, 200);
}

TEST(updateCanStartWhileAnErrorIsShown) {
    // The message of a refused request passes until the clock restarts, without a pass of the main loop.
    Host::internet.answer = [](const auto&) { return json("", 401); };
    start(SETTINGS);
    Host::later(60000, [] { CHECK_EQUAL(Host::post("/api/update/start", "").status, 202); });
    Host::later(65000, [] {
        CHECK_EQUAL(state(), R"({"state": "ready"})");
        CHECK_EQUAL(Host::upload("/api/update", IMAGE, IMAGE.size()).status, 200);
    });
    CHECK_RESTARTS(run(80000));
    CHECK(Host::slots.otherSelected);
}
