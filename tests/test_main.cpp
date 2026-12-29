#include "TestFramework.hpp"

int main() {
    int failedTests = 0;
    for (const auto& test : testing::registry()) {
        const int failuresBefore = testing::failureCount();
        test.body();
        const bool passed = testing::failureCount() == failuresBefore;
        std::cout << (passed ? "[ PASS ] " : "[ FAIL ] ") << test.name << "\n";
        if (!passed) ++failedTests;
    }
    std::cout << "\n" << testing::registry().size() - failedTests << "/"
              << testing::registry().size() << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}
