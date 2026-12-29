#pragma once

// A deliberately tiny unit-test framework so the project has zero dependencies.
//
//   TEST(SomeName) {
//       EXPECT_EQ(1 + 1, 2);
//       EXPECT_TRUE(isReady());
//   }
//
// Every TEST registers itself before main() runs; main() lives in test_main.cpp.

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace testing {

struct TestCase {
    std::string name;
    std::function<void()> body;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failureCount() {
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(std::string name, std::function<void()> body) {
        registry().push_back({std::move(name), std::move(body)});
    }
};

inline void reportFailure(const char* file, int line, const std::string& message) {
    ++failureCount();
    std::cerr << "    " << file << ":" << line << ": " << message << "\n";
}

}  // namespace testing

#define TEST(name)                                                       \
    static void test_##name();                                           \
    static ::testing::Registrar registrar_##name(#name, test_##name);    \
    static void test_##name()

#define EXPECT_TRUE(condition)                                                     \
    do {                                                                           \
        if (!(condition)) {                                                        \
            ::testing::reportFailure(__FILE__, __LINE__, "expected true: " #condition); \
        }                                                                          \
    } while (0)

#define EXPECT_FALSE(condition) EXPECT_TRUE(!(condition))

#define EXPECT_EQ(actual, expected)                                                 \
    do {                                                                            \
        const auto actualValue = (actual);  /* copy: avoids dangling refs */                                         \
        const auto expectedValue = (expected);                                     \
        if (!(actualValue == expectedValue)) {                                      \
            std::ostringstream message;                                             \
            message << "expected " #actual " == " #expected;                        \
            ::testing::reportFailure(__FILE__, __LINE__, message.str());            \
        }                                                                           \
    } while (0)
