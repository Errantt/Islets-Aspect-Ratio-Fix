#include "builtins.h"
#include <cstring>
#include <unordered_map>

namespace {
int32_t rel32(const uint8_t* p) { int32_t v; std::memcpy(&v, p, 4); return v; }
constexpr size_t kMinRegistrationSites = 100;

// Offset of the registration call after 'lea rcx,[name]' at p, allowing one argc
// setup instruction in between. Returns 0 if the shape does not match.
size_t callOffset(const uint8_t* p) {
    if (p[0] == 0xE8) return 0 + 1;                                        // call
    if (p[0] == 0x41 && p[1] == 0xB8 && p[6] == 0xE8) return 6 + 1;        // mov r8d,imm32
    if (p[0] == 0x45 && p[1] == 0x8D && (p[2] & 0xF8) == 0x40 && p[4] == 0xE8) return 4 + 1;  // lea r8d,[r9..+d8]
    if ((p[0] & 0xFA) == 0x40 && p[1] == 0x8B && (p[2] & 0xF8) == 0xC0 && p[3] == 0xE8) return 3 + 1;  // mov r8d,reg
    return 0;
}
}

std::optional<Builtins> Builtins::build(const PeImage& img, std::span<const std::string_view> names) {
    const Section* text = img.section(".text");
    if (!text || !img.section(".rdata")) return std::nullopt;

    std::unordered_map<uint64_t, std::string_view> nameAt;  // string VA -> name
    for (auto n : names) {
        std::vector<uint8_t> needle(n.size() + 2, 0);
        std::memcpy(needle.data() + 1, n.data(), n.size());
        for (uint64_t va : img.findAll(needle, ".rdata")) nameAt.emplace(va + 1, n);
    }

    const uint64_t textVa = img.imageBase() + text->va;
    const uint8_t* b = img.atVa(textVa);
    const size_t len = text->vsize;
    struct Site { std::string name; uint64_t fn, call; };
    std::vector<Site> sites_;
    std::map<uint64_t, int> callTargets;
    auto record = [&](std::string_view name, uint64_t fn, uint64_t call) {
        if (!img.inSection(fn, text) || !img.inSection(call, text)) return;
        sites_.push_back({std::string(name), fn, call});
        ++callTargets[call];
    };

    if (img.is64()) {
        for (size_t i = 16; i + 20 <= len; ++i) {
            if (b[i] != 0x48 || b[i + 1] != 0x8D || b[i + 2] != 0x0D) continue;  // lea rcx,[rip+rel32]
            uint64_t strVa = textVa + i + 7 + rel32(b + i + 3);
            auto it = nameAt.find(strVa);
            if (it == nameAt.end()) continue;
            size_t c = callOffset(b + i + 7);  // index just past the E8 opcode, relative to i+7
            if (!c) continue;
            size_t callAt = i + 7 + c - 1;
            uint64_t call = textVa + callAt + 5 + rel32(b + callAt + 1);
            uint64_t fn = 0;
            for (size_t j = i - 7; j + 16 >= i; --j) {  // lea rdx,[rip+rel32] within 16 bytes before
                if (b[j] == 0x48 && b[j + 1] == 0x8D && b[j + 2] == 0x15) {
                    fn = textVa + j + 7 + rel32(b + j + 3);
                    break;
                }
            }
            if (fn) record(it->second, fn, call);
        }
    } else {
        // cdecl, arguments pushed right to left: push fn ; push name ; call
        for (size_t i = 0; i + 15 <= len; ++i) {
            if (b[i] != 0x68 || b[i + 5] != 0x68 || b[i + 10] != 0xE8) continue;
            auto it = nameAt.find(uint32_t(rel32(b + i + 6)));
            if (it == nameAt.end()) continue;
            uint64_t fn = uint32_t(rel32(b + i + 1));
            uint64_t call = textVa + i + 15 + rel32(b + i + 11);
            record(it->second, fn, call);
        }
    }
    if (sites_.empty()) return std::nullopt;
    // The routine most names register through. A name can also be registered a second
    // time elsewhere (x64 vertex_submit); those strays are ignored.
    uint64_t reg = 0;
    int best = 0;
    for (auto [call, n] : callTargets)
        if (n > best) { best = n; reg = call; }
    std::map<std::string, uint64_t, std::less<>> found;
    for (auto& st : sites_)
        if (st.call == reg) found.emplace(st.name, st.fn);

    // The engine registers hundreds of built-ins through one routine; a lone lookalike
    // call sequence elsewhere is not it.
    size_t sites = 0;
    for (size_t i = 0; i + 5 <= len && sites < kMinRegistrationSites; ++i)
        if (b[i] == 0xE8 && textVa + i + 5 + rel32(b + i + 1) == reg) ++sites;
    if (sites < kMinRegistrationSites) return std::nullopt;

    Builtins out;
    out.byName_ = std::move(found);
    out.registration_ = reg;
    for (auto n : names)
        if (!out.byName_.count(std::string(n))) out.missing_.emplace_back(n);
    return out;
}

std::optional<uint64_t> Builtins::find(std::string_view name) const {
    auto it = byName_.find(name);
    if (it == byName_.end()) return std::nullopt;
    return it->second;
}
