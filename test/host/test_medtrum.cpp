#include "Firmware.h"

using namespace Firmware;

namespace {
const char* SETTINGS =
    R"({"data_source": "medtrum", "medtrum_email": "me@example.com", "medtrum_password": "secret"})";

struct Service {
    int logins = 0;
    int histories = 0;
    bool refuseLogin = false;
    bool sessionEnded = false;
    bool historyFails = false;
    std::string loginBody;
    std::string historyUrl;
} service;

Host::HttpAnswer server(const Host::HttpCall& call) {
    const std::string path = call.path();
    if (path == "/mobile/ajax/login") {
        service.logins++;
        service.loginBody = call.body;
        if (service.refuseLogin) {
            return json(R"({"res": "ERR", "resdetail": "wrong password"})");
        }
        service.sessionEnded = false;
        Host::HttpAnswer answer = json(R"({"res": "OK"})");
        answer.headers["Set-Cookie"] = "session=" + std::to_string(service.logins);
        return answer;
    }
    CHECK_EQUAL(call.headers.at("Cookie"), "session=" + std::to_string(service.logins));
    if (service.sessionEnded) {
        return json(R"({"res": "ERR", "resdetail": "login first"})");
    }
    if (path == "/mobile/ajax/monitor?flag=monitor_list") {
        return json(
            R"({"res": "OK", "monitorlist": [{"username": "jane@example.com", "sensor_status":
                {"glucose": 7.2, "glucoseRate": 4, "updateTime": )" +
            std::to_string(now() - 60) + "}}]}");
    }
    if (path.rfind("/mobile/ajax/download?flag=sg&st=", 0) == 0) {
        service.histories++;
        service.historyUrl = call.url;
        if (service.historyFails) {
            return json("", 500);
        }
        // Every request asks for at most an hour; this gives one reading for each.
        return json(
            "{\"res\": \"OK\", \"data\": [[0, " +
            std::to_string(now() - 60 - 3600LL * service.histories) + ", 0, 6.1]]}");
    }
    return json("", 404);
}
}  // namespace

TEST(medtrumSignsInAndReadsTheHistory) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "130 FORTY_FIVE_DOWN");
    CHECK_EQUAL(service.histories, 3);
    CHECK(readingsCount() >= 3);
    CHECK_CONTAINS(service.loginBody, "apptype=Follow&user_name=me");
    CHECK_CONTAINS(service.loginBody, "&password=secret&platform=google&user_type=M");
    run(200000);
    CHECK_EQUAL(service.logins, 1);
}

TEST(medtrumWithoutCredentialsSaysSo) {
    start(R"({"data_source": "medtrum", "medtrum_email": "", "medtrum_password": ""})");
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "not_configured");
    CHECK(Host::internet.calls.empty());
}

TEST(medtrumRefusedLoginStopsTheClockUntilItRestarts) {
    Host::internet.answer = server;
    service.refuseLogin = true;
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "login_failed");
}

TEST(medtrumSignsInAgainWhenItsSessionEnded) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(5000);
    service.sessionEnded = true;
    run(200000);
    CHECK_EQUAL(service.logins, 2);
    CHECK_EQUAL(status(), "connected");
}

TEST(medtrumAsksAgainForAHistoryThatFailed) {
    Host::internet.answer = server;
    service.historyFails = true;
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(readingsCount(), 1u);
    service.historyFails = false;
    run(200000);
    CHECK(readingsCount() >= 4);
}

TEST(medtrumEncodesWhatItSends) {
    Host::internet.answer = server;
    start(
        R"({"data_source": "medtrum", "medtrum_email": "me+clock@example.com",
            "medtrum_password": "a&b=c d%"})");
    run(5000);
    CHECK_EQUAL(
        service.loginBody,
        "apptype=Follow&user_name=me%2Bclock%40example.com&password=a%26b%3Dc%20d%25"
        "&platform=google&user_type=M");
    CHECK_CONTAINS(service.historyUrl, "&user_name=jane%40example.com");
}

TEST(medtrumReadsItsTrendsAndUnits) {
    static int rate = 0;
    static double glucose = 0;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (call.path() != "/mobile/ajax/monitor?flag=monitor_list") {
            return server(call);
        }
        return json(
            "{\"res\": \"OK\", \"monitorlist\": [{\"username\": \"j\", \"sensor_status\": "
            "{\"glucose\": " +
            std::to_string(glucose) + ", \"glucoseRate\": " + std::to_string(rate) +
            ", \"updateTime\": " + std::to_string(now() - 5) + "}}]}");
    };
    // Below 30 it is in mmol/L.
    const std::pair<double, const char*> READINGS[] = {
        {100, "100 FLAT"},
        {5.5, "99 FORTY_FIVE_UP"},
        {29.9, "539 SINGLE_UP"},
        {30, "30 DOUBLE_UP"},
        {7, "126 FORTY_FIVE_DOWN"},
        {7, "126 SINGLE_DOWN"},
        {7, "126 DOUBLE_DOWN"},
        {7, "126 NONE"},
        {7, "126 FLAT"}};
    glucose = 100;
    start(SETTINGS);
    for (const auto& [value, expected] : READINGS) {
        glucose = value;
        run(rate == 0 ? 5000 : 66000);
        CHECK_EQUAL(newest(), expected);
        rate++;
    }
}

TEST(medtrumKeepsItsReadingsWhileRequestsFail) {
    static std::string failing;
    static int failureStatus = 500;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (!failing.empty() && call.path().rfind(failing, 0) == 0) {
            return json("not JSON", failureStatus);
        }
        return server(call);
    };
    start(SETTINGS);
    run(5000);
    const std::pair<const char*, const char*> REQUESTS[] = {
        {"/mobile/ajax/monitor", "get_glucose_failed"}, {"/mobile/ajax/login", "login_failed"}};
    for (const int httpStatus : {500, 200}) {
        failureStatus = httpStatus;
        for (const auto& [path, expected] : REQUESTS) {
            failing = path;
            service.sessionEnded = true;
            run(130000);
            CHECK_EQUAL(status(), expected);
            CHECK_EQUAL(newest(), "130 FORTY_FIVE_DOWN");
        }
        failing.clear();
        run(130000);
        CHECK_EQUAL(status(), "connected");
    }
}

TEST(medtrumLoginNeedsACookie) {
    Host::internet.answer = [](const auto&) { return json(R"({"res": "OK"})"); };
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_CONTAINS(Host::consoleOutput, "No session cookie received");
}

TEST(medtrumServerDownAtTheStart) {
    Host::internet.answer = [](const auto&) { return json("", 502); };
    start(SETTINGS);
    run(100000);
    CHECK_EQUAL(status(), "login_failed");
    CHECK_CONTAINS(Host::consoleOutput, "Error: Medtrum login failed: HTTP 502");
    Host::internet.answer = server;
    run(100000);
    CHECK_EQUAL(status(), "connected");
}
