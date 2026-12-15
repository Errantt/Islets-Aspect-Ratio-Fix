#include "test.h"
#include <windows.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;

static fs::path binDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return fs::path(p).parent_path();
}

static std::string readLog(const fs::path& dir = binDir()) {
    std::ifstream f(dir / "IsletsUltrawideFix.log");
    return std::string(std::istreambuf_iterator<char>(f), {});
}

// Runs only inside the child process started below: loads the proxy, checks a
// forwarded export works, and (as Islets.exe) waits for READY.
TEST(zchild_load_proxy) {
    if (!std::getenv("IUF_CHILD")) return;
    HMODULE m = LoadLibraryExW((binDir() / "version.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(m != nullptr);
    if (!m) return;
    using Fn = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
    auto fn = reinterpret_cast<Fn>(GetProcAddress(m, "GetFileVersionInfoSizeW"));
    DWORD h = 0;
    CHECK(fn && fn(L"kernel32.dll", &h) > 0);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const bool game = _wcsicmp(fs::path(self).filename().c_str(), L"Islets.exe") == 0;
    for (int i = 0; i < (game ? 100 : 10) && readLog().find("READY") == std::string::npos; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

namespace {
// A fresh folder with this test exe (renamed), the DLL and an INI; runs the child there.
DWORD runChild(const fs::path& dir, const wchar_t* exeName) {
    fs::remove_all(dir);
    fs::create_directories(dir);
    fs::copy_file(binDir() / "core_tests.exe", dir / exeName);
    fs::copy_file(binDir() / "version.dll", dir / "version.dll");
    std::ofstream(dir / "IsletsUltrawideFix.ini") << "[Debug]\nTrace=1\nMaxLogMB=5\nResolveTimeoutMs=300\n";
    std::wstring cmd = L"\"" + (dir / exeName).wstring() + L"\" zchild_load_proxy";
    SetEnvironmentVariableW(L"IUF_CHILD", L"1");
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    SetEnvironmentVariableW(L"IUF_CHILD", nullptr);
    if (!ok) return 99;
    WaitForSingleObject(pi.hProcess, 20000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code;
}
}  // namespace

// In any process but the game the DLL only forwards: no thread, no log, no hooks.
TEST(worker_does_nothing_outside_the_game) {
    if (std::getenv("IUF_CHILD")) return;
    fs::path dir = fs::temp_directory_path() / "iuf_worker_other";
    CHECK(runChild(dir, L"other.exe") == 0);
    CHECK(!fs::exists(dir / "IsletsUltrawideFix.log"));
}

// In an exe named like the game but without its code, nothing resolves: every name
// is MISSING, no hooks, READY 0 hooks, and the worker stops (nothing to keep live).
TEST(worker_fails_safe_in_a_lookalike_game) {
    if (std::getenv("IUF_CHILD")) return;
    fs::path dir = fs::temp_directory_path() / "iuf_worker_test";
    const DWORD start = GetTickCount();
    CHECK(runChild(dir, L"Islets.exe") == 0);
    CHECK(GetTickCount() - start < 5000);  // no waiting out lookups in an unpacked exe
    std::string text = readLog(dir);
    CHECK(text.find("Islets Ultrawide Fix 1.0.2") != std::string::npos);
    // Which DLL build wrote the log (Steam needs x86, Epic x64).
    CHECK(text.find(sizeof(void*) == 8 ? "(x64)" : "(x86)") != std::string::npos);
    CHECK(text.find("packer=none") != std::string::npos);
    CHECK(text.find("sha256=") == std::string::npos);  // the game exe isn't read or hashed
    CHECK(text.find("MISSING gml_Script_set_resolution") != std::string::npos);
    CHECK(text.find("MISSING camera_set_view_size") != std::string::npos);
    CHECK(text.find("READY 0 hooks") != std::string::npos);
    CHECK(text.find("nothing hooked; stopping") != std::string::npos);
    CHECK(text.find("log: ") != std::string::npos);
    // The live [Display] state and detected screen size are logged at startup.
    CHECK(text.find("DISPLAY enabled=1") != std::string::npos);
    CHECK(text.find("screen=") != std::string::npos);
}
