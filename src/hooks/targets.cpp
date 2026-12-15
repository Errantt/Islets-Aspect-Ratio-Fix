#include "targets.h"
#include <unordered_map>

namespace targets {
std::vector<std::pair<std::string, uint64_t>> selectEvents(const YycScripts& scripts) {
    std::vector<std::pair<std::string, uint64_t>> out;
    for (auto& [name, va] : scripts.withPrefix("gml_Object_")) {
        bool pick = false;
        for (auto p : kEventPrefixes) pick |= name.starts_with(p);
        for (auto s : kEventSuffixes) pick |= name.ends_with(s);
        for (auto n : kEventNames) pick |= name == n;
        if (pick) out.emplace_back(name, va);
    }
    return out;
}

Deduped dedupeByVa(const std::vector<std::pair<std::string, uint64_t>>& in) {
    Deduped d;
    std::unordered_map<uint64_t, std::string> first;
    for (auto& [name, va] : in) {
        auto [it, fresh] = first.try_emplace(va, name);
        if (fresh) d.unique.emplace_back(name, va);
        else d.aliases.emplace_back(name, it->second);
    }
    return d;
}
}  // namespace targets
