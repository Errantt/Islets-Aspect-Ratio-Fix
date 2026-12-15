#pragma once
#include "pe_image.h"
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The YYC compiler emits a table of { const char* name; void* func; void* info; }
// for every compiled script and object event (gml_Script_*, gml_GlobalScript_*,
// gml_Object_*). This finds that table by structure and maps names to code VAs.
class YycScripts {
public:
    static std::optional<YycScripts> build(const PeImage& img);
    std::optional<uint64_t> find(std::string_view gmlName) const;
    std::vector<std::pair<std::string, uint64_t>> withPrefix(std::string_view prefix) const;
    size_t count() const { return byName_.size(); }
    uint64_t tableVa() const { return tableVa_; }

private:
    std::map<std::string, uint64_t, std::less<>> byName_;
    uint64_t tableVa_ = 0;
};
