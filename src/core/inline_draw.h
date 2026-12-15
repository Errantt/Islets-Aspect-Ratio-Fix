#pragma once
#include <cstdint>
#include <optional>
#include "core/pe_image.h"

// YYC compiles common draw calls (draw_sprite_ext, draw_sprite) into direct calls to
// small engine routines instead of the registered built-ins, so hooking the built-in
// never sees them. Given the built-in, this finds its direct counterpart: the one
// short function, other than the built-in, that calls the same sprite-draw method the
// built-in ends in and the same sprite lookup, and takes its sprite as an argument.
// x86 only for now; nullopt otherwise (and when the match isn't unique).
namespace inline_draw {
std::optional<uint64_t> find(const PeImage& img, uint64_t builtinVa);
// For built-ins whose direct routine is the one they finish by calling (draw_rectangle):
// the target of the last call before the built-in's first return. x86 only.
std::optional<uint64_t> findTail(const PeImage& img, uint64_t builtinVa);
}
