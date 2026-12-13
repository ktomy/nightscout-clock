#ifndef TEST_H
#define TEST_H

#include <cstdint>
#include <functional>
#include <sstream>
#include <string>

// A small test framework: TEST(name) { ... } with the checks below. Each test runs in a process of its
// own, so it starts with the managers as they are when the clock starts, and a crash fails only itself.
namespace Test {
struct Case {
    Case(const char* file, const char* name, void (*run)());
    const char* file;
    const char* name;
    void (*run)();
    Case* next = nullptr;
};

void fail(const char* file, int line, const std::string& message);

// Runs a part of a test in a process of its own, with the managers as they are when the clock starts.
// A failure in it fails the test.
void inOwnProcess(const std::function<void()>& part);

template <typename T>
std::string show(const T& value) {
    std::ostringstream text;
    text << std::boolalpha << value;
    return text.str();
}
inline std::string show(uint8_t value) { return std::to_string(value); }

template <typename A, typename B>
void checkEqual(const char* file, int line, const char* expression, const A& actual, const B& expected) {
    if (!(actual == expected)) {
        fail(file, line, std::string(expression) + " is " + show(actual) + ", not " + show(expected));
    }
}

void checkContains(
    const char* file, int line, const char* expression, const std::string& text,
    const std::string& part);
}  // namespace Test

#define TEST(name)                                        \
    static void name();                                   \
    static Test::Case test_##name(__FILE__, #name, name); \
    static void name()

#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            Test::fail(__FILE__, __LINE__, #condition " is not true"); \
        }                                                              \
    } while (false)
#define CHECK_EQUAL(actual, expected) Test::checkEqual(__FILE__, __LINE__, #actual, actual, expected)
#define CHECK_CONTAINS(text, part) Test::checkContains(__FILE__, __LINE__, #text, text, part)
#define CHECK_RESTARTS(statement)                                           \
    do {                                                                    \
        bool restarted = false;                                             \
        try {                                                               \
            statement;                                                      \
        } catch (const Host::Restarted&) {                                  \
            restarted = true;                                               \
        }                                                                   \
        if (!restarted) {                                                   \
            Test::fail(__FILE__, __LINE__, "no restart after " #statement); \
        }                                                                   \
    } while (false)

#endif
