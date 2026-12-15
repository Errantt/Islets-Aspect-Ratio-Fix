#include "diag.h"

namespace diag {
BuildInfo identify(const PeImage& img, std::span<const uint8_t> fileBytes) {
    static const char* kKnown[] = {".text", ".rdata", ".data", ".pdata", ".mydata", "_RDATA", ".rsrc",
                                   ".reloc", ".tls", ".CRT", ".idata", ".gfids", ".00cfg", ".didat", ".fptable"};
    BuildInfo info;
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
