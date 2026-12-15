#include "paths.h"
#include <cstdlib>
#include <cwchar>

namespace paths {
std::vector<std::wstring> logCandidates(const std::wstring& gameDir) {
    std::vector<std::wstring> out{gameDir + L"\\IsletsUltrawideFix.log"};
    if (const wchar_t* local = _wgetenv(L"LOCALAPPDATA"); local && *local)
        out.push_back(std::wstring(local) + L"\\IsletsUltrawideFix\\IsletsUltrawideFix.log");
    return out;
}

bool isGameExe(const std::wstring& exePath) {
    const size_t slash = exePath.find_last_of(L"\\/");
    const std::wstring name = slash == std::wstring::npos ? exePath : exePath.substr(slash + 1);
    return _wcsicmp(name.c_str(), L"Islets.exe") == 0;
}
}  // namespace paths
