#include "fixtures.h"
#include "core/pe_image.h"

TEST(pe_reads_image_base_and_sections) {
    auto img = PeImage::fromFile(isletsExeBytes());
    CHECK(img.has_value());
    if (!img) return;
    CHECK(img->imageBase() == 0x140000000ull);
    CHECK(img->section(".text") != nullptr);
    CHECK(img->section(".data") != nullptr);
    CHECK(img->section(".nope") == nullptr);
}

TEST(pe_atVa_maps_and_rejects) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    const uint8_t* p = img->atVa(0x141c46a4a);  // "gml_Script_set_resolution"
    CHECK(p && std::string(reinterpret_cast<const char*>(p)) == "gml_Script_set_resolution");
    CHECK(img->atVa(0x100) == nullptr);
    CHECK(img->atVa(0x1F0000000ull) == nullptr);
}

TEST(pe_findAll_in_section) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    std::string s = "gml_Script_set_resolution";
    std::vector<uint8_t> needle(s.begin(), s.end());
    needle.push_back(0);
    auto hits = img->findAll(needle, ".rdata");
    CHECK(hits.size() == 1 && hits[0] == 0x141c46a4a);
    CHECK(img->findAll(needle, ".text").empty());
}

TEST(pe_rejects_non_pe) {
    std::vector<uint8_t> junk(4096, 0x41);
    CHECK(!PeImage::fromFile(junk).has_value());
}

// Steam ships the 32-bit runtime.
TEST(pe_reads_steam_pe32) {
    auto img = PeImage::fromFile(steamExeBytes());
    CHECK(img.has_value());
    if (!img) return;
    CHECK(!img->is64());
    CHECK(img->imageBase() == 0x400000ull);
    const uint8_t* p = img->atVa(0x1dfbe74);  // "camera_set_view_size"
    CHECK(p && std::string(reinterpret_cast<const char*>(p)) == "camera_set_view_size");
}

TEST(pe_epic_is_64) {
    auto img = PeImage::fromFile(isletsExeBytes());
    CHECK(img && img->is64());
}
