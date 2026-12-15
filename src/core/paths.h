#pragma once
#include <string>
#include <vector>

namespace paths {
// Where to write the log, in order of preference: next to the game exe, then
// %LOCALAPPDATA%\IsletsUltrawideFix (for installs under Program Files).
std::vector<std::wstring> logCandidates(const std::wstring& gameDir);
}
