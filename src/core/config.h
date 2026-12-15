#pragma once
#include <string>

struct Config {
    bool trace = false;  // per-call logging (Trace=1) for bug reports; the fix runs either way
    int maxLogMB = 50;
    int resolveTimeoutMs = 15000;  // how long to keep retrying name lookups (packed exes unpack after load)
};

namespace config {
Config load(const std::wstring& iniPath);
}
