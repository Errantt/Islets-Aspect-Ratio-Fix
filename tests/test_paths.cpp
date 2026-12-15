#include "test.h"
#include "core/paths.h"
#include <cstdlib>

// Review I2: game folder first, then %LOCALAPPDATA%\IsletsUltrawideFix.
TEST(paths_log_candidates_in_order) {
    auto c = paths::logCandidates(L"C:\\Games\\Islets");
    CHECK(c.size() == 2);
    CHECK(c[0] == L"C:\\Games\\Islets\\IsletsUltrawideFix.log");
    std::wstring local = _wgetenv(L"LOCALAPPDATA");
    CHECK(c.size() == 2 && c[1] == local + L"\\IsletsUltrawideFix\\IsletsUltrawideFix.log");
}

// The fix only does anything inside the game; anywhere else the DLL just forwards.
TEST(paths_recognises_the_game_exe) {
    CHECK(paths::isGameExe(L"C:\\Games\\Islets\\Islets.exe"));
    CHECK(paths::isGameExe(L"D:\\steam\\common\\Islets\\ISLETS.EXE"));
    CHECK(paths::isGameExe(L"Islets.exe"));
    CHECK(!paths::isGameExe(L"C:\\Windows\\System32\\rundll32.exe"));
    CHECK(!paths::isGameExe(L"C:\\Islets\\core_tests.exe"));
    CHECK(!paths::isGameExe(L"C:\\x\\NotIslets.exe"));
    CHECK(!paths::isGameExe(L""));
}
