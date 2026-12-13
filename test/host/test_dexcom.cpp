#include "Firmware.h"

using namespace Firmware;

namespace {
const char* SETTINGS =
    R"({"data_source": "dexcom", "dexcom_server": "us", "dexcom_username": "me@example.com",
        "dexcom_password": "pa\"ss"})";

int logins = 0;
int sessions = 0;
std::string refusedSession;
int readingsStatus = 200;

Host::HttpAnswer server(const Host::HttpCall& call) {
    JsonDocument body;
    deserializeJson(body, call.body);
    if (call.path() == "/ShareWebServices/Services/General/AuthenticatePublisherAccount") {
        logins++;
        CHECK_EQUAL(body["accountName"].as<std::string>(), "me@example.com");
        CHECK_EQUAL(body["password"].as<std::string>(), "pa\"ss");
        return json("\"the-account\"");
    }
    if (call.path() == "/ShareWebServices/Services/General/LoginPublisherAccountById") {
        CHECK_EQUAL(body["accountId"].as<std::string>(), "the-account");
        return json("\"session-" + std::to_string(++sessions) + "\"");
    }
    if (!refusedSession.empty() && call.url.find(refusedSession) != std::string::npos) {
        return json(R"({"Code": "SessionIdNotFound"})", 500);
    }
    if (readingsStatus != 200) {
        return json("", readingsStatus);
    }
    const auto entry = [](int age, int value, const char* trend) {
        return "{\"WT\":\"Date(1)\",\"ST\":\"Date(" + std::to_string((now() - age) * 1000) +
               ")\",\"Value\":" + std::to_string(value) + ",\"Trend\":\"" + trend + "\"}";
    };
    return json("[" + entry(40, 142, "FortyFiveDown") + "," + entry(340, 150, "Flat") + "]");
}
}  // namespace

TEST(dexcomSignsInAndReads) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "142 FORTY_FIVE_DOWN");
    CHECK_EQUAL(readingsCount(), 2u);
    const Host::HttpCall& readings = Host::internet.calls.back();
    CHECK_CONTAINS(readings.url, "https://share1.dexcom.com/ShareWebServices/Services/Publisher/");
    CHECK_CONTAINS(readings.url, "?sessionId=session-1&minutes=");
    run(200000);
    CHECK_EQUAL(logins, 1);
    CHECK_EQUAL(sessions, 1);
}

TEST(dexcomSessionThatEndedIsRenewedAtOnce) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    refusedSession = "session-1";
    run(400000);
    CHECK_EQUAL(sessions, 2);
    CHECK_EQUAL(logins, 1);
    CHECK_EQUAL(status(), "connected");
}

TEST(dexcomServersDependOnTheRegion) {
    static std::string applicationId;
    Host::internet.answer = [](const Host::HttpCall& call) {
        JsonDocument body;
        deserializeJson(body, call.body);
        applicationId = body["applicationId"] | applicationId;
        return json("\"x\"", 503);
    };
    start(R"({"data_source": "dexcom", "dexcom_server": "jp"})");
    run(1000);
    CHECK_CONTAINS(Host::internet.calls.front().url, "https://share.dexcom.jp/");
    CHECK_EQUAL(applicationId, "d8665ade-9673-4e27-9ff6-92db4ce13d13");
}

TEST(dexcomWrongPasswordIsShownUntilTheClockRestarts) {
    Host::internet.answer = [](const Host::HttpCall&) {
        return json(R"({"Code": "AccountPasswordInvalid"})", 500);
    };
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "invalid_credentials");
}

TEST(dexcomErrorsAfterTheStartKeepTheReadings) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    readingsStatus = 503;
    run(600000);
    CHECK_EQUAL(newest(), "142 FORTY_FIVE_DOWN");
    readingsStatus = 200;
    run(130000);
    CHECK(readingsCount() > 2);
}

TEST(dexcomKeepsItsReadingsAfterAnUnreadableAnswer) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    Host::internet.answer = [](const auto&) { return json("[{\"ST\": \"cut sho"); };
    run(65000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "142 FORTY_FIVE_DOWN");
}

TEST(dexcomRefusedAgainWaitsForTheNextPoll) {
    Host::internet.answer = server;
    refusedSession = "session-";
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(sessions, 2);
}

TEST(dexcomServerDownAtTheStart) {
    for (const char* path :
         {"/ShareWebServices/Services/General/AuthenticatePublisherAccount",
          "/ShareWebServices/Services/General/LoginPublisherAccountById",
          "/ShareWebServices/Services/Publisher/"}) {
        Test::inOwnProcess([path] {
            static const std::string failing = path;
            Host::internet.answer = [](const Host::HttpCall& call) {
                return call.path().rfind(failing, 0) == 0 ? json("", 502) : server(call);
            };
            start(SETTINGS);
            run(100000);
            CHECK_EQUAL(status(), "connection_error");
            CHECK_CONTAINS(Host::consoleOutput, "Error connecting to Dexcom server: 502");
            Host::internet.answer = server;
            run(100000);
            CHECK_EQUAL(status(), "connected");
        });
    }
}

TEST(dexcomSignsInAgainWithoutAnAnswer) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    refusedSession = "session-1";
    static bool down = true;
    Host::internet.answer = [](const Host::HttpCall& call) {
        const bool signIn = call.path().find("/General/") != std::string::npos;
        return signIn && down ? json("", -1) : server(call);
    };
    run(130000);
    CHECK_EQUAL(sessions, 1);
    CHECK_EQUAL(newest(), "142 FORTY_FIVE_DOWN");
    down = false;
    run(130000);
    CHECK_EQUAL(sessions, 2);
    CHECK_EQUAL(logins, 1);
}
