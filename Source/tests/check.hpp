/**
 * @file check.hpp
 * @brief A tiny test harness: no dependency, one line per failure, non-zero exit code if anything failed.
 */
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace check {

inline int failures = 0;

struct Test {
    const char* name;
    std::function<void()> run;
};

inline std::vector<Test>& tests() {
    static std::vector<Test> list;
    return list;
}

struct Register {
    Register(const char* name, std::function<void()> run) { tests().push_back({name, std::move(run)}); }
};

inline void report(bool ok, const char* expression, const char* file, int line, const std::string& detail = {}) {
    if (ok)
        return;
    ++failures;
    std::printf("    FAILED %s:%d  %s  %s\n", file, line, expression, detail.c_str());
}

inline int runAll() {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // so that a test that hangs can be recognised
    for (const Test& test : tests()) {
        const int before = failures;
        test.run();
        std::printf("%s  %s\n", failures == before ? "ok  " : "FAIL", test.name);
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

} // namespace check

#define TEST_NAME2(line) test_##line
#define TEST_NAME(line) TEST_NAME2(line)
#define TEST(description) TEST_BODY(description, __LINE__)
#define TEST_BODY(description, line) TEST_BODY2(description, line)
#define TEST_BODY2(description, line)                                                                                  \
    static void TEST_NAME(line)();                                                                                     \
    static const check::Register register_##line(description, TEST_NAME(line));                                        \
    static void TEST_NAME(line)()

#define CHECK(expression) check::report(static_cast<bool>(expression), #expression, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, tolerance)                                                                        \
    check::report(std::fabs(double(actual) - double(expected)) <= (tolerance), #actual " ~ " #expected, __FILE__,      \
                  __LINE__, "got " + std::to_string(actual) + ", wanted " + std::to_string(expected))
