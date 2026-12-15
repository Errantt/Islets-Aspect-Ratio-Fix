#include "test.h"
#include "core/log.h"
#include "hooks/trace.h"
#include <filesystem>
#include <fstream>
#include <string>

// Stand-ins with the real GameMaker signatures.
static volatile int g_sink = 0;
__declspec(noinline) void fakeBuiltin(RValue& result, void*, void*, int argc, RValue* args) {
    result.kind = 0;
    result.real = argc ? args[0].real * 2 : -1;
    g_sink = g_sink + 1;
}
__declspec(noinline) void fakeEvent(void* self, void* other) {
    RValue r{}, a[2]{};
    a[0].real = 1920; a[1].real = 1080;
    fakeBuiltin(r, self, other, 2, a);
    g_sink = g_sink + int(r.real);
}
__declspec(noinline) RValue& fakeScript(void*, void*, RValue& result, int argc, RValue** args) {
    result.kind = 0;
    result.real = argc ? args[0]->real + 1 : 0;
    g_sink = g_sink + 1;
    return result;
}

static std::string readAll(const std::wstring& p) {
    std::ifstream f(p);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

TEST(trace_logs_builtin_with_event_context_and_passes_through) {
    auto p = (std::filesystem::temp_directory_path() / L"iuf_test_trace.log").wstring();
    std::filesystem::remove(p);
    Log::open(p, 1 << 20);
    CHECK(trace::init());
    CHECK(trace::hookBuiltin("camera_set_view_size", reinterpret_cast<void*>(&fakeBuiltin)));
    CHECK(trace::hookEvent("gml_Object_oCamera_Step_0", reinterpret_cast<void*>(&fakeEvent)));
    CHECK(trace::hookScript("gml_Script_set_resolution", reinterpret_cast<void*>(&fakeScript)));
    CHECK(trace::enableAll());

    fakeEvent(nullptr, nullptr);
    RValue r{}, a{};
    a.real = 41;
    RValue* ap = &a;
    RValue& out = fakeScript(nullptr, nullptr, r, 1, &ap);
    CHECK(&out == &r && r.real == 42);  // return value and result untouched by the hook

    RValue r2{}, b[1]{};
    b[0].real = 5;
    fakeBuiltin(r2, nullptr, nullptr, 1, b);
    CHECK(r2.real == 10);  // still runs the original

    trace::shutdown();
    Log::close();
    std::string log = readAll(p);
    CHECK(log.find("CALL camera_set_view_size gml_Object_oCamera_Step_0 1920.000, 1080.000") != std::string::npos);
    CHECK(log.find("CALL gml_Object_oCamera_Step_0 - ") != std::string::npos);
    CHECK(log.find("CALL gml_Script_set_resolution - 41.000") != std::string::npos);
    CHECK(log.find("CALL camera_set_view_size - 5.000") != std::string::npos);  // context stack popped
}

static bool doubleFirstArg(const char*, int argc, RValue* args) {
    if (argc < 1) return false;
    args[0].real *= 2;
    return true;
}

TEST(trace_filter_changes_what_the_original_sees_not_the_callers_args) {
    auto p = (std::filesystem::temp_directory_path() / L"iuf_test_filter.log").wstring();
    std::filesystem::remove(p);
    Log::open(p, 1 << 20);
    CHECK(trace::init());
    CHECK(trace::hookBuiltin("camera_set_view_size", reinterpret_cast<void*>(&fakeBuiltin), &doubleFirstArg));
    CHECK(trace::enableAll());

    RValue r{}, a[1]{};
    a[0].real = 5;
    fakeBuiltin(r, nullptr, nullptr, 1, a);
    CHECK(r.real == 20);       // original saw 10 and doubled it
    CHECK(a[0].real == 5);     // caller's array untouched

    trace::shutdown();
    Log::close();
    std::string log = readAll(p);
    CHECK(log.find("CALL camera_set_view_size - 5.000") != std::string::npos);
    CHECK(log.find("FIX camera_set_view_size - 10.000") != std::string::npos);
}

static int g_afterCalls = 0;
static int g_sinkAtAfter = 0;
static void* g_afterSelf = nullptr;
static void afterStep(void* self, void*) { ++g_afterCalls; g_afterSelf = self; g_sinkAtAfter = g_sink; }

TEST(trace_event_after_hook_runs_after_the_original) {
    CHECK(trace::init());
    CHECK(trace::hookEvent("gml_Object_oCamera_Step_0", reinterpret_cast<void*>(&fakeEvent), &afterStep));
    CHECK(trace::enableAll());
    g_afterCalls = 0;
    int before = g_sink;
    int self = 0;
    fakeEvent(&self, nullptr);
    trace::shutdown();
    CHECK(g_afterCalls == 1);
    CHECK(g_afterSelf == &self);
    CHECK(g_sinkAtAfter != before);  // the original had already run
}

static void setResultTo7(const char*, int, RValue*, RValue& r) { r.kind = 0; r.real = 7; }

TEST(trace_result_filter_rewrites_the_return_value) {
    CHECK(trace::init());
    CHECK(trace::hookBuiltin("display_get_gui_width", reinterpret_cast<void*>(&fakeBuiltin), nullptr, &setResultTo7));
    CHECK(trace::enableAll());
    RValue r{}, a[1]{};
    a[0].real = 5;
    fakeBuiltin(r, nullptr, nullptr, 1, a);
    trace::shutdown();
    CHECK(r.real == 7);
}

TEST(trace_script_filter_changes_what_the_script_sees_not_the_callers_args) {
    CHECK(trace::init());
    CHECK(trace::hookScript("gml_Script_scribble_draw", reinterpret_cast<void*>(&fakeScript), &doubleFirstArg));
    CHECK(trace::enableAll());
    RValue r{}, a{};
    a.real = 5;
    RValue* ap = &a;
    RValue& out = fakeScript(nullptr, nullptr, r, 1, &ap);
    trace::shutdown();
    CHECK(&out == &r && r.real == 11);  // the script saw 10
    CHECK(a.real == 5 && ap == &a);     // caller's value and pointer untouched
}

// The direct routines' subimage: int on 32-bit, a float (xmm2) on x64.
__declspec(noinline) void fakeInlineExt(void*, int, trace::SubImage sub, float x, float y, float, float, float, int, float a) {
    g_sink = g_sink + int(x) + int(y) + int(a * 10) + int(sub * 100);
}
__declspec(noinline) void fakeInlineSprite(void*, int, trace::SubImage sub, float x, float y) {
    g_sink = g_sink + int(x) + int(y) + int(sub * 100);
}
static bool addTen(const char*, float& x, float&) { x += 10; return true; }
static bool addTenBoth(const char*, float& a, float&, float& b, float&) { a += 10; b += 10; return true; }
TEST(trace_inline_draw_hooks_see_and_move_x) {
    CHECK(trace::init());
    CHECK(trace::hookInlineDraw("yyc draw_sprite_ext", reinterpret_cast<void*>(&fakeInlineExt), trace::InlineDraw::SpriteExt, &addTen));
    CHECK(trace::hookInlineDraw("yyc draw_sprite", reinterpret_cast<void*>(&fakeInlineSprite), trace::InlineDraw::Sprite, &addTen));
    CHECK(trace::enableAll());
    int before = g_sink;
    fakeInlineExt(nullptr, 1, 3, 5, 7, 1, 1, 0, 0, 1);
    CHECK(g_sink - before == 15 + 7 + 10 + 300);  // the original saw x + 10, other args intact
    before = g_sink;
    fakeInlineSprite(nullptr, 1, 3, 5, 7);
    CHECK(g_sink - before == 15 + 7 + 300);
    trace::shutdown();
}

__declspec(noinline) void fakeInlineRect(float x1, float y1, float x2, float y2, int outline) {
    g_sink = g_sink + int(x1) + int(y1) + int(x2) + int(y2) + outline;
}
TEST(trace_inline_rectangle_moves_both_x) {
    CHECK(trace::init());
    CHECK(trace::hookInlineRect("yyc draw_rectangle", reinterpret_cast<void*>(&fakeInlineRect), &addTenBoth));
    CHECK(trace::enableAll());
    int before = g_sink;
    fakeInlineRect(100, 1, 200, 2, 1);
    trace::shutdown();
    CHECK(g_sink - before == 110 + 1 + 210 + 2 + 1);
}

// Release (Trace=0): nothing is logged per call, and every fix still applies.
TEST(trace_quiet_mode_still_applies_fixes) {
    trace::setVerbose(false);
    CHECK(trace::init());
    CHECK(trace::hookInlineDraw("yyc draw_sprite", reinterpret_cast<void*>(&fakeInlineSprite), trace::InlineDraw::Sprite, &addTen));
    CHECK(trace::enableAll());
    int before = g_sink;
    fakeInlineSprite(nullptr, 1, 0, 5, 7);
    CHECK(g_sink - before == 15 + 7);
    trace::shutdown();
    trace::setVerbose(true);
}
