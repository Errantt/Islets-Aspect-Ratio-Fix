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

// Runs only inside the child process started below: loads the proxy and waits for READY.
TEST(zchild_load_proxy) {
    if (!std::getenv("IUF_CHILD")) return;
    HMODULE m = LoadLibraryExW((binDir() / "version.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(m != nullptr);
    for (int i = 0; i < 100 && readLog().find("sha256=") == std::string::npos; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

// Review Focus 2: in a process that is not the game, nothing resolves; the DLL must
// log every name as MISSING, install no hooks and say READY 0 hooks.
TEST(worker_fails_safe_outside_the_game) {
    if (std::getenv("IUF_CHILD")) return;
    // Fresh folder so this process's own copy of the DLL (loaded by other tests) can't hold the log.
    fs::path dir = fs::temp_directory_path() / "iuf_worker_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    fs::copy_file(binDir() / "core_tests.exe", dir / "core_tests.exe");
    fs::copy_file(binDir() / "version.dll", dir / "version.dll");
    std::ofstream(dir / "IsletsUltrawideFix.ini") << "[Debug]\nTrace=1\nMaxLogMB=5\nResolveTimeoutMs=300\n";

    std::wstring cmd = L"\"" + (dir / "core_tests.exe").wstring() + L"\" zchild_load_proxy";
    SetEnvironmentVariableW(L"IUF_CHILD", L"1");
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    SetEnvironmentVariableW(L"IUF_CHILD", nullptr);
    CHECK(ok);
    if (!ok) return;
    WaitForSingleObject(pi.hProcess, 20000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CHECK(code == 0);

    std::string text = readLog(dir);
    CHECK(text.find("Islets Ultrawide Fix 1.0.0") != std::string::npos);
    // Which DLL build wrote the log (Steam needs x86, Epic x64).
    CHECK(text.find(sizeof(void*) == 8 ? "(x64)" : "(x86)") != std::string::npos);
    CHECK(text.find("packer=none") != std::string::npos);
    CHECK(text.find("sha256=") != std::string::npos);
    CHECK(text.find("MISSING gml_Script_set_resolution") != std::string::npos);
    CHECK(text.find("MISSING camera_set_view_size") != std::string::npos);
    CHECK(text.find("READY 0 hooks") != std::string::npos);
    // Review: hashing the 41 MB exe must not delay hooks (startup calls matter most).
    CHECK(text.find("READY") < text.find("sha256="));
    CHECK(text.find("log: ") != std::string::npos);
    // The live [Display] state and detected screen size are logged at startup.
    CHECK(text.find("DISPLAY enabled=1") != std::string::npos);
    CHECK(text.find("screen=") != std::string::npos);
}
