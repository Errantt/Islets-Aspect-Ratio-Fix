#include "proxy.h"
#include <string>

extern "C" void* g_realFns[17] = {};

namespace {
constexpr const char* kExportNames[17] = {
    "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA", "GetFileVersionInfoExW",
    "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA", "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW",
    "GetFileVersionInfoW", "VerFindFileA", "VerFindFileW", "VerInstallFileA", "VerInstallFileW",
    "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"};
HMODULE g_real = nullptr;
}  // namespace

namespace proxy {
HMODULE init() {
    if (g_real) return g_real;
    wchar_t sys[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n >= MAX_PATH) return nullptr;
    std::wstring path = std::wstring(sys) + L"\\version.dll";
    g_real = LoadLibraryW(path.c_str());
    if (!g_real) return nullptr;
    for (int i = 0; i < 17; ++i)
        g_realFns[i] = reinterpret_cast<void*>(GetProcAddress(g_real, kExportNames[i]));
    return g_real;
}
}  // namespace proxy
