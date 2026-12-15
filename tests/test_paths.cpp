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
