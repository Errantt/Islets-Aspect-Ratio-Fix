#include "yyc_scripts.h"
#include <cstring>
#include <span>

namespace {
constexpr size_t kMinEntries = 64;  // a real table has thousands; reject chance matches

struct Ctx {
    const PeImage& img;
    size_t ptr;     // 8 on x64, 4 on x86
    size_t stride;  // three pointers
    const Section* rdata;
    const Section* data;
    const Section* text;
};

// Reads one pointer-sized value from the image (0 when out of range).
uint64_t readPtr(const PeImage& img, uint64_t va) {
    const size_t n = img.pointerSize();
    const uint8_t* p = img.atVa(va);
    if (!p || !img.atVa(va + n - 1)) return 0;
    uint64_t v = 0;
    std::memcpy(&v, p, n);
    return v;
}

// Name string must live in .rdata, start with "gml_" and be NUL-terminated within 256 bytes.
const char* nameAt(const Ctx& c, uint64_t va) {
    if (!c.img.inSection(va, c.rdata)) return nullptr;
    const char* s = reinterpret_cast<const char*>(c.img.atVa(va));
    if (!s || std::strncmp(s, "gml_", 4) != 0) return nullptr;
    uint64_t end = c.img.imageBase() + c.rdata->va + c.rdata->vsize;
    size_t room = static_cast<size_t>(end - va);
    size_t n = strnlen(s, room < 256 ? room : 256);
    return n < 256 && n < room ? s : nullptr;
}

const char* entryName(const Ctx& c, uint64_t entryVa) {
    if (!c.img.inSection(entryVa, c.data)) return nullptr;
    const char* name = nameAt(c, readPtr(c.img, entryVa));
    if (!name) return nullptr;
    if (!c.img.inSection(readPtr(c.img, entryVa + c.ptr), c.text)) return nullptr;
    if (!c.img.inSection(readPtr(c.img, entryVa + 2 * c.ptr), c.data)) return nullptr;
    return name;
}

// Every pointer-aligned slot in .data holding the value target.
std::vector<uint64_t> pointersTo(const Ctx& c, uint64_t target) {
    uint8_t needle[8];
    std::memcpy(needle, &target, 8);
    std::vector<uint64_t> out;
    for (uint64_t va : c.img.findAll(std::span<const uint8_t>(needle, c.ptr), ".data"))
        if ((va & (c.ptr - 1)) == 0) out.push_back(va);
    return out;
}
}  // namespace

std::optional<YycScripts> YycScripts::build(const PeImage& img) {
    const size_t ptr = img.pointerSize();
    Ctx c{img, ptr, 3 * ptr, img.section(".rdata"), img.section(".data"), img.section(".text")};
    if (!c.rdata || !c.data || !c.text) return std::nullopt;

    // Anchor: try name strings of object events until one is referenced by a valid table entry.
    static const uint8_t kAnchor[] = {'\0', 'g', 'm', 'l', '_', 'O', 'b', 'j', 'e', 'c', 't', '_'};
    auto anchors = img.findAll(kAnchor, ".rdata");
    size_t tried = 0;
    for (uint64_t a : anchors) {
        if (++tried > 64) break;
        for (uint64_t slot : pointersTo(c, a + 1)) {
            if (!entryName(c, slot)) continue;
            uint64_t first = slot;
            while (entryName(c, first - c.stride)) first -= c.stride;
            uint64_t last = slot;
            while (entryName(c, last + c.stride)) last += c.stride;
            if ((last - first) / c.stride + 1 < kMinEntries) continue;
            YycScripts s;
            s.tableVa_ = first;
            for (uint64_t e = first; e <= last; e += c.stride)
                s.byName_.emplace(entryName(c, e), readPtr(img, e + c.ptr));
            return s;
        }
    }
    return std::nullopt;
}

std::optional<uint64_t> YycScripts::find(std::string_view gmlName) const {
    auto it = byName_.find(gmlName);
    if (it == byName_.end()) return std::nullopt;
    return it->second;
}

std::vector<std::pair<std::string, uint64_t>> YycScripts::withPrefix(std::string_view prefix) const {
    std::vector<std::pair<std::string, uint64_t>> out;
    for (auto it = byName_.lower_bound(prefix); it != byName_.end() && it->first.starts_with(prefix); ++it)
        out.emplace_back(it->first, it->second);
    return out;
}
