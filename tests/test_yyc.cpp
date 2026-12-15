#include "fixtures.h"
#include "core/pe_image.h"
#include "core/yyc_scripts.h"

TEST(yyc_finds_known_scripts) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    CHECK(s.has_value());
    if (!s) return;
    CHECK(s->find("gml_Script_set_resolution") == 0x1402AC6F0ull);
    CHECK(s->find("gml_Object_oCamera_Step_0") == 0x141248AB0ull);
    CHECK(s->count() > 4000);
}

TEST(yyc_missing_name_is_nullopt) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    if (!s) { CHECK(false); return; }
    CHECK(!s->find("gml_Script_does_not_exist").has_value());
}

TEST(yyc_lists_by_prefix) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    if (!s) { CHECK(false); return; }
    auto cams = s->withPrefix("gml_Object_oCamera_");
    CHECK(cams.size() >= 10);  // oCamera_* and oCamera_noplayer_* events
    for (auto& [name, va] : cams) CHECK(name.rfind("gml_Object_oCamera_", 0) == 0 && va != 0);
}

// Review Focus 1: an encrypted/not-yet-unpacked .data must not validate.
TEST(yyc_rejects_garbage_data) {
    std::vector<uint8_t> bytes = isletsExeBytes();
    auto img0 = PeImage::fromFile(bytes);
    if (!img0) { CHECK(false); return; }
    const auto* d = img0->section(".data");
    std::fill(bytes.begin() + d->rawOffset, bytes.begin() + d->rawOffset + d->rawSize, uint8_t(0xCC));
    auto img = PeImage::fromFile(bytes);
    CHECK(img.has_value());
    if (img) CHECK(!YycScripts::build(*img).has_value());
}

// Steam (32-bit): entries are { name, func, info } of 4-byte pointers, stride 12.
TEST(yyc_finds_known_scripts_steam) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    CHECK(s.has_value());
    if (!s) return;
    CHECK(s->find("gml_Script_set_resolution") == 0x65c040ull);
    CHECK(s->find("gml_Object_oCamera_Step_0") == 0x1459c30ull);
    CHECK(s->count() > 4000);
}
