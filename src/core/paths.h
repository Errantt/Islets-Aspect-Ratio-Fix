#pragma once
#include <string>
#include <vector>

namespace paths {
// Where to write the log, in order of preference: next to the game exe, then
// %LOCALAPPDATA%\IsletsUltrawideFix (for installs under Program Files).
std::vector<std::wstring> logCandidates(const std::wstring& gameDir);
// True for the game's exe (Islets.exe, any folder, any case). Anywhere else the DLL
// only forwards version.dll's exports.
bool isGameExe(const std::wstring& exePath);
}
