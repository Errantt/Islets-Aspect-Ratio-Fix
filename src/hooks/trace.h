#pragma once
#include "core/rvalue.h"
#include <cstddef>

// Observe-only hooks. Every detour logs, then calls the original with the same
// arguments and returns its result unchanged.
namespace trace {
using BuiltinFn = void (*)(RValue& result, void* self, void* other, int argc, RValue* args);
using ScriptFn = RValue& (*)(void* self, void* other, RValue& result, int argc, RValue** args);
using EventFn = void (*)(void* self, void* other);
// May edit a copy of a built-in's arguments before the original runs; returns true
// if it changed anything (the changed arguments are then logged as FIX).
using ArgFilter = bool (*)(const char* ctx, int argc, RValue* args);
constexpr int kMaxFilteredArgs = 16;
// May rewrite a built-in's return value after the original ran.
using ResultFilter = void (*)(const char* ctx, int argc, RValue* args, RValue& result);
// Runs on the game thread right after an event's original code.
using EventAfter = void (*)(void* self, void* other);

constexpr size_t kMaxBuiltins = 128;
constexpr size_t kMaxScripts = 64;
constexpr size_t kMaxEvents = 1024;

bool init();
// Each returns false if the slot table is full or MinHook refuses the target.
// eventsOnly: log calls only when made inside a hooked script or event (for hot draw calls).
bool hookBuiltin(const char* name, void* target, ArgFilter filter = nullptr, ResultFilter result = nullptr,
                 bool eventsOnly = false);
// filter: as for built-ins; the script sees changed copies, the caller's values stay.
// Direct draw routines YYC compiles draw_sprite_ext / draw_sprite into (cdecl:
// self, sprite, subimage, x, y[, xscale, yscale, rotation, colour, alpha]).
enum class InlineDraw { SpriteExt, Sprite };
// The direct sprite routines take the subimage as an int on 32-bit and a float on x64.
#if defined(_WIN64)
using SubImage = float;
#else
using SubImage = int;
#endif
using XFilter = bool (*)(const char* ctx, float& x, float& y);
bool hookInlineDraw(const char* name, void* target, InlineDraw kind, XFilter filter);
// draw_sprite_ext's direct routine only: a filter that may move and scale the whole sprite.
using SpriteFit = bool (*)(const char* ctx, int sprite, float& x, float& y, float& xs, float& ys);
void setInlineExtFit(SpriteFit fit);
// draw_rectangle's direct routine: (x1, y1, x2, y2, outline); the filter sees all four.
using RectFilter = bool (*)(const char* ctx, float& x1, float& y1, float& x2, float& y2);
bool hookInlineRect(const char* name, void* target, RectFilter filter);
// Per-call logging (on by default, for tests and Trace=1). Off: nothing is formatted or
// written per call; every filter still applies.
void setVerbose(bool on);
bool hookScript(const char* name, void* target, ArgFilter filter = nullptr);
bool hookEvent(const char* name, void* target, EventAfter after = nullptr);
bool enableAll();
size_t hookCount();
void shutdown();
}  // namespace trace
