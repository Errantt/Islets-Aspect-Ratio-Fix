#pragma once
#include "pe_image.h"
#include <cstdint>
#include <span>
#include <string>
#include <vector>

struct BuildInfo {
    std::string sha256;                 // of the exe file on disk, lowercase hex
    uint64_t size = 0;
    uint32_t peTimestamp = 0;
    std::vector<std::string> sections;
    std::string packer;                 // "none" | "steamstub" | "unknown:<section>"
};

namespace diag {
BuildInfo identify(const PeImage& img, std::span<const uint8_t> fileBytes);
std::string sha256Hex(std::span<const uint8_t> bytes);
}
