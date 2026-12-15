#include <windows.h>
#include "fixtures.h"
#include "core/builtins.h"
#include "core/inline_draw.h"
#include "core/pe_image.h"

// YYC compiles draw_sprite_ext / draw_sprite into direct calls to small engine
// routines that skip the registered built-ins. Each is the one short function, other
// than the built-in itself, that calls the same sprite-draw method the built-in ends in.
TEST(inline_draw_resolves_steam_sprite_routines) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 2> names = {"draw_sprite_ext", "draw_sprite"};
    auto b = Builtins::build(*img, names);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(inline_draw::find(*img, *b->find("draw_sprite_ext")) == 0x1a75580ull);
    CHECK(inline_draw::find(*img, *b->find("draw_sprite")) == 0x1a75510ull);
}

TEST(inline_draw_finds_nothing_for_a_non_draw_builtin) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 1> names = {"room_goto"};
    auto b = Builtins::build(*img, names);
    if (!b || !b->find("room_goto")) { CHECK(false); return; }
    CHECK(!inline_draw::find(*img, *b->find("room_goto")).has_value());
}

// draw_rectangle's direct routine is what the built-in itself ends by calling.
TEST(inline_draw_resolves_steam_rectangle_routine) {
    auto img = PeImage::fromFile(steamExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 1> names = {"draw_rectangle"};
    auto b = Builtins::build(*img, names);
    if (!b || !b->find("draw_rectangle")) { CHECK(false); return; }
    CHECK(inline_draw::findTail(*img, *b->find("draw_rectangle")) == 0x1a8e550ull);
}

// GOG and Epic ship the same x64 exe. Its direct routines take the subimage as a float
// (xmm2) and open with xorps xmm0,xmm0 ; comiss xmm0,xmm2; draw_sprite's ends in a jump.
TEST(inline_draw_resolves_x64_sprite_routines) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 2> names = {"draw_sprite_ext", "draw_sprite"};
    auto b = Builtins::build(*img, names);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(inline_draw::find(*img, *b->find("draw_sprite_ext")) == 0x14194bde0ull);
    CHECK(inline_draw::find(*img, *b->find("draw_sprite")) == 0x14194bd60ull);
}

TEST(inline_draw_finds_nothing_for_a_non_draw_builtin_x64) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 1> names = {"room_goto"};
    auto b = Builtins::build(*img, names);
    if (!b || !b->find("room_goto")) { CHECK(false); return; }
    CHECK(!inline_draw::find(*img, *b->find("room_goto")).has_value());
}

// x64 draw_rectangle tail-jumps to its direct routine.
TEST(inline_draw_resolves_x64_rectangle_routine) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    constexpr std::array<std::string_view, 1> names = {"draw_rectangle"};
    auto b = Builtins::build(*img, names);
    if (!b || !b->find("draw_rectangle")) { CHECK(false); return; }
    CHECK(inline_draw::findTail(*img, *b->find("draw_rectangle")) == 0x1419690b0ull);
}
