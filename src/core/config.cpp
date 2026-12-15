#include "config.h"
#include <windows.h>

namespace config {
Config load(const std::wstring& ini) {
    Config c;
    c.trace = GetPrivateProfileIntW(L"Debug", L"Trace", c.trace ? 1 : 0, ini.c_str()) != 0;
    int mb = static_cast<int>(GetPrivateProfileIntW(L"Debug", L"MaxLogMB", c.maxLogMB, ini.c_str()));
    if (mb > 0) c.maxLogMB = mb;
    int ms = static_cast<int>(GetPrivateProfileIntW(L"Debug", L"ResolveTimeoutMs", c.resolveTimeoutMs, ini.c_str()));
    if (ms > 0) c.resolveTimeoutMs = ms;
    return c;
}
}  // namespace config
