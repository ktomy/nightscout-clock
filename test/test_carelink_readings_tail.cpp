// Tests the filter that keeps only the last readings of CareLink's data answer.

#include <cassert>
#include <cstdio>
#include <string>

#include "sources/CareLinkReadingsTail.h"

static std::string pass(const std::string& in, size_t keep) {
    CareLinkReadingsTail tail(keep);
    std::string out;
    for (char c : in) {
        tail.put(c, out);
        while (tail.takeKept(out)) {
        }
    }
    tail.finish();
    while (tail.takeKept(out)) {
    }
    return out;
}

static void keepsTheLastReadings() {
    assert(
        pass(
            R"({"patientData":{"lastSG":{"sg":5},"sgs":[{"sg":1},{"sg":2},{"sg":3},{"sg":4}],"x":1}})",
            2) == R"({"patientData":{"lastSG":{"sg":5},"sgs":[{"sg":3},{"sg":4}],"x":1}})");
    // Fewer than kept: all of them, and an empty array stays empty.
    assert(pass(R"({"sgs":[{"sg":1},{"sg":2}]})", 5) == R"({"sgs":[{"sg":1},{"sg":2}]})");
    assert(pass(R"({"sgs":[]})", 5) == R"({"sgs":[]})");
    assert(pass(R"({"sgs":[{"sg":1}]})", 0) == R"({"sgs":[]})");
}

static void passesEverythingElseOn() {
    const std::string other = R"({"a":"sgs","sgs2":[1,2,3],"b":["sgs",[1,2]],"c":"x\"sgs\":[1,2]"})";
    assert(pass(other, 1) == other);
    // Space around the key, and readings with nested values, strings with brackets, commas and
    // escaped quotes.
    assert(
        pass("{ \"sgs\" :\n [ {\"t\":\"a,]}\\\"\",\"n\":[1,{\"m\":2}]} ,\n {\"t\":\"b\"} ] }", 1) ==
        "{ \"sgs\" :\n [{\"t\":\"b\"}] }");
}

static void passesACutOffArrayOn() {
    // The parser then finds the answer incomplete.
    assert(pass(R"({"sgs":[{"sg":1},{"sg":2},{"s)", 2) == R"({"sgs":[{"sg":2},{"s)");
}

static void keepsTheLastOfADay() {
    std::string day = R"({"sgs":[)";
    for (int i = 0; i < 288; i++) {
        day +=
            (i ? "," : "") + std::string(R"({"kind":"SG","sg":)") + std::to_string(100 + i % 50) + "}";
    }
    day += "]}";
    std::string out = pass(day, 3);
    assert(out == R"({"sgs":[{"kind":"SG","sg":135},{"kind":"SG","sg":136},{"kind":"SG","sg":137}]})");
}

int main() {
    keepsTheLastReadings();
    passesEverythingElseOn();
    passesACutOffArrayOn();
    keepsTheLastOfADay();
    printf("CareLink readings tail tests passed\n");
    return 0;
}
