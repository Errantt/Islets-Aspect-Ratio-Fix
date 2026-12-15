#include <windows.h>
#include "fixtures.h"
#include "core/builtins.h"
#include "core/pe_image.h"

TEST(builtins_resolve_from_registration) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto b = Builtins::build(*img, kTracedBuiltins);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->find("camera_set_view_size") == 0x1419B3E50ull);
    CHECK(b->find("surface_resize") == 0x141949160ull);
    CHECK(b->find("window_set_size") == 0x141949F10ull);
    CHECK(b->find("display_set_gui_size") == 0x141A53320ull);
    CHECK(b->registrationVa() == 0x1419AAAF0ull);
    CHECK(b->count() == kTracedBuiltins.size());
}

TEST(builtins_unknown_name_is_missing) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    static constexpr std::string_view names[] = {"camera_set_view_size", "not_a_builtin"};
    auto b = Builtins::build(*img, names);
    if (!b) { CHECK(false); return; }
    CHECK(b->find("camera_set_view_size").has_value());
    CHECK(!b->find("not_a_builtin").has_value());
    CHECK(b->missing().size() == 1 && b->missing()[0] == "not_a_builtin");
}

// Review Focus 1: encrypted .text (SteamStub before unpack) must resolve nothing.
TEST(builtins_reject_garbage_text) {
    std::vector<uint8_t> bytes = isletsExeBytes();
    auto img0 = PeImage::fromFile(bytes);
    if (!img0) { CHECK(false); return; }
    const auto* t = img0->section(".text");
    for (uint32_t i = 0; i < t->rawSize; ++i) bytes[t->rawOffset + i] = uint8_t(i * 131 + 7);
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    CHECK(!Builtins::build(*img, kTracedBuiltins).has_value());
}

// A lone 'lea rdx,fn / lea rcx,"name" / call X' (like test_trace.cpp's own hook
// calls in this exe) must not pass as the engine's registration routine.
TEST(builtins_ignore_lookalike_in_test_exe) {
    auto img = PeImage::fromModule(GetModuleHandleW(nullptr));
    CHECK(img.has_value());
    if (img) CHECK(!Builtins::build(*img, kTracedBuiltins).has_value());
}

// Steam (32-bit): push flag ; push argc ; push fn ; push name ; call Function_Add
TEST(builtins_resolve_from_registration_steam) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    auto b = Builtins::build(*img, kTracedBuiltins);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->find("camera_set_view_size") == 0x1ad00e0ull);
    CHECK(b->find("window_set_size") == 0x1a73df0ull);
    CHECK(b->find("surface_resize") == 0x1a732c0ull);
    CHECK(b->find("display_set_gui_size") == 0x1b586a0ull);
    CHECK(b->registrationVa() == 0x1ac8040ull);
    CHECK(b->count() == kTracedBuiltins.size());
}

TEST(builtins_reject_garbage_text_steam) {
    std::vector<uint8_t> bytes = steamExeBytes();
    auto img0 = PeImage::fromFile(bytes);
    if (!img0) { CHECK(false); return; }
    const auto* t = img0->section(".text");
    for (uint32_t i = 0; i < t->rawSize; ++i) bytes[t->rawOffset + i] = uint8_t(i * 131 + 7);
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    CHECK(!Builtins::build(*img, kTracedBuiltins).has_value());
}

// Engine variables register like functions (push getter ; push name ; call), through their own routine.
TEST(engine_vars_resolve_steam) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    auto v = Builtins::build(*img, kEngineVars);
    CHECK(v.has_value());
    if (!v) return;
    CHECK(v->find("room_width") == 0x1ac2c70ull);
    CHECK(v->find("application_surface") == 0x1ac00f0ull);
    CHECK(v->find("bbox_left") == 0x1ac1040ull);
    CHECK(v->find("room").has_value() && v->find("bbox_right").has_value());
    CHECK(v->missing().empty());
    CHECK(v->registrationVa() == 0x1a65d60ull);
}

// x64 registers vertex_submit twice, the second time through another routine: the stray is ignored.
TEST(builtins_ignore_a_second_registration_elsewhere_epic) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 2> names = {"camera_set_view_size", "vertex_submit"};
    auto b = Builtins::build(*img, names);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->registrationVa() == 0x1419AAAF0ull);
    CHECK(b->find("vertex_submit").has_value() && b->missing().empty());
}
