#pragma once
#include <windows.h>

namespace proxy {
// Loads %SystemRoot%\System32\version.dll by absolute path and fills the
// stub jump table. Returns the real module, or nullptr on failure.
HMODULE init();
}
