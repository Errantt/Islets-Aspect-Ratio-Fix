#include "trace.h"
#include "core/log.h"
#include <MinHook.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace {
struct Slot {
    std::string name;
    void* orig = nullptr;
    void* target = nullptr;
    trace::ArgFilter filter = nullptr;
    trace::EventAfter after = nullptr;
    trace::ResultFilter result = nullptr;
    bool eventsOnly = false;
};
std::array<Slot, trace::kMaxBuiltins> g_builtins;
std::array<Slot, trace::kMaxScripts> g_scripts;
std::array<Slot, trace::kMaxEvents> g_events;
size_t g_nBuiltins = 0, g_nScripts = 0, g_nEvents = 0;
bool g_verbose = true;

// Which game script/event is running on this thread (innermost last).
constexpr int kMaxDepth = 64;
thread_local const char* t_stack[kMaxDepth];
thread_local int t_depth = 0;

const char* ctxTop() { return t_depth > 0 && t_depth <= kMaxDepth ? t_stack[t_depth - 1] : ""; }

struct CtxGuard {  // pops on return and on exception unwind
    explicit CtxGuard(const char* n) { if (t_depth < kMaxDepth) t_stack[t_depth] = n; ++t_depth; }
    ~CtxGuard() { --t_depth; }
};

template <size_t I>
void builtinDetour(RValue& r, void* self, void* other, int argc, RValue* args) {
    const Slot& s = g_builtins[I];
    const char* ctx = ctxTop();
    if (g_verbose && (!s.eventsOnly || *ctx)) Log::call(s.name, ctx, rvalue::formatArgs(argc, args));
    if (s.filter && args && argc > 0 && argc <= trace::kMaxFilteredArgs) {
        RValue copy[trace::kMaxFilteredArgs];  // the caller's array is never written
        for (int i = 0; i < argc; ++i) copy[i] = args[i];
        if (s.filter(ctx, argc, copy)) {
            if (g_verbose) Log::call("FIX " + s.name, ctx, rvalue::formatArgs(argc, copy));
            reinterpret_cast<trace::BuiltinFn>(s.orig)(r, self, other, argc, copy);
            if (s.result) s.result(ctx, argc, copy, r);
            return;
        }
    }
    reinterpret_cast<trace::BuiltinFn>(s.orig)(r, self, other, argc, args);
    if (s.result) s.result(ctx, argc, args, r);
}

template <size_t I>
RValue& scriptDetour(void* self, void* other, RValue& r, int argc, RValue** args) {
    const Slot& s = g_scripts[I];
    const char* ctx = ctxTop();
    if (g_verbose) Log::call(s.name, ctx, rvalue::formatArgPtrs(argc, args));
    if (s.filter && args && argc > 0 && argc <= trace::kMaxFilteredArgs) {
        bool ok = true;
        RValue copy[trace::kMaxFilteredArgs];  // the caller's values and pointer array are never written
        RValue* ptrs[trace::kMaxFilteredArgs];
        for (int i = 0; i < argc; ++i) {
            if (!args[i]) { ok = false; break; }
            copy[i] = *args[i];
            ptrs[i] = &copy[i];
        }
        if (ok && s.filter(ctx, argc, copy)) {
            if (g_verbose) Log::call("FIX " + s.name, ctx, rvalue::formatArgs(argc, copy));
            CtxGuard g(s.name.c_str());
            return reinterpret_cast<trace::ScriptFn>(s.orig)(self, other, r, argc, ptrs);
        }
    }
    CtxGuard g(s.name.c_str());
    return reinterpret_cast<trace::ScriptFn>(s.orig)(self, other, r, argc, args);
}

template <size_t I>
void eventDetour(void* self, void* other) {
    const Slot& s = g_events[I];
    if (g_verbose) Log::call(s.name, ctxTop(), "");
    CtxGuard g(s.name.c_str());
    reinterpret_cast<trace::EventFn>(s.orig)(self, other);
    if (s.after) s.after(self, other);
}

// Direct draw routines: one slot each. Logged only inside GUI events (the world
// draws thousands a frame).
struct InlineSlot {
    std::string name;
    void* orig = nullptr;
    trace::XFilter filter = nullptr;
    trace::RectFilter rect = nullptr;
};
InlineSlot g_inlineExt, g_inlineSprite, g_inlineRect;
bool guiCtx(const char* ctx) {
    return std::strstr(ctx, "_Draw_64") || std::strstr(ctx, "_Draw_74") || std::strstr(ctx, "_Draw_75");
}
void logInline(const InlineSlot& s, const char* ctx, int sprite, float x, float y, bool fixed) {
    if (!g_verbose || !guiCtx(ctx)) return;
    char buf[96];
    std::snprintf(buf, sizeof buf, "%d, %.3f, %.3f", sprite, x, y);
    Log::call(fixed ? "FIX " + s.name : s.name, ctx, buf);
}
trace::SpriteFit g_extFit = nullptr;
void __cdecl inlineExtDetour(void* self, int sprite, trace::SubImage sub, float x, float y, float xs, float ys, float rot, int col,
                             float a) {
    const char* ctx = ctxTop();
    logInline(g_inlineExt, ctx, sprite, x, y, false);
    if (g_extFit && g_extFit(ctx, sprite, x, y, xs, ys)) {
        static int n = 0;
        if (g_verbose && n++ < 8) {
            char b[160];
            std::snprintf(b, sizeof b, "FIT sprite %d to %.1f,%.1f scale %.4f,%.4f in %s", sprite, x, y, xs, ys, ctx);
            Log::line(b);
        }
    } else if (g_inlineExt.filter && g_inlineExt.filter(ctx, x, y)) logInline(g_inlineExt, ctx, sprite, x, y, true);
    reinterpret_cast<void(__cdecl*)(void*, int, trace::SubImage, float, float, float, float, float, int, float)>(g_inlineExt.orig)(
        self, sprite, sub, x, y, xs, ys, rot, col, a);
}
void __cdecl inlineSpriteDetour(void* self, int sprite, trace::SubImage sub, float x, float y) {
    const char* ctx = ctxTop();
    logInline(g_inlineSprite, ctx, sprite, x, y, false);
    if (g_inlineSprite.filter && g_inlineSprite.filter(ctx, x, y)) logInline(g_inlineSprite, ctx, sprite, x, y, true);
    reinterpret_cast<void(__cdecl*)(void*, int, trace::SubImage, float, float)>(g_inlineSprite.orig)(self, sprite, sub, x, y);
}

void __cdecl inlineRectDetour(float x1, float y1, float x2, float y2, int outline) {
    const char* ctx = ctxTop();
    logInline(g_inlineRect, ctx, -1, x1, x2, false);
    if (g_inlineRect.rect && g_inlineRect.rect(ctx, x1, y1, x2, y2)) logInline(g_inlineRect, ctx, -1, x1, x2, true);
    reinterpret_cast<void(__cdecl*)(float, float, float, float, int)>(g_inlineRect.orig)(x1, y1, x2, y2, outline);
}

template <size_t... I>
constexpr auto builtinTable(std::index_sequence<I...>) { return std::array<void*, sizeof...(I)>{reinterpret_cast<void*>(&builtinDetour<I>)...}; }
template <size_t... I>
constexpr auto scriptTable(std::index_sequence<I...>) { return std::array<void*, sizeof...(I)>{reinterpret_cast<void*>(&scriptDetour<I>)...}; }
template <size_t... I>
constexpr auto eventTable(std::index_sequence<I...>) { return std::array<void*, sizeof...(I)>{reinterpret_cast<void*>(&eventDetour<I>)...}; }

const auto kBuiltinDetours = builtinTable(std::make_index_sequence<trace::kMaxBuiltins>{});
const auto kScriptDetours = scriptTable(std::make_index_sequence<trace::kMaxScripts>{});
const auto kEventDetours = eventTable(std::make_index_sequence<trace::kMaxEvents>{});

template <size_t N, size_t M>
bool add(std::array<Slot, N>& slots, size_t& n, const std::array<void*, M>& detours, const char* name, void* target,
         trace::ArgFilter filter = nullptr) {
    if (n >= N || !target) return false;
    Slot& s = slots[n];
    s.name = name;
    s.target = target;
    s.filter = filter;
    if (MH_CreateHook(target, detours[n], &s.orig) != MH_OK) { s = Slot{}; return false; }
    ++n;
    return true;
}
}  // namespace

namespace trace {
bool init() {
    MH_STATUS st = MH_Initialize();
    return st == MH_OK || st == MH_ERROR_ALREADY_INITIALIZED;
}
bool hookBuiltin(const char* name, void* target, ArgFilter filter, ResultFilter result, bool eventsOnly) {
    if (!add(g_builtins, g_nBuiltins, kBuiltinDetours, name, target, filter)) return false;
    g_builtins[g_nBuiltins - 1].result = result;
    g_builtins[g_nBuiltins - 1].eventsOnly = eventsOnly;
    return true;
}
bool hookInlineDraw(const char* name, void* target, InlineDraw kind, XFilter filter) {
    InlineSlot& s = kind == InlineDraw::SpriteExt ? g_inlineExt : g_inlineSprite;
    if (!target || s.orig) return false;
    void* detour = kind == InlineDraw::SpriteExt ? reinterpret_cast<void*>(&inlineExtDetour)
                                                 : reinterpret_cast<void*>(&inlineSpriteDetour);
    if (MH_CreateHook(target, detour, &s.orig) != MH_OK) { s = InlineSlot{}; return false; }
    s.name = name;
    s.filter = filter;
    return true;
}
void setInlineExtFit(SpriteFit fit) { g_extFit = fit; }
void setVerbose(bool on) { g_verbose = on; }
bool hookInlineRect(const char* name, void* target, RectFilter filter) {
    InlineSlot& s = g_inlineRect;
    if (!target || s.orig) return false;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&inlineRectDetour), &s.orig) != MH_OK) { s = InlineSlot{}; return false; }
    s.name = name;
    s.rect = filter;
    return true;
}
bool hookScript(const char* name, void* target, ArgFilter filter) {
    return add(g_scripts, g_nScripts, kScriptDetours, name, target, filter);
}
bool hookEvent(const char* name, void* target, EventAfter after) {
    if (!add(g_events, g_nEvents, kEventDetours, name, target)) return false;
    g_events[g_nEvents - 1].after = after;
    return true;
}
bool enableAll() { return MH_EnableHook(MH_ALL_HOOKS) == MH_OK; }
size_t hookCount() { return g_nBuiltins + g_nScripts + g_nEvents; }

void shutdown() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    for (auto& s : g_builtins) s = Slot{};
    for (auto& s : g_scripts) s = Slot{};
    for (auto& s : g_events) s = Slot{};
    g_inlineExt = InlineSlot{};
    g_inlineSprite = InlineSlot{};
    g_inlineRect = InlineSlot{};
    g_nBuiltins = g_nScripts = g_nEvents = 0;
}
}  // namespace trace
