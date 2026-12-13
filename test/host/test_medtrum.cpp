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
