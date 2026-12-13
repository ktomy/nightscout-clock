#include <algorithm>

#include "Firmware.h"
#include "managers/BGSourceManager.h"
#include "managers/ServerManager.h"
#include "managers/WifiManager.h"

using namespace Firmware;

namespace {
const char* SETTINGS =
    R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/",
        "api_secret": "a secret"})";

// How old the server's newest reading is, in seconds; -1 for a server without readings.
long long newestAge = 30;
// A reading every 5 minutes (not 100, which would start surprise mode), for as far back as it is asked;
// `find[date]` is honored.
Host::HttpAnswer server(const Host::HttpCall& call) {
    const std::string path = call.path();
    if (path.rfind("/api/v1/entries?", 0) != 0) {
        return json("{}", 404);
    }
    const auto number = [&path](const char* name) {
        const size_t at = path.find(name);
        return at == std::string::npos ? 0LL : atoll(path.c_str() + at + strlen(name)) / 1000;
    };
    const long long since = number("[$gt]=");
    const long long to = number("[$lte]=");
    std::string body = "[";
    for (long long age = newestAge; newestAge >= 0 && now() - age > since; age += 300) {
        if (now() - age <= to) {
            body += (body.size() > 1 ? "," : "") +
                    nightscoutEntry(110 + static_cast<int>(age / 300), "Flat", age);
        }
    }
    return json(body + "]");
}

int status500Until = 0;
}  // namespace

TEST(nightscoutReadsThreeHoursAndThenWhatIsNew) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "110 FLAT");
    CHECK_EQUAL(readingsCount(), 36u);

    const size_t before = Host::internet.calls.size();
    run(120000);
    // Once a minute, and only for what came after the newest reading.
    CHECK(Host::internet.calls.size() >= before + 1);
    CHECK(Host::internet.calls.size() <= before + 3);
}

TEST(nightscoutSendsTheHashOfTheSecret) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(1000);
    const Host::HttpCall& call = Host::internet.calls.front();
    // printf 'a secret' | sha1sum
    CHECK_EQUAL(call.headers.at("api-secret"), "66b9e5aef98ced908e577140bccee56bcf4d29b9");
    CHECK(call.follow);
    CHECK_CONTAINS(call.url, "https://ns.example/api/v1/entries?find[date][$gt]=");
    CHECK_CONTAINS(call.url, "&count=30");
}

TEST(nightscoutKeepsItsConnection) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(200000);
    CHECK(Host::internet.calls.size() > 5);
    CHECK_EQUAL(Host::internet.connectionsOpened, 1);
}

TEST(nightscoutWithoutReadingsIsConnected) {
    newestAge = -1;
    Host::internet.answer = server;
    start(SETTINGS);
    run(3000);
    CHECK_EQUAL(status(), "connected");
    CHECK_EQUAL(newest(), "none");
    // The face says so, in place of "To API".
    CHECK(Host::panel.litPixels() > 0);
}

TEST(nightscoutSkipsAGapOfHours) {
    // The newest reading is two hours old: the first hour asked for has none of it.
    newestAge = 2 * 3600;
    Host::internet.answer = server;
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(readingsCount(), 13u);  // from two to three hours old, both included
}

TEST(nightscoutSimplifiedApiAsksForACount) {
    Host::internet.answer = [](const Host::HttpCall&) {
        return json("[" + nightscoutEntry(150, "SingleUp", 20) + "]");
    };
    start(
        R"({"data_source": "nightscout", "nightscout_url": "http://phone.local:17580/",
            "nightscout_simplified_api": true})");
    run(1000);
    CHECK_EQUAL(newest(), "150 SINGLE_UP");
    CHECK_EQUAL(
        Host::internet.calls.front().url, "http://phone.local:17580/sgv.json?brief_mode=Y&count=37");
}

TEST(nightscoutTakesTheTrendAsANumber) {
    Host::internet.answer = [](const Host::HttpCall&) {
        return json(
            "[{\"sgv\": 88, \"trend\": 7, \"date\": " + std::to_string((now() - 10) * 1000) + "}]");
    };
    start(SETTINGS);
    run(1000);
    CHECK_EQUAL(newest(), "88 DOUBLE_DOWN");
}

TEST(nightscoutRefusingTheSecretStopsTheClockUntilItRestarts) {
    Host::internet.answer = [](const Host::HttpCall&) { return json("", 401); };
    start(SETTINGS);
    CHECK_RESTARTS(run(300000));
    CHECK_EQUAL(status(), "connection_error");
}

TEST(nightscoutServerErrorsPassByThemselves) {
    Host::internet.answer = [](const Host::HttpCall& call) {
        return ++status500Until <= 2 ? json("", 502) : server(call);
    };
    start(SETTINGS);
    CHECK(runUntil(600000, [] { return status() == "connected"; }));
    CHECK_EQUAL(newest(), "110 FLAT");
}

TEST(nightscoutAnswerThatIsNotJsonIsAnErrorOnlyAtTheStart) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(2000);
    Host::internet.answer = [](const Host::HttpCall&) { return json("<html>"); };
    run(300000);
    CHECK_EQUAL(newest(), "110 FLAT");
}

TEST(runningOutOfMemoryInAnAnswerWaitsForTheNextPoll) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(2000);
    Host::internet.answer = [](const Host::HttpCall&) {
        Host::HttpAnswer answer = json("[]");
        answer.outOfMemory = true;
        return answer;
    };
    run(130000);
    const size_t failed = Host::internet.calls.size();
    CHECK(failed > 2);
    CHECK_EQUAL(Host::internet.openConnections, 0);
    newestAge = 5;
    Host::internet.answer = server;
    run(130000);
    CHECK(Host::internet.calls.size() > failed);
    CHECK_EQUAL(newest(), "110 FLAT");
}

TEST(tenFailedRequestsRestartTheWifi) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(2000);
    Host::internet.answer = nullptr;
    const int joins = Host::wifi.count("join home");
    run(12 * 60000);
    CHECK_EQUAL(Host::wifi.count("join home"), joins + 1);
    Host::internet.answer = server;
    run(130000);
    CHECK_EQUAL(WifiManager.failedAttempts, 0);
}

TEST(aRequestWaitsWhileTheClockIsOffTheNetworkAndFollowsAtOnce) {
    Host::internet.answer = server;
    start(SETTINGS);
    run(2000);
    const std::vector<Host::AccessPoint> around = Host::wifi.around;
    Host::wifi.around.clear();
    run(200000);
    const size_t calls = Host::internet.calls.size();
    run(60000);
    CHECK_EQUAL(Host::internet.calls.size(), calls);

    Host::wifi.around = around;
    run(45000);
    CHECK(Host::internet.calls.size() > calls);
}

TEST(nightscoutReadsDeviceValuesOnlyForAFaceThatShowsThem) {
    static int asked = 0;
    Host::internet.answer = [](const Host::HttpCall& call) {
        if (call.path().rfind("/api/v2/properties/", 0) == 0) {
            asked++;
            CHECK(call.http10);
            return json(R"({"iob": {"iob": 1.5}, "cob": {"cob": 12}})");
        }
        return server(call);
    };
    start(SETTINGS);
    run(5000);
    CHECK_EQUAL(asked, 0);
    CHECK_EQUAL(Host::post("/api/face", R"({"face": "iob_cob"})").status, 200);
    run(130000);
    CHECK_EQUAL(asked, 1);
    CHECK_EQUAL(bgSourceManager.getDeviceValues().iob, 1.5f);
    run(6 * 60000);
    CHECK_EQUAL(asked, 2);
}

TEST(nightscoutIsAskedForThreeHours) {
    start(R"({"data_source": "nightscout", "nightscout_url": "https://ns.example/"})");
    CHECK(runUntil(5000, [] { return !Host::internet.calls.empty(); }));
    // The poll is at 10:42:20, as the time the clock knows starts at its first request for it.
    const std::string url = Host::internet.calls.at(0).url;
    const long long since = std::stoll(url.substr(url.find("$gt]=") + 5));
    const long long until = std::stoll(url.substr(url.find("$lte]=") + 6));
    CHECK_EQUAL(until - since, 3601000 - 2000);
    CHECK_EQUAL(since / 1000, Host::START_TIME + 20 - 3 * 3600);
}
