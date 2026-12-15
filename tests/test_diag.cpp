#include "fixtures.h"
#include "core/diag.h"
#include "core/pe_image.h"
#include <algorithm>

TEST(diag_identifies_epic_build) {
    const auto& bytes = isletsExeBytes();
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    BuildInfo info = diag::identify(*img, bytes);
    CHECK(info.packer == "none");
    CHECK(info.sha256.size() == 64);
    CHECK(info.size == bytes.size());
    CHECK(std::find(info.sections.begin(), info.sections.end(), ".mydata") != info.sections.end());
}

TEST(diag_flags_steamstub_bind_section) {
    std::vector<uint8_t> bytes = isletsExeBytes();
    auto img0 = PeImage::fromFile(bytes);
    if (!img0) { CHECK(false); return; }
    // Rename ".mydata" to ".bind" in the section header to simulate SteamStub.
    const auto* s = img0->section(".mydata");
    std::copy_n(".bind\0\0\0", 8, bytes.begin() + s->headerOffset);
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    CHECK(diag::identify(*img, bytes).packer == "steamstub");
}

TEST(diag_identifies_steam_build) {
    const auto& bytes = steamExeBytes();
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    BuildInfo info = diag::identify(*img, bytes);
    CHECK(info.packer == "none");
    CHECK(info.peTimestamp == 0x63288999u);
}
