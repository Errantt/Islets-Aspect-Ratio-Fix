#include "diag.h"
#include <bcrypt.h>
#include <array>
#include <cstdio>

namespace diag {
std::string sha256Hex(std::span<const uint8_t> bytes) {
    std::array<uint8_t, 32> digest{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
                   static_cast<ULONG>(bytes.size()), digest.data(), 32) != 0)
        return {};
    std::string hex;
    char b[3];
    for (uint8_t v : digest) { std::snprintf(b, sizeof b, "%02x", v); hex += b; }
    return hex;
}

BuildInfo identify(const PeImage& img, std::span<const uint8_t> fileBytes) {
    static const char* kKnown[] = {".text", ".rdata", ".data", ".pdata", ".mydata", "_RDATA", ".rsrc",
                                   ".reloc", ".tls", ".CRT", ".idata", ".gfids", ".00cfg", ".didat", ".fptable"};
    BuildInfo info;
    info.sha256 = fileBytes.empty() ? std::string() : sha256Hex(fileBytes);  // empty: hash later
    info.size = fileBytes.size();
    info.peTimestamp = img.timestamp();
    info.packer = "none";
    for (auto& s : img.sections()) {
        info.sections.push_back(s.name);
        if (s.name == ".bind") { info.packer = "steamstub"; continue; }
        bool known = false;
        for (auto k : kKnown) known |= (s.name == k);
        if (!known && info.packer == "none") info.packer = "unknown:" + s.name;
    }
    return info;
}
}  // namespace diag
