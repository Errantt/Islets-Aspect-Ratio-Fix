#include "core/inline_draw.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace inline_draw {
namespace {
constexpr uint32_t kWrapperScan = 0x200;  // how far into the built-in to look for its calls
constexpr uint32_t kMaxBack = 0x100;      // how far back from a call to look for a function start
constexpr uint32_t kMaxShort = 0xC0;      // a direct draw routine is this short or shorter

struct Call { uint64_t site, target; };

// rel32 calls (E8), and with jumps also jmp rel32 (E9), in [va, va+len) whose target
// lands in .text.
std::vector<Call> callsIn(const PeImage& img, const Section* text, uint64_t va, uint32_t len, bool jumps = false) {
    std::vector<Call> out;
    const uint8_t* p = img.atVa(va);
    if (!p) return out;
    for (uint32_t i = 0; i + 5 <= len; ++i) {
        if (p[i] != 0xE8 && !(jumps && p[i] == 0xE9)) continue;
        int32_t rel;
        std::memcpy(&rel, p + i + 1, 4);
        uint64_t t = va + i + 5 + int64_t(rel);
        if (img.inSection(t, text)) out.push_back({va + i, t});
    }
    return out;
}

// The function around site: starts after int3 padding, ends at a ret followed by padding.
bool bounds(const PeImage& img, uint64_t site, uint64_t& start, uint64_t& end) {
    const uint8_t* p = img.atVa(site);
    if (!p) return false;
    uint32_t back = 1;
    while (back <= kMaxBack && !(p[-int(back)] == 0xCC && p[-int(back) - 1] == 0xCC)) ++back;
    if (back > kMaxBack) return false;
    start = site - back + 1;
    for (uint32_t f = 0; f < kMaxBack; ++f)
        if (p[f] == 0xC3 && p[f + 1] == 0xCC) { end = site + f + 1; return true; }
    return false;
}

// x64 (GOG/Epic): the built-in calls a sprite-draw method few other functions reach;
// the direct routine is the short function that calls or tail-jumps to that method and
// opens by testing the subimage, a float in xmm2: xorps xmm0,xmm0 ; comiss xmm0,xmm2.
std::optional<uint64_t> find64(const PeImage& img, const Section* text, uint64_t builtinVa) {
    uint64_t ws = builtinVa, we = builtinVa + kWrapperScan;
    bounds(img, builtinVa + 1, ws, we);
    auto wcalls = callsIn(img, text, builtinVa, uint32_t(std::min<uint64_t>(we - builtinVa, kWrapperScan)));
    if (wcalls.empty()) return std::nullopt;
    const uint64_t tva = img.imageBase() + text->va;
    const auto all = callsIn(img, text, tva, text->rawSize ? std::min(text->vsize, text->rawSize) : text->vsize, true);
    std::map<uint64_t, int> reach;  // how many sites call or jump to each of the built-in's targets
    for (auto& c : wcalls) reach[c.target] = 0;
    for (auto& c : all)
        if (auto it = reach.find(c.target); it != reach.end()) ++it->second;
    uint64_t method = 0;
    int fewest = 0;
    for (auto [t, n] : reach)
        if (n > 0 && (!method || n < fewest)) { method = t; fewest = n; }
    if (!method) return std::nullopt;

    static const uint8_t kTest[] = {0x0F, 0x57, 0xC0, 0x0F, 0x2F, 0xC2};
    constexpr uint32_t kMaxShort64 = 0x100, kPrologue64 = 0x18;
    std::set<uint64_t> found;
    for (auto& c : all) {
        if (c.target != method) continue;
        // The routine may end in a ret or in this tail jump: only its start matters here.
        const uint8_t* q = img.atVa(c.site);
        uint32_t back = 1;
        while (q && back <= kMaxBack && !(q[-int(back)] == 0xCC && q[-int(back) - 1] == 0xCC)) ++back;
        if (!q || back > kMaxBack) continue;
        const uint64_t s = c.site - back + 1;
        if (s == builtinVa || c.site - s > kMaxShort64) continue;
        const uint8_t* p = img.atVa(s);
        if (!p) continue;
        bool test = false;
        for (uint32_t i = 0; i + sizeof kTest <= kPrologue64; ++i)
            if (std::memcmp(p + i, kTest, sizeof kTest) == 0) test = true;
        if (test) found.insert(s);
    }
    if (found.size() != 1) return std::nullopt;
    return *found.begin();
}
}  // namespace

std::optional<uint64_t> find(const PeImage& img, uint64_t builtinVa) {
    if (img.is64()) {
        const Section* text = img.section(".text");
        if (!text || !img.inSection(builtinVa, text)) return std::nullopt;
        return find64(img, text, builtinVa);
    }
    const Section* text = img.section(".text");
    if (!text || !img.inSection(builtinVa, text)) return std::nullopt;
    uint64_t ws = builtinVa, we = builtinVa + kWrapperScan;
    bounds(img, builtinVa + 1, ws, we);  // keeps the defaults when the built-in has no clear end
    auto wcalls = callsIn(img, text, builtinVa, uint32_t(std::min<uint64_t>(we - builtinVa, kWrapperScan)));
    if (wcalls.size() < 2) return std::nullopt;
    const uint64_t draw = wcalls.back().target;  // the method the built-in ends in
    std::set<uint64_t> shared;
    for (auto& c : wcalls) shared.insert(c.target);
    shared.erase(draw);

    std::set<uint64_t> found;
    const uint64_t tva = img.imageBase() + text->va;
    for (auto& c : callsIn(img, text, tva, text->rawSize ? std::min(text->vsize, text->rawSize) : text->vsize)) {
        if (c.target != draw) continue;
        uint64_t s, e;
        if (!bounds(img, c.site, s, e) || s == builtinVa || e - s > kMaxShort) continue;
        bool sharesLookup = false;
        for (auto& cc : callsIn(img, text, s, uint32_t(e - s)))
            if (shared.count(cc.target)) sharesLookup = true;
        // Both take (self, sprite, subimage, x, y, ...) and open by reading the subimage
        // argument (-1 = the instance's image_index): push esi; mov esi,[esp+10h];
        // test esi,esi; jns. The inlined draw_self, which reads the instance instead, doesn't.
        static const uint8_t kPrologue[] = {0x56, 0x8B, 0x74, 0x24, 0x10, 0x85, 0xF6, 0x79};
        const uint8_t* p = img.atVa(s);
        if (sharesLookup && p && std::memcmp(p, kPrologue, sizeof kPrologue) == 0) found.insert(s);
    }
    if (found.size() != 1) return std::nullopt;
    return *found.begin();
}

std::optional<uint64_t> findTail(const PeImage& img, uint64_t builtinVa) {
    const Section* text = img.section(".text");
    const uint8_t* p = img.atVa(builtinVa);
    if (!text || !p || !img.inSection(builtinVa, text)) return std::nullopt;
    if (img.is64()) {
        // x64 ends its first path with a tail jump (jmp rel32, then padding) out of the built-in.
        for (auto& c : callsIn(img, text, builtinVa, kWrapperScan, true)) {
            const uint32_t at = uint32_t(c.site - builtinVa);
            if (p[at] == 0xE9 && p[at + 5] == 0xCC && (c.target < builtinVa || c.target >= builtinVa + kWrapperScan))
                return c.target;
        }
        return std::nullopt;
    }
    // The return that follows a call closely (add esp,n / pop ... / ret) ends the first path.
    for (auto& c : callsIn(img, text, builtinVa, kWrapperScan)) {
        const uint32_t after = uint32_t(c.site - builtinVa) + 5;
        for (uint32_t i = after; i < after + 12 && i < kWrapperScan; ++i)
            if (p[i] == 0xC3) return c.target;
    }
    return std::nullopt;
}
}  // namespace inline_draw
