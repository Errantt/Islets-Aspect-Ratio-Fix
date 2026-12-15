#include "gate.h"
#include <windows.h>
#include <cstring>

namespace {
bool copy16(const uint8_t* src, uint8_t* dst) {
    __try {
        std::memcpy(dst, src, 16);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

namespace gate {
bool safeToHook(std::string_view packer, bool builtinsResolved, bool targetsStable) {
    if (packer == "none") return true;
    return builtinsResolved && targetsStable;
}

std::vector<Bytes> snapshot(const PeImage& img, std::span<const uint64_t> vas) {
    std::vector<Bytes> out;
    for (uint64_t va : vas) {
        const uint8_t* p = img.atVa(va);
        Bytes b{};
        if (!p || !img.atVa(va + 15) || !copy16(p, b.data())) return {};
        out.push_back(b);
    }
    return out;
}
}  // namespace gate
