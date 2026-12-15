#pragma once
#include "test.h"
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

inline std::vector<uint8_t> readExe(const char* envVar, const char* fallback) {
    const char* env = std::getenv(envVar);
    std::ifstream f(env ? env : fallback, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// Bytes of the real game exes (read-only). Each skips the test when its exe is absent.
// Epic: x64, Nov 2022.
inline const std::vector<uint8_t>& isletsExeBytes() {
    static std::vector<uint8_t> bytes = readExe("ISLETS_EXE", "C:\\Program Files\\Epic Games\\Islets\\Islets.exe");
    if (bytes.empty()) SKIP("Epic Islets.exe not found (set ISLETS_EXE)");
    return bytes;
}

// Steam: 32-bit (options.ini Usex64=False), Sep 2022, buildid 9546181.
inline const std::vector<uint8_t>& steamExeBytes() {
    static std::vector<uint8_t> bytes =
        readExe("ISLETS_STEAM_EXE", "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Islets\\Islets.exe");
    if (bytes.empty()) SKIP("Steam Islets.exe not found (set ISLETS_STEAM_EXE)");
    return bytes;
}
