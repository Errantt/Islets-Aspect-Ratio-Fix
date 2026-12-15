#include "test.h"
#include <windows.h>
#include <psapi.h>
#include <string>

// The proxy is built next to core_tests.exe as version.dll.
static std::wstring builtProxyPath() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring s(p);
    return s.substr(0, s.find_last_of(L"\\/") + 1) + L"version.dll";
}

static HMODULE loadProxy() {
    HMODULE m = LoadLibraryExW(builtProxyPath().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) { CHECK(!"proxy version.dll not built"); throw t::Skip{}; }
    return m;
}

TEST(proxy_forwards_GetFileVersionInfoSizeW) {
    HMODULE m = loadProxy();
    using Fn = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
    auto fn = reinterpret_cast<Fn>(GetProcAddress(m, "GetFileVersionInfoSizeW"));
    CHECK(fn != nullptr);
    if (!fn) return;
    DWORD h = 0;
    CHECK(fn(L"kernel32.dll", &h) > 0);
}

TEST(proxy_exports_all_17) {
    HMODULE m = loadProxy();
    const char* names[] = {"GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA",
        "GetFileVersionInfoExW", "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA", "GetFileVersionInfoSizeExW",
        "GetFileVersionInfoSizeW", "GetFileVersionInfoW", "VerFindFileA", "VerFindFileW", "VerInstallFileA",
        "VerInstallFileW", "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"};
    for (auto n : names) CHECK(GetProcAddress(m, n) != nullptr);
}

TEST(proxy_real_path_is_system32) {
    HMODULE proxy = loadProxy();
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring want = std::wstring(sys) + L"\\version.dll";
    HMODULE mods[1024]; DWORD need = 0;
    EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need);
    bool foundReal = false;
    for (DWORD i = 0; i < need / sizeof(HMODULE); ++i) {
        if (mods[i] == proxy) continue;
        wchar_t p[MAX_PATH];
        GetModuleFileNameW(mods[i], p, MAX_PATH);
        if (_wcsicmp(p, want.c_str()) == 0) foundReal = true;
    }
    CHECK(foundReal);
}

// The shipped DLL says what it is (product, author, version) in its file properties.
TEST(proxy_has_version_information) {
    HMODULE m = LoadLibraryExW(builtProxyPath().c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    CHECK(m != nullptr);
    if (!m) return;
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));  // RT_VERSION
    CHECK(r != nullptr);
    if (r) {
        auto p = static_cast<const wchar_t*>(LockResource(LoadResource(m, r)));
        std::wstring text(p, SizeofResource(m, r) / sizeof(wchar_t));
        std::wstring flat;  // NULs (terminators and padding) become one separator
        for (wchar_t c : text)
            if (c || (!flat.empty() && flat.back() != L'|')) flat += c ? c : L'|';
        text = flat;
        CHECK(text.find(L"ProductName|Islets Ultrawide Fix") != std::wstring::npos);
        CHECK(text.find(L"CompanyName|Errant") != std::wstring::npos);
        CHECK(text.find(L"FileVersion|1.0.2") != std::wstring::npos);
        CHECK(text.find(L"OriginalFilename|version.dll") != std::wstring::npos);
    }
    FreeLibrary(m);
}
