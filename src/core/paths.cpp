#include "paths.h"
#include <cstdlib>

namespace paths {
std::vector<std::wstring> logCandidates(const std::wstring& gameDir) {
    std::vector<std::wstring> out{gameDir + L"\\IsletsUltrawideFix.log"};
    if (const wchar_t* local = _wgetenv(L"LOCALAPPDATA"); local && *local)
        out.push_back(std::wstring(local) + L"\\IsletsUltrawideFix\\IsletsUltrawideFix.log");
    return out;
}
}  // namespace paths
