#include "test.h"
#include <cstring>

namespace t {
std::vector<Case>& registry() { static std::vector<Case> r; return r; }
int g_failures = 0;
}

// Usage: core_tests [substring]  runs tests whose name contains substring.
int main(int argc, char** argv) {
    int ran = 0, failedTests = 0;
    for (auto& c : t::registry()) {
        if (argc > 1 && !std::strstr(c.name, argv[1])) continue;
        int before = t::g_failures;
        std::printf("[ RUN ] %s\n", c.name);
        try { c.fn(); } catch (t::Skip&) {} catch (std::exception& e) {
            std::printf("  exception: %s\n", e.what()); ++t::g_failures;
        }
        ++ran;
        if (t::g_failures != before) { ++failedTests; std::printf("[ FAIL] %s\n", c.name); }
    }
    std::printf("%d tests, %d failed\n", ran, failedTests);
    return failedTests ? 1 : (ran ? 0 : 2);
}
