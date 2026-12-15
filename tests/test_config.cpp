#include "test.h"
#include "core/config.h"
#include <filesystem>
#include <fstream>

TEST(config_defaults_when_missing) {
    Config c = config::load(L"C:\\nonexistent\\nope.ini");
    CHECK(c.trace == false);  // releases log startup only; Trace=1 for bug reports
    CHECK(c.maxLogMB == 50);
    CHECK(c.resolveTimeoutMs == 15000);
}

TEST(config_reads_values) {
    auto p = std::filesystem::temp_directory_path() / L"iuf_test.ini";
    std::ofstream(p) << "[Debug]\nTrace=1\nMaxLogMB=7\nResolveTimeoutMs=250\n";
    Config c = config::load(p.wstring());
    CHECK(c.trace == true);
    CHECK(c.maxLogMB == 7);
    CHECK(c.resolveTimeoutMs == 250);
}
