#include "Firmware.h"
#include "sources/CareLinkText.h"
#include "utilities/Sha.h"

using namespace Firmware;

namespace {
const char* SETTINGS = R"({"data_source": "medtronic", "carelink_region": "EU"})";

struct Service {
    int refreshes = 0;
    int dataRequests = 0;
    int tokenStatus = 200;
    int dataStatus = 200;
    std::string role = "CARE_PARTNER_OUS";
    std::string patients = R"([{"username": "jane", "firstName": "Jane", "lastName": "Doe"}])";
    std::string lastTokenBody;
    std::string lastDataBody;
    std::string revoked;
} service;

// The pump's wall clock is two hours ahead of UTC.
constexpr int ZONE = 2 * 3600;

std::string wallClock(long long age) {
    const time_t time = static_cast<time_t>(now() - age + ZONE);
    tm parts;
    gmtime_r(&time, &parts);
    char text[40];
    strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S", &parts);
    return text;
}

Host::HttpAnswer server(const Host::HttpCall& call) {
    const std::string path = call.path();
    if (path == "/oauth/token") {
        service.refreshes++;
        service.lastTokenBody = call.body;
        if (service.tokenStatus != 200) {
            return json(R"({"error": "invalid_grant"})", service.tokenStatus);
        }
        return json(
            "{\"access_token\": \"access\", \"id_token\": \"unused\", \"expires_in\": 10800, "
            "\"refresh_token\": \"refresh-" +
            std::to_string(service.refreshes) + "\"}");
    }
    if (path == "/oauth/revoke") {
        service.revoked = call.body;
        return json("");
    }
    CHECK_EQUAL(call.headers.at("Authorization"), "Bearer access");
    if (path == "/api/carepartner/v2/users/me") {
        return json("{\"username\": \"partner\", \"role\": \"" + service.role + "\"}");
    }
    if (path == "/api/carepartner/v2/links/patients") {
        return json(service.patients);
    }
    if (path == "/connect/carepartner/v13/display/message") {
        service.dataRequests++;
        service.lastDataBody = call.body;
        if (service.dataStatus != 200) {
            return json("", service.dataStatus);
        }
        std::string readings;
        for (int age = 24 * 3600 - 240; age > 0; age -= 300) {
            readings += (readings.empty() ? "" : ",") + std::string("{\"sg\": ") +
                        std::to_string(120 + age / 300) + ", \"timestamp\": \"" + wallClock(age) + "\"}";
        }
        return json(
            "{\"patientData\": {\"lastSGTrend\": \"UP_DOUBLE\", \"lastConduitDateTime\": \"" +
            wallClock(90) + "\", \"lastConduitUpdateServerDateTime\": " +
            std::to_string((now() - 88) * 1000) + ", \"sgs\": [" + readings + "]}}");
    }
    return json("", 404);
}

void signedIn() {
    Host::storage.secrets["carelink_rt"] = "saved+token";
    Host::storage.secrets["carelink_reg"] = "EU";
    Host::internet.answer = server;
}

std::string stateOf(const std::string& url) { return CareLinkText::queryParameter(url, "state"); }

std::string startSignIn() {
    JsonDocument doc;
    deserializeJson(doc, Host::post("/api/carelink/signin", "{}").body);
    return doc["url"].as<std::string>();
}
}  // namespace

TEST(careLinkReadsThreeHoursInThePumpsZone) {
    signedIn();
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "120 SINGLE_UP");
    CHECK_EQUAL(readingsCount(), 36u);
    CHECK_CONTAINS(service.lastTokenBody, "grant_type=refresh_token");
    CHECK_CONTAINS(service.lastTokenBody, "&refresh_token=saved%2Btoken");
    CHECK_EQUAL(
        service.lastDataBody, R"({"username":"partner","role":"carepartner","patientId":"jane"})");
    // Every refresh ends the token before it, so the new one is kept.
    CHECK_EQUAL(Host::storage.secrets["carelink_rt"], "refresh-1");
}

TEST(careLinkAsksEveryFiveMinutesAndRenewsItsTokenAfterThreeHours) {
    signedIn();
    start(SETTINGS);
    run(3600000, 200);
    CHECK(service.dataRequests >= 11);
    CHECK(service.dataRequests <= 13);
    CHECK_EQUAL(service.refreshes, 1);
    CHECK_EQUAL(Host::internet.openConnections, 0);
    run(2 * 3600000, 200);
    CHECK_EQUAL(service.refreshes, 2);
}

TEST(careLinkSignInFromTheSettingsPage) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(1000);
    CHECK_EQUAL(status(), "signin_required");
    CHECK_CONTAINS(Host::consoleOutput, "Sign in to CareLink at http://192.168.1.50/");
    const std::string url = startSignIn();
    CHECK_CONTAINS(url, "https://carelink-login.minimed.eu/authorize?client_id=");
    CHECK_CONTAINS(url, "&code_challenge_method=S256&state=");

    CHECK_EQUAL(Host::get("/api/carelink/callback?code=abc&state=other").status, 400);
    CHECK_EQUAL(Host::get("/api/carelink/callback?state=" + stateOf(url)).status, 400);
    CHECK_EQUAL(Host::get("/api/carelink/callback?code=abc&state=" + stateOf(url)).status, 200);
    CHECK_CONTAINS(Host::get("/api/carelink/status").body, "\"signedIn\":false,\"signingIn\":true");
    run(5000);
    CHECK_EQUAL(status(), "connected");
    CHECK_CONTAINS(service.lastTokenBody, "grant_type=authorization_code");
    CHECK_CONTAINS(service.lastTokenBody, "&code=abc&");

    // The verifier, sent only now, matches the challenge in the address.
    const std::string verifier =
        CareLinkText::queryParameter("?" + service.lastTokenBody, "code_verifier");
    const auto digest = sha256(verifier);
    CHECK_EQUAL(
        CareLinkText::queryParameter(url, "code_challenge"),
        CareLinkText::base64Url(digest.data(), digest.size()));
    const std::string signedInStatus = Host::get("/api/carelink/status").body;
    CHECK_CONTAINS(signedInStatus, "\"signedIn\":true,\"signingIn\":false,\"error\":null");
    CHECK_CONTAINS(signedInStatus, "\"patients\":[{\"patientId\":\"jane\",\"name\":\"Jane Doe\"}]");
}

TEST(careLinkTakesThePastedAddress) {
    Host::internet.answer = server;
    start(SETTINGS);
    const std::string state = stateOf(startSignIn());
    CHECK_EQUAL(Host::post("/api/carelink/code", "{}").status, 400);
    const std::string address = "com.medtronic.carepartner:/sso?code=abc&state=" + state;
    CHECK_EQUAL(Host::post("/api/carelink/code", "{\"url\": \"" + address + "\"}").status, 200);
    run(5000);
    CHECK_EQUAL(status(), "connected");
}

TEST(careLinkSignInMustComeBackInTime) {
    Host::internet.answer = server;
    start(SETTINGS);
    const std::string state = stateOf(startSignIn());
    Host::advance(21 * 60000);
    const Host::WebAnswer answer = Host::get("/api/carelink/callback?code=abc&state=" + state);
    CHECK_EQUAL(answer.status, 400);
    CHECK_CONTAINS(answer.body, "took too long");
}

TEST(careLinkAsksAgainWhenItsSignInEnded) {
    signedIn();
    service.tokenStatus = 403;
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "signin_required");
    CHECK_EQUAL(Host::storage.secrets["carelink_rt"], "");
    CHECK_CONTAINS(
        Host::get("/api/carelink/status").body, "CareLink ended the clock's sign-in (invalid_grant)");
}

TEST(careLinkKeepsItsSignInWhileTheServerIsDown) {
    signedIn();
    service.tokenStatus = 503;
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "token_failed");
    service.tokenStatus = 200;
    run(70000);
    CHECK_EQUAL(status(), "connected");
}

TEST(careLinkSignOut) {
    signedIn();
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(Host::post("/api/carelink/signout", "").status, 200);
    run(1000);
    CHECK_CONTAINS(service.revoked, "&token=refresh-1");
    CHECK_EQUAL(Host::storage.secrets["carelink_rt"], "");
    CHECK_EQUAL(status(), "signin_required");
}

TEST(careLinkSignInBelongsToItsRegion) {
    signedIn();
    Host::storage.secrets["carelink_reg"] = "US";
    start(SETTINGS);
    run(1000);
    CHECK_EQUAL(status(), "signin_required");
    CHECK(Host::internet.calls.empty());
}

TEST(careLinkWaitsForTheChoiceOfAPatient) {
    signedIn();
    service.patients =
        R"([{"username": "jane", "firstName": "Jane"}, {"username": "john", "firstName": "John"},
            {"username": "gone", "isDeleted": true}])";
    start(SETTINGS);
    run(6000);
    CHECK_EQUAL(status(), "multiple_patients_no_match");
    CHECK_EQUAL(service.dataRequests, 0);
    CHECK(Host::get("/api/carelink/status").body.find("gone") == std::string::npos);
}

TEST(careLinkOwnAccountNeedsNoPatient) {
    signedIn();
    service.role = "PATIENT_OUS";
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(service.lastDataBody, R"({"username":"partner","role":"patient"})");
}

TEST(careLinkSignInThatIsRefused) {
    Host::internet.answer = server;
    service.tokenStatus = 400;
    start(SETTINGS);
    const std::string state = stateOf(startSignIn());
    Host::get("/api/carelink/callback?code=abc&state=" + state);
    run(2000);
    CHECK_CONTAINS(
        Host::get("/api/carelink/status").body,
        "\"signedIn\":false,\"signingIn\":false,\"error\":\"CareLink did not accept the sign-in "
        "(invalid_grant). Try again.\"");
    CHECK_EQUAL(status(), "signin_required");
}

TEST(careLinkSignInWhileTheServerIsDown) {
    Host::internet.answer = server;
    service.tokenStatus = 503;
    start(SETTINGS);
    const std::string state = stateOf(startSignIn());
    Host::get("/api/carelink/callback?code=abc&state=" + state);
    run(2000);
    CHECK_CONTAINS(
        Host::get("/api/carelink/status").body, "Could not reach CareLink to finish the sign-in (503)");
}

TEST(careLinkRenewsATokenThatEndedEarly) {
    signedIn();
    start(SETTINGS);
    run(5000);
    service.dataStatus = 401;
    run(6 * 60000, 100);
    service.dataStatus = 200;
    run(2 * 60000, 100);
    CHECK(service.refreshes >= 2);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest().substr(0, 3), "120");
}

TEST(careLinkUnreadableAnswersAreAskedForAgain) {
    signedIn();
    static std::string broken;
    Host::internet.answer = [](const Host::HttpCall& call) {
        return call.path() == broken ? json("{\"cut") : server(call);
    };
    start(SETTINGS);
    const std::pair<const char*, const char*> REQUESTS[] = {
        {"/oauth/token", "token_failed"},
        {"/api/carepartner/v2/users/me", "account_failed"},
        {"/api/carepartner/v2/links/patients", "account_failed"},
        {"/connect/carepartner/v13/display/message", "get_glucose_failed"}};
    for (const auto& [path, expected] : REQUESTS) {
        broken = path;
        run(65000, 100);
        CHECK_EQUAL(status(), expected);
    }
    broken.clear();
    run(65000, 100);
    CHECK_EQUAL(status(), "connected");
}

TEST(careLinkAccountThatFollowsNobody) {
    signedIn();
    service.patients = "[]";
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(status(), "no_patients");
    CHECK_CONTAINS(Host::get("/api/carelink/status").body, "This CareLink account follows no one.");
}

TEST(careLinkTrendsAndZones) {
    signedIn();
    static std::string trend;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (call.path() != "/connect/carepartner/v13/display/message") {
            return server(call);
        }
        // Without an upload time the zone comes from the pump's own clock, here five hours behind.
        return json(
            "{\"patientData\": {\"lastSGTrend\": \"" + trend +
            "\", \"medicalDeviceTime\": " + std::to_string((now() - 5 * 3600) * 1000) +
            ", \"currentServerTime\": " + std::to_string(now() * 1000) +
            ", \"sgs\": [{\"sg\": 0}, {\"sg\": 111, \"timestamp\": \"" +
            wallClock(60 + ZONE + 5 * 3600) + "\"}]}}");
    };
    start(SETTINGS);
    const std::pair<const char*, const char*> TRENDS[] = {
        {"NONE", "FLAT"},
        {"UP", "FORTY_FIVE_UP"},
        {"UP_TRIPLE", "DOUBLE_UP"},
        {"DOWN", "FORTY_FIVE_DOWN"},
        {"DOWN_DOUBLE", "SINGLE_DOWN"},
        {"DOWN_TRIPLE", "DOUBLE_DOWN"},
        {"?", "NONE"}};
    for (const auto& [name, expected] : TRENDS) {
        trend = name;
        run(400000, 200);
        CHECK_EQUAL(newest(), std::string("111 ") + expected);
    }
}

TEST(careLinkDataWithoutATimeZoneIsNotTaken) {
    signedIn();
    Host::internet.answer = [](const Host::HttpCall& call) {
        return call.path() != "/connect/carepartner/v13/display/message"
                   ? server(call)
                   : json(
                         "{\"patientData\": {\"medicalDeviceTime\": 1000, \"currentServerTime\": "
                         "900000000000, \"sgs\": [{\"sg\": 111, \"timestamp\": \"" +
                         wallClock(60) + "\"}]}}");
    };
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(newest(), "none");
    CHECK_EQUAL(status(), "connected");
}
