#include "Firmware.h"
#include "managers/ServerManager.h"
#include "managers/SettingsManager.h"
#include "managers/WifiManager.h"

using namespace Firmware;

namespace {
const char* SETTINGS =
    R"({"data_source": "librelinkup", "librelinkup_email": "me@example.com",
        "librelinkup_password": "secret", "librelinkup_region": "EU"})";

std::string timestamp(long long age) {
    const time_t time = static_cast<time_t>(now() - age);
    tm utc;
    gmtime_r(&time, &utc);
    char text[40];
    strftime(text, sizeof(text), "%m/%d/%Y %I:%M:%S %p", &utc);
    return text;
}

std::string measurement(int value, long long age, int trend) {
    return "{\"FactoryTimestamp\":\"" + timestamp(age) +
           "\",\"ValueInMgPerDl\":" + std::to_string(value) +
           ",\"TrendArrow\":" + std::to_string(trend) + "}";
}

std::string patient(const char* id, const char* firstName, int value, long long age = 20) {
    JsonDocument doc;
    doc["patientId"] = id;
    doc["firstName"] = firstName;
    doc["lastName"] = "Doe";
    deserializeJson(doc["glucoseMeasurement"], measurement(value, age, 4));
    std::string text;
    serializeJson(doc, text);
    return text;
}

struct Service {
    int logins = 0;
    int graphs = 0;
    int connections = 0;
    std::string loginAnswer;
    std::string loginBody;
    int connectionsStatus = 200;
    int graphStatus = 200;
    std::string patients;
    std::string token = "token";
} service;

Host::HttpAnswer server(const Host::HttpCall& call) {
    const std::string path = call.path();
    if (path == "/llu/auth/login") {
        service.logins++;
        service.loginBody = call.body;
        if (!service.loginAnswer.empty()) {
            return json(service.loginAnswer);
        }
        return json(
            R"({"status":0,"data":{"user":{"id":"account"},"authTicket":{"token":")" + service.token +
            R"(","expires":)" + std::to_string(now() + 86400) + R"(,"duration":86400}}})");
    }
    CHECK_EQUAL(call.headers.at("Authorization"), "Bearer " + service.token);
    // printf account | sha256sum
    CHECK_EQUAL(
        call.headers.at("account-id"),
        "9af211329b2fc82e5efe906062c730082819b23fe8394bc435e0b1bf0458eb54");
    if (path == "/llu/connections") {
        service.connections++;
        if (service.connectionsStatus != 200) {
            return json("", service.connectionsStatus);
        }
        return json(
            "{\"status\":0,\"data\":[" +
            (service.patients.empty() ? patient("p1", "Jane", 131) : service.patients) + "]}");
    }
    if (path == "/llu/connections/p1/graph") {
        service.graphs++;
        CHECK(call.http10);
        if (service.graphStatus != 200) {
            return json("", service.graphStatus);
        }
        std::string graph;
        for (int age = 12 * 3600; age > 0; age -= 900) {
            graph += (graph.empty() ? "" : ",") + measurement(120, age, 0);
        }
        return json("{\"status\":0,\"data\":{\"graphData\":[" + graph + "]}}");
    }
    return json("", 404);
}
}  // namespace

TEST(libreLinkUpSignsInAndReadsTheHistory) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "131 FORTY_FIVE_UP");
    // The graph's readings of the last 3 hours, one every 15 minutes, and the current one.
    CHECK_EQUAL(readingsCount(), 13u);
    CHECK_CONTAINS(Host::internet.calls.front().url, "https://api-eu.libreview.io/llu/auth/login");
    run(180000);
    CHECK_EQUAL(service.logins, 1);
    CHECK_EQUAL(service.graphs, 1);
}

TEST(libreLinkUpGoesToTheRegionItIsSentTo) {
    Host::internet.answer = server;
    service.loginAnswer = R"({"status":0,"data":{"redirect":true,"region":"us"}})";
    start(SETTINGS);
    CHECK_RESTARTS(run(10000));
    CHECK_EQUAL(SettingsManager.settings.librelinkup_region, "US");
    CHECK_CONTAINS(Host::storage.saved, "\"librelinkup_region\":\"US\"");
}

TEST(libreLinkUpTermsAreAccepted) {
    static std::string acceptedWith;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (call.path() == "/auth/continue/tou") {
            acceptedWith = call.headers.at("Authorization");
            return json("{}");
        }
        return json(R"({"status":4,"data":{"step":{"type":"tou"},"authTicket":{"token":"short"}}})");
    };
    start(SETTINGS);
    CHECK_RESTARTS(run(10000));
    CHECK_EQUAL(acceptedWith, "Bearer short");
}

TEST(libreLinkUpAsksWhichPatientToFollow) {
    Host::internet.answer = server;
    service.patients = patient("p1", "Jane", 131) + "," + patient("p2", "John", 99);
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "multiple_patients_no_match");
    CHECK_EQUAL(
        Host::get("/api/llu/patients").body,
        R"([{"patientId":"p1","firstName":"Jane","lastName":"Doe"},)"
        R"({"patientId":"p2","firstName":"John","lastName":"Doe"}])");
}

TEST(libreLinkUpFollowsTheChosenPatient) {
    Host::internet.answer = server;
    service.patients = patient("p0", "John", 99) + "," + patient("p1", "Jane", 131);
    start(
        R"({"data_source": "librelinkup", "librelinkup_region": "EU", "librelinkup_patient_id": "p1"})");
    run(3000);
    CHECK_EQUAL(newest(), "131 FORTY_FIVE_UP");
}

TEST(libreLinkUpSignsInAgainWhenItsTokenIsRefused) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    service.connectionsStatus = 401;
    run(70000);
    service.connectionsStatus = 200;
    service.token = "another";
    run(70000);
    CHECK_EQUAL(service.logins, 2);
    CHECK_EQUAL(status(), "connected");
}

TEST(libreLinkUpKeepsTheCurrentReadingWithoutTheHistory) {
    Host::internet.answer = server;
    service.graphStatus = 500;
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(readingsCount(), 1u);
    CHECK_EQUAL(status(), "connected");
    service.graphStatus = 200;
    run(130000);
    CHECK_EQUAL(service.graphs, 2);
    CHECK(readingsCount() >= 12);
}

TEST(libreLinkUpReplacesAKeptConnectionThatDied) {
    static bool dead = false;
    Host::internet.answer = [](const Host::HttpCall& call) {
        return dead && call.keptConnection ? json("", -1) : server(call);
    };
    start(SETTINGS);
    run(130000);
    dead = true;
    const int before = service.connections;
    run(65000);
    CHECK(service.connections > before);
    CHECK_EQUAL(WifiManager.failedAttempts, 0);
}

TEST(libreLinkUpShowsAnErrorOnlyAfterSeveralFailures) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    service.connectionsStatus = 500;
    run(130000);
    CHECK_EQUAL(newest(), "131 FORTY_FIVE_UP");
    CHECK_RESTARTS(run(1200000));
}

TEST(libreLinkUpEncodesWhatItSendsAndServes) {
    Host::internet.answer = server;
    service.patients = patient("p1", "Jane \"JJ\"", 131);
    start(
        R"({"data_source": "librelinkup", "librelinkup_region": "EU",
            "librelinkup_email": "me@example.com", "librelinkup_password": "a\"b\\c"})");
    run(3000);
    CHECK_EQUAL(service.loginBody, R"({"email":"me@example.com","password":"a\"b\\c"})");
    CHECK_EQUAL(
        Host::get("/api/llu/patients").body,
        R"([{"patientId":"p1","firstName":"Jane \"JJ\"","lastName":"Doe"}])");
}

TEST(libreLinkUpLoginWithoutATokenIsRefused) {
    Host::internet.answer = server;
    service.loginAnswer = R"({"status":0,"data":{"user":{"id":"account"}}})";
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "login_failed");
    CHECK_EQUAL(service.connections, 0);
}

TEST(libreLinkUpErrorsAtTheStart) {
    const std::pair<const char*, const char*> ANSWERS[] = {
        {R"({"status":2,"error":{"message":"notAuthenticated"}})", "check credentials"},
        {"not JSON", "Invalid LibreLinkUp login response"}};
    for (const auto& [answer, message] : ANSWERS) {
        Test::inOwnProcess([answer = answer, message = message] {
            Host::internet.answer = server;
            service.loginAnswer = answer;
            start(SETTINGS);
            CHECK_RESTARTS(run(300000));
            CHECK_EQUAL(status(), "login_failed");
            CHECK_CONTAINS(Host::consoleOutput, message);
        });
    }
}

TEST(libreLinkUpWithoutPatients) {
    Host::internet.answer = [](const Host::HttpCall& call) {
        return call.path() == "/llu/connections" ? json(R"({"status":0,"data":[]})") : server(call);
    };
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "no_connections");
}

TEST(libreLinkUpStepThatIsNotAccepted) {
    Host::internet.answer = [](const Host::HttpCall& call) {
        return call.path() == "/llu/auth/login"
                   ? json(R"({"status":4,"data":{"step":{"type":"pp"},"authTicket":{"token":"t"}}})")
                   : json("", 400);
    };
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "login_step_failed");
}

TEST(libreLinkUpUnreadableAnswersKeepTheReadings) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    for (const char* answer : {"<html>", R"({"status":911})"}) {
        static std::string body;
        body = answer;
        Host::internet.answer = [](const Host::HttpCall& call) {
            return call.path() == "/llu/connections" ? json(body) : server(call);
        };
        run(190000);
        CHECK_EQUAL(newest(), "131 FORTY_FIVE_UP");
        Host::internet.answer = server;
        run(65000);
        CHECK_EQUAL(status(), "connected");
    }
}

TEST(libreLinkUpTrends) {
    static int trend = 0;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (call.path() != "/llu/connections") {
            return server(call);
        }
        return json(
            "{\"status\":0,\"data\":[{\"patientId\":\"p1\",\"glucoseMeasurement\":" +
            measurement(100 + trend, 1, trend) + "}]}");
    };
    start(R"({"data_source": "librelinkup", "surprise_mode": false})");
    for (const char* expected :
         {"NONE", "SINGLE_DOWN", "FORTY_FIVE_DOWN", "FLAT", "FORTY_FIVE_UP", "SINGLE_UP"}) {
        run(trend == 0 ? 3000 : 70000);
        CHECK_EQUAL(newest(), std::to_string(100 + trend) + " " + expected);
        trend++;
    }
}
