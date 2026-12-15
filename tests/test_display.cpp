#include "test.h"
#include "fix/display.h"
#include "core/rvalue.h"
#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <filesystem>
#include <fstream>

static bool near(double a, double b) { return std::fabs(a - b) < 0.01; }

TEST(display_horplus_widens_16x9_view_keeping_height) {
    const double ultrawide = 3440.0 / 1440.0;
    CHECK(near(display::horPlusWidth(2880, 1620, ultrawide), 1620 * ultrawide));  // 3870
    CHECK(near(display::horPlusWidth(2496.02, 1404.01, ultrawide), 1404.01 * ultrawide));
}

TEST(display_horplus_leaves_non_16x9_and_narrow_screens_alone) {
    CHECK(display::horPlusWidth(1000, 1000, 3440.0 / 1440.0) == 1000);  // not a 16:9 view
    CHECK(display::horPlusWidth(2880, 1620, 16.0 / 9.0) == 2880);       // 16:9 screen
    CHECK(display::horPlusWidth(2880, 1620, 16.0 / 10.0) == 2880);      // narrower: Vert- is not our job here
    CHECK(display::horPlusWidth(2880, 0, 2.4) == 2880);                 // no divide by zero
}

TEST(display_base_surface_is_exactly_1920x1080) {
    CHECK(display::isBaseSurface(1920, 1080));
    CHECK(!display::isBaseSurface(2048, 2048));
    CHECK(!display::isBaseSurface(1920, 1200));
}

TEST(display_settings_defaults_and_reads) {
    auto missing = display::loadSettings(L"C:\\nonexistent\\nope.ini");
    CHECK(missing.enabled && missing.window && missing.horPlus && missing.surfaces);
    CHECK(missing.appSurface && missing.viewport && missing.appSurfaceId == -1);
    CHECK(missing.width == 0 && missing.height == 0);

    auto p = std::filesystem::temp_directory_path() / L"iuf_display.ini";
    std::ofstream(p) << "[Display]\nEnabled=1\nWindow=0\nHorPlus=1\nSurfaces=0\nAppSurface=0\nViewport=1\nWidth=2560\nHeight=1080\n";
    auto s = display::loadSettings(p.wstring());
    CHECK(s.enabled && !s.window && s.horPlus && !s.surfaces && !s.appSurface && s.viewport);
    CHECK(s.width == 2560 && s.height == 1080);
}

TEST(display_screen_uses_override_else_desktop) {
    display::Settings s{};
    s.width = 2560; s.height = 1080;
    auto o = display::screenSize(s);
    CHECK(o.w == 2560 && o.h == 1080);
    s.width = s.height = 0;
    auto d = display::screenSize(s);
    CHECK(d.w > 0 && d.h > 0);  // the desktop's real mode, unaffected by DPI scaling
}

static RValue num(double d) { RValue v{}; v.real = d; v.kind = 0; return v; }

static display::Settings all(bool on) {
    display::Settings s{};
    s.enabled = s.window = s.horPlus = s.surfaces = s.appSurface = s.viewport = on;
    s.hud = s.edgeBars = s.pillarboxMenus = on;
    s.width = 3440; s.height = 1440;
    s.appSurfaceId = 0;  // fixed id; auto-detect has its own test
    return s;
}

TEST(display_filters_apply_live_settings) {
    display::publish(all(true));
    RValue cam[3] = {num(5194), num(2880), num(1620)};
    CHECK(display::filterViewSize("gml_Object_oCamera_Step_0", 3, cam));
    CHECK(cam[0].real == 5194 && cam[2].real == 1620 && near(cam[1].real, 1620 * 3440.0 / 1440.0));

    RValue win[2] = {num(1920), num(1080)};
    CHECK(display::filterWindowSize("", 2, win));
    CHECK(win[0].real == 3440 && win[1].real == 1440);

    RValue surf[2] = {num(1920), num(1080)}, small[2] = {num(218), num(218)};
    CHECK(display::filterSurfaceCreate("", 2, surf));
    CHECK(surf[0].real == 3440 && surf[1].real == 1440);
    CHECK(!display::filterSurfaceCreate("", 2, small));
}

TEST(display_filters_off_change_nothing) {
    display::publish(all(false));
    RValue cam[3] = {num(1), num(2880), num(1620)}, win[2] = {num(1920), num(1080)};
    CHECK(!display::filterViewSize("", 3, cam) && cam[1].real == 2880);
    CHECK(!display::filterWindowSize("", 2, win) && win[0].real == 1920);

    auto s = all(true);
    s.enabled = false;  // master switch wins
    display::publish(s);
    CHECK(!display::filterViewSize("", 3, cam));
}

TEST(display_filters_ignore_non_numbers_and_short_arg_lists) {
    display::publish(all(true));
    RValue str[3] = {num(1), num(2880), num(1620)};
    str[1].kind = 1;  // string
    CHECK(!display::filterViewSize("", 3, str));
    RValue one[1] = {num(1920)};
    CHECK(!display::filterWindowSize("", 1, one));
}

TEST(display_describe_names_screen_and_switches) {
    display::publish(all(true));
    std::string d = display::describe();
    CHECK(d.find("screen=3440x1440") != std::string::npos);
    CHECK(d.find("horplus=1") != std::string::npos);
}

// ---- after-camera-step: live re-apply, frame and view-port resize ----
namespace {
struct Call { std::string fn; std::vector<double> args; };
std::vector<Call> g_calls;
double g_surfW = 1920, g_surfH = 1080, g_portW = 1920, g_portH = 1080;

void record(const char* fn, int argc, RValue* a) {
    Call c{fn, {}};
    for (int i = 0; i < argc; ++i) c.args.push_back(a[i].real);
    g_calls.push_back(c);
}
void fSetView(RValue&, void*, void*, int n, RValue* a) { record("camera_set_view_size", n, a); }
void fResize(RValue&, void*, void*, int n, RValue* a) { record("surface_resize", n, a); g_surfW = a[1].real; g_surfH = a[2].real; }
void fSurfW(RValue& r, void*, void*, int, RValue*) { r = num(g_surfW); }
void fSurfH(RValue& r, void*, void*, int, RValue*) { r = num(g_surfH); }
void fPortW(RValue& r, void*, void*, int, RValue*) { r = num(g_portW); }
void fPortH(RValue& r, void*, void*, int, RValue*) { r = num(g_portH); }
void fSetPortW(RValue&, void*, void*, int n, RValue* a) { record("view_set_wport", n, a); g_portW = a[1].real; }
void fSetPortH(RValue&, void*, void*, int n, RValue* a) { record("view_set_hport", n, a); g_portH = a[1].real; }

void bindFakes() {
    display::bind("camera_set_view_size", reinterpret_cast<void*>(&fSetView));
    display::bind("surface_resize", reinterpret_cast<void*>(&fResize));
    display::bind("surface_get_width", reinterpret_cast<void*>(&fSurfW));
    display::bind("surface_get_height", reinterpret_cast<void*>(&fSurfH));
    display::bind("view_get_wport", reinterpret_cast<void*>(&fPortW));
    display::bind("view_get_hport", reinterpret_cast<void*>(&fPortH));
    display::bind("view_set_wport", reinterpret_cast<void*>(&fSetPortW));
    display::bind("view_set_hport", reinterpret_cast<void*>(&fSetPortH));
    g_calls.clear();
    g_surfW = 1920; g_surfH = 1080; g_portW = 1920; g_portH = 1080;
}
int count(const char* fn) { int n = 0; for (auto& c : g_calls) n += c.fn == fn; return n; }
const Call* last(const char* fn) { const Call* p = nullptr; for (auto& c : g_calls) if (c.fn == fn) p = &c; return p; }
}  // namespace

TEST(display_camera_step_reapplies_horplus_when_toggled_live) {
    bindFakes();
    auto s = all(true);
    s.appSurface = s.viewport = false;
    display::publish(s);
    RValue cam[3] = {num(7), num(2880), num(1620)};
    display::filterViewSize("gml_Object_oCamera_Step_0", 3, cam);  // the game's own request, widened
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 0);  // already what we want

    s.horPlus = false;
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    auto* c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({7, 2880, 1620}));  // back to the game's 16:9

    s.horPlus = true;
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    c = last("camera_set_view_size");
    CHECK(c && c->args[0] == 7 && near(c->args[1], 1620 * 3440.0 / 1440.0) && c->args[2] == 1620);
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 2);  // applied once per change, not every frame
}

TEST(display_camera_step_resizes_frame_and_port_to_screen) {
    bindFakes();
    display::publish(all(true));  // appSurface and viewport on
    display::afterCameraStep(nullptr, nullptr);
    auto* r = last("surface_resize");
    CHECK(r && r->args == std::vector<double>({display::kApplicationSurface, 3440, 1440}));
    auto* pw = last("view_set_wport");
    auto* ph = last("view_set_hport");
    CHECK(pw && pw->args == std::vector<double>({0, 3440}));
    CHECK(ph && ph->args == std::vector<double>({0, 1440}));

    display::afterCameraStep(nullptr, nullptr);  // already the right size: nothing more
    CHECK(count("surface_resize") == 1 && count("view_set_wport") == 1);
}

TEST(display_camera_step_does_nothing_when_disabled) {
    bindFakes();
    auto s = all(true);
    s.enabled = false;
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("surface_resize") == 0 && count("view_set_wport") == 0);
}

namespace {
void fExistsBool(RValue& r, void*, void*, int, RValue*) { r = RValue{}; r.i64 = 1; r.kind = 13; }  // bool true
}
TEST(display_frame_resize_accepts_bool_surface_exists) {
    bindFakes();
    display::bind("surface_exists", reinterpret_cast<void*>(&fExistsBool));
    display::publish(all(true));
    display::afterCameraStep(nullptr, nullptr);
    display::bind("surface_exists", nullptr);
    CHECK(count("surface_resize") == 1);
}

namespace {
// The runtime keeps a bool's value in the double: true is 1.0, whose low 32 bits are 0.
void fExistsBoolAsDouble(RValue& r, void*, void*, int, RValue*) { r = RValue{}; r.real = 1.0; r.kind = 13; }
}
TEST(display_frame_resize_reads_bool_stored_as_double) {
    bindFakes();
    display::bind("surface_exists", reinterpret_cast<void*>(&fExistsBoolAsDouble));
    display::publish(all(true));
    display::afterCameraStep(nullptr, nullptr);
    display::bind("surface_exists", nullptr);
    CHECK(count("surface_resize") == 1);
}

namespace {
// Several surfaces by id, as in the game: only 5 is the 1920x1080 frame.
std::map<int, std::pair<double, double>> g_byId;
int idOf(RValue* a) { return int(a[0].real); }
void fExistsId(RValue& r, void*, void*, int, RValue* a) { r = num(g_byId.count(idOf(a)) ? 1.0 : 0.0); }
void fWId(RValue& r, void*, void*, int, RValue* a) { r = num(g_byId.count(idOf(a)) ? g_byId[idOf(a)].first : -1); }
void fHId(RValue& r, void*, void*, int, RValue* a) { r = num(g_byId.count(idOf(a)) ? g_byId[idOf(a)].second : -1); }
void fResizeId(RValue&, void*, void*, int n, RValue* a) { record("surface_resize", n, a); g_byId[idOf(a)] = {a[1].real, a[2].real}; }
}

TEST(display_frame_auto_detects_the_1920x1080_surface) {
    bindFakes();
    display::bind("surface_exists", reinterpret_cast<void*>(&fExistsId));
    display::bind("surface_get_width", reinterpret_cast<void*>(&fWId));
    display::bind("surface_get_height", reinterpret_cast<void*>(&fHId));
    display::bind("surface_resize", reinterpret_cast<void*>(&fResizeId));
    g_byId = {{2, {218, 218}}, {5, {1920, 1080}}};
    auto s = all(true);
    s.appSurfaceId = -1;  // auto
    display::resetForTests();
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    display::afterCameraStep(nullptr, nullptr);
    display::bind("surface_exists", nullptr);
    auto* r = last("surface_resize");
    CHECK(r && r->args == std::vector<double>({5, 3440, 1440}));
    CHECK(count("surface_resize") == 1);   // detected once, then kept (it is no longer 1920x1080)
    CHECK(g_byId[2].first == 218);         // other surfaces untouched
}

// ---- test 5: HUD mapping, edge bars, menu pillarbox ----
TEST(display_hud_16x9_centered_on_screen) {
    auto g = display::guiMaximize({3440, 1440});
    CHECK(near(g.scale, 1440.0 / 1080.0));
    CHECK(near(g.offsetX, (3440 - 1920 * 1440.0 / 1080.0) / 2));  // 440
    CHECK(g.offsetY == 0);
    auto deck = display::guiMaximize({1280, 800});  // 16:10: fit width, letterbox top/bottom
    CHECK(near(deck.scale, 1280.0 / 1920.0) && deck.offsetX == 0 && near(deck.offsetY, (800 - 1080 * 1280.0 / 1920.0) / 2));
}

TEST(display_edge_bars_cover_only_what_lies_past_the_room) {
    // view 3870 wide centred at 1935 in a 5000-wide room: touches the left edge exactly
    auto none = display::edgeBars(1935, 3870, 5000, 3440);
    CHECK(near(none.left, 0) && near(none.right, 0));
    // centred at 1000: 935 world units past the left edge, nothing on the right
    auto l = display::edgeBars(1000, 3870, 5000, 3440);
    CHECK(near(l.left, 935 * 3440.0 / 3870) && near(l.right, 0));
    // room narrower than the view: both sides
    auto both = display::edgeBars(1500, 3870, 3000, 3440);
    CHECK(near(both.left, (1935 - 1500) * 3440.0 / 3870) && near(both.right, (1500 + 1935 - 3000) * 3440.0 / 3870));
    // unknown room width: no bars
    auto unk = display::edgeBars(1000, 3870, 0, 3440);
    CHECK(unk.left == 0 && unk.right == 0);
}

TEST(display_frame_target_pillarboxes_menus) {
    display::Size screen{3440, 1440};
    CHECK(display::frameTarget(true, true, screen).w == 3440);
    auto menu = display::frameTarget(false, true, screen);
    CHECK(menu.w == 1920 && menu.h == 1080);
    CHECK(display::frameTarget(false, false, screen).w == 3440);  // switch off: always wide
}

TEST(display_hud_result_filters_report_1920x1080) {
    auto s = all(true);
    display::publish(s);
    RValue r = num(3440);
    display::resultGuiWidth("", 0, nullptr, r);
    CHECK(r.real == 1920);
    RValue h = num(1440);
    display::resultGuiHeight("", 0, nullptr, h);
    CHECK(h.real == 1080);
    s.hud = false;
    display::publish(s);
    RValue r2 = num(3440);
    display::resultGuiWidth("", 0, nullptr, r2);
    CHECK(r2.real == 3440);
}

TEST(display_view_centre_stays_inside_the_room) {
    // room 5000 wide, view 3870 wide: centre limited to [1935, 3065]
    CHECK(near(display::clampCentre(1000, 3870, 5000), 1935));
    CHECK(near(display::clampCentre(2500, 3870, 5000), 2500));
    CHECK(near(display::clampCentre(4800, 3870, 5000), 3065));
    // room narrower than the view: centred on the room, bars split evenly
    CHECK(near(display::clampCentre(1800, 3870, 3000), 1500));
    // unknown room width: unchanged
    CHECK(near(display::clampCentre(1800, 3870, 0), 1800));
}

// ---- test 6: locked arenas, pause stays wide ----
TEST(display_span_respects_the_camera_lock_zone) {
    // boss room: 3840 wide; lock zone 1600..3780; game's own 16:9 view 1603..3771
    auto s = display::visibleSpan(3840, true, 1600, 3780, 1603, 3771);
    CHECK(near(s.lo, 1600) && near(s.hi, 3780));
    // zone smaller than what the game itself shows: never hide what the game shows
    auto g = display::visibleSpan(3840, true, 2000, 3000, 1603, 3771);
    CHECK(near(g.lo, 1603) && near(g.hi, 3771));
    // no zone: the room
    auto r = display::visibleSpan(3840, false, 0, 0, 1603, 3771);
    CHECK(near(r.lo, 0) && near(r.hi, 3840));
    // zone past the room's edges is cut to the room
    auto c = display::visibleSpan(3840, true, -500, 5000, 1603, 3771);
    CHECK(near(c.lo, 0) && near(c.hi, 3840));
}

TEST(display_centre_and_bars_within_a_span) {
    // span 1600..3780 (2180 wide), view 2914 wide: centred on the span, bars both sides
    CHECK(near(display::clampCentreIn(2687, 2914, 1600, 3780), 2690));
    auto b = display::edgeBarsIn(2690, 2914, 1600, 3780, 3440);
    CHECK(near(b.left, (1457 - 1090) * 3440.0 / 2914) && near(b.right, (1457 - 1090) * 3440.0 / 2914));
    // wide span: clamped inside, no bars
    CHECK(near(display::clampCentreIn(1000, 2914, 0, 5000), 1457));
    auto n = display::edgeBarsIn(1457, 2914, 0, 5000, 3440);
    CHECK(n.left == 0 && n.right == 0);
}

TEST(display_pause_keeps_the_wide_frame) {
    display::GameplayTracker t;
    t.roomIs(10);
    CHECK(!t.gameplay());  // title: no camera yet
    t.roomIs(20);
    t.cameraStepped(20);
    CHECK(t.gameplay());
    t.roomIs(20);  // paused: the camera stops stepping, same room
    t.roomIs(20);
    t.roomIs(20);
    t.roomIs(20);
    CHECK(t.gameplay());
    t.roomIs(10);  // back to the title
    CHECK(!t.gameplay());
}

// ---- test 7: the frame is cleared each step so unpainted world shows black, not old frames ----
namespace {
void fSetTarget(RValue& r, void*, void*, int n, RValue* a) { record("surface_set_target", n, a); r = num(1); }
void fClear(RValue&, void*, void*, int n, RValue* a) { record("draw_clear", n, a); }
void fReset(RValue& r, void*, void*, int n, RValue* a) { record("surface_reset_target", n, a); r = num(1); }
void fExists1(RValue& r, void*, void*, int, RValue*) { r = num(1); }
}
TEST(display_camera_step_clears_the_frame_to_black) {
    bindFakes();
    display::bind("surface_exists", reinterpret_cast<void*>(&fExists1));
    display::bind("surface_set_target", reinterpret_cast<void*>(&fSetTarget));
    display::bind("draw_clear", reinterpret_cast<void*>(&fClear));
    display::bind("surface_reset_target", reinterpret_cast<void*>(&fReset));
    display::resetForTests();
    auto s = all(true);
    s.clearFrame = true;
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    std::vector<std::string> order;
    for (auto& c : g_calls)
        if (c.fn == "surface_set_target" || c.fn == "draw_clear" || c.fn == "surface_reset_target") order.push_back(c.fn);
    CHECK(order == std::vector<std::string>({"surface_set_target", "draw_clear", "surface_reset_target"}));
    CHECK(last("surface_set_target")->args == std::vector<double>({0}));  // the frame's id
    CHECK(last("draw_clear")->args == std::vector<double>({0}));          // black

    s.clearFrame = false;
    display::publish(s);
    g_calls.clear();
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("draw_clear") == 0);
    display::bind("surface_exists", nullptr);
    display::bind("surface_set_target", nullptr);
    display::bind("draw_clear", nullptr);
    display::bind("surface_reset_target", nullptr);
}

// ---- test 8: the camera-stuck background layer is widened with the view ----
TEST(display_background_layer_scales_about_the_view) {
    const double k = 2914.0 / 2168.0;  // wide view / game's 16:9 view
    CHECK(near(display::backgroundScale(2.258, k), 2.258 * k));
    // the game puts the layer's left edge 1084 left of its own camera centre (2687);
    // the view is drawn at 2690: the edge moves out by k, about the view's centre
    CHECK(near(display::backgroundX(2687 - 1084, 2687, 2690, k), 2690 - 1084 * k));
    CHECK(near(display::backgroundX(2687, 2687, 2687, k), 2687));  // a point at the centre stays put
    CHECK(near(display::backgroundScale(2.0, 1.0), 2.0));          // not widened: unchanged
}

// ---- test 10: the HUD goes to the screen's left edge ----
TEST(display_hud_shift_reaches_the_left_edge) {
    // 3440x1440: interface is 1920 wide centred, 330 interface units in from the edge
    CHECK(near(display::hudShift({3440, 1440}, 0), -330));
    // a cap keeps 32:9 HUDs from going all the way out: 21:9-ish limit
    CHECK(near(display::hudShift({5120, 1440}, 2.4), -(1080 * 2.4 - 1920) / 2));
    CHECK(near(display::hudShift({5120, 1440}, 0), -(1080 * 5120.0 / 1440 - 1920) / 2));
    // 16:9 and 16:10: nothing to shift
    CHECK(display::hudShift({1920, 1080}, 0) == 0);
    CHECK(display::hudShift({1280, 800}, 0) == 0);
}

namespace {
const char* kHudEvent = "gml_Object_o_Persistent_Game_Control_Draw_64";
RValue hudArgs(double x) { RValue a{}; a.kind = 0; a.real = x; return a; }
void playFrame() {  // a gameplay frame (no room var bound: room -1 both)
    display::afterControllerStep(nullptr, nullptr);
    display::afterCameraStep(nullptr, nullptr);
}
}
TEST(display_hud_items_anchor_to_their_side) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    RValue a[2] = {hudArgs(40), hudArgs(40)};
    CHECK(display::filterHudX(kHudEvent, 2, a) && near(a[0].real, 40 - 330) && a[1].real == 40);  // health, top left
    a[0] = hudArgs(1880);
    CHECK(display::filterHudX(kHudEvent, 2, a) && near(a[0].real, 1880 + 330));  // shells, top right
    a[0] = hudArgs(960);
    CHECK(!display::filterHudX(kHudEvent, 2, a) && a[0].real == 960);  // centred text stays
    a[0] = hudArgs(40);
    CHECK(!display::filterHudX("gml_Object_oMenuControl_Draw_64", 2, a));  // other events untouched
    CHECK(!display::filterHudX("", 2, a));
}

TEST(display_hud_anchor_switches_off) {
    display::resetForTests();
    auto s = all(true);
    s.hudEdges = false;
    display::publish(s);
    playFrame();
    RValue a[1] = {hudArgs(40)};
    CHECK(!display::filterHudX(kHudEvent, 1, a));
    s = all(true);
    s.hud = false;  // no centred GUI: the HUD is already at the screen's edges
    display::publish(s);
    CHECK(!display::filterHudX(kHudEvent, 1, a));
    display::publish(all(true));
    display::resetForTests();  // not in gameplay yet (title, menus)
    CHECK(!display::filterHudX(kHudEvent, 1, a));
    RValue str{};
    str.kind = 1;  // a string where x should be: left alone
    CHECK(!display::filterHudX(kHudEvent, 1, &str));
}

// ---- test 11: a room whose camera the game never sizes (the bonus ending room) ----
namespace {
double g_liveW = 1920, g_liveH = 1080;
void fViewCam(RValue& r, void*, void*, int n, RValue* a) { record("view_get_camera", n, a); r = num(9); }
void fCamW(RValue& r, void*, void*, int n, RValue* a) { record("camera_get_view_width", n, a); r = num(g_liveW); }
void fCamH(RValue& r, void*, void*, int n, RValue* a) { record("camera_get_view_height", n, a); r = num(g_liveH); }
void bindLiveView(bool on) {
    display::bind("view_get_camera", on ? reinterpret_cast<void*>(&fViewCam) : nullptr);
    display::bind("camera_get_view_width", on ? reinterpret_cast<void*>(&fCamW) : nullptr);
    display::bind("camera_get_view_height", on ? reinterpret_cast<void*>(&fCamH) : nullptr);
}
}
TEST(display_camera_step_widens_a_view_the_game_never_sized) {
    bindFakes();
    bindLiveView(true);
    display::resetForTests();
    auto s = all(true);
    s.appSurface = s.viewport = s.edgeBars = false;
    display::publish(s);
    g_liveW = 1920; g_liveH = 1080;
    display::afterCameraStep(nullptr, nullptr);
    auto* c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({9, 2580, 1080}));  // 1080 tall at 3440x1440

    g_calls.clear();
    g_liveW = 2580;  // now wide: left alone
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 0);

    s.horPlus = false;  // switched off live: back to the game's 16:9
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({9, 1920, 1080}));

    g_calls.clear();
    g_liveW = 1440; g_liveH = 1080;  // any shape narrower than the screen would stretch: widened too
    s.horPlus = true;
    display::publish(s);
    display::resetForTests();
    display::afterCameraStep(nullptr, nullptr);
    c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({9, 2580, 1080}));

    g_calls.clear();
    g_liveW = 4000;  // already wider than the screen: left alone
    display::resetForTests();
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 0);
    bindLiveView(false);
}

// ---- test 13: the health bar is drawn by direct sprite calls in the same HUD event ----
TEST(display_hud_sprites_anchor_to_their_side) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    float x = 40;
    CHECK(display::anchorHudSpriteX(kHudEvent, x) && x == float(40 - 330));
    x = 1880;
    CHECK(display::anchorHudSpriteX(kHudEvent, x) && x == float(1880 + 330));
    x = 960;
    CHECK(!display::anchorHudSpriteX(kHudEvent, x) && x == 960);
    x = 40;
    CHECK(!display::anchorHudSpriteX("gml_Object_oPlayer_Draw_0", x) && x == 40);
}

// ---- test 14: cameras made with camera_create + a fixed projection (bonus room) ----
TEST(display_projection_widens_in_the_camera_object_only) {
    display::resetForTests();
    display::publish(all(true));
    RValue a[4] = {num(1920), num(1080), num(1), num(10000)};
    CHECK(display::filterProjection("gml_Object_oCamera_Create_0", 4, a) && a[0].real == 2580 && a[1].real == 1080);
    RValue b[4] = {num(1920), num(1080), num(1), num(10000)};
    CHECK(!display::filterProjection("gml_Object_o_water_Draw_0", 4, b) && b[0].real == 1920);
    RValue c[4] = {num(1440), num(1080), num(1), num(10000)};
    CHECK(!display::filterProjection("gml_Object_oCamera_Create_0", 4, c) && c[0].real == 1440);
    auto s = all(true);
    s.horPlus = false;
    display::publish(s);
    RValue d[4] = {num(1920), num(1080), num(1), num(10000)};
    CHECK(!display::filterProjection("gml_Object_oCamera_Create_0", 4, d) && d[0].real == 1920);
}

TEST(display_camera_step_sizes_an_unsized_camera_from_its_projection) {
    bindFakes();
    bindLiveView(true);
    display::resetForTests();
    auto s = all(true);
    s.appSurface = s.viewport = s.edgeBars = false;
    display::publish(s);
    RValue p[4] = {num(1920), num(1080), num(1), num(10000)};
    display::filterProjection("gml_Object_oCamera_Create_0", 4, p);
    g_liveW = 0; g_liveH = 0;  // camera_create(): no view size
    display::afterCameraStep(nullptr, nullptr);
    auto* c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({9, 2580, 1080}));

    g_calls.clear();  // no projection seen: nothing to go on, left alone
    display::resetForTests();
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 0);
    bindLiveView(false);
}

// ---- test 15: the sky-boat island panel slides in from the right ----
TEST(display_island_panel_anchors_right_centre_items_stay) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    const char* panel = "gml_Object_o_5islands_Draw_64";
    float x = 1670;  // shown
    CHECK(display::anchorHudSpriteX(panel, x) && x == float(1670 + 330));
    x = 2270;  // parked off-screen: stays off-screen
    CHECK(display::anchorHudSpriteX(panel, x) && x == float(2270 + 330));
    RValue a[1] = {hudArgs(740)};  // "Back", near centre: stays
    CHECK(!display::filterHudX(panel, 1, a) && a[0].real == 740);
    a[0] = hudArgs(960);  // "Pick an Island"
    CHECK(!display::filterHudX(panel, 1, a));
    a[0] = hudArgs(700);  // the HUD event: centre band too
    CHECK(!display::filterHudX(kHudEvent, 1, a));
}

TEST(display_island_panel_moves_right_side_only) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    float x = 550;  // the island buttons, drawn from their left side: centred menu, stays
    CHECK(!display::anchorHudSpriteX("gml_Object_o_5islands_Draw_64", x) && x == 550);
    x = 1920;  // the panel background starts at the 16:9 edge: moves with the panel
    CHECK(display::anchorHudSpriteX("gml_Object_o_5islands_Draw_64", x) && x == float(1920 + 330));
    x = 40;  // the HUD still moves both sides
    CHECK(display::anchorHudSpriteX(kHudEvent, x) && x == float(40 - 330));
}

// ---- test 17: the island panel's minimap (another object, GUI end) moves with the panel ----
TEST(display_island_minimap_follows_the_panel_only_while_it_shows) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    const char* map = "gml_Object_oMapDraw_fromscript_Draw_75";
    float x = 1382;
    CHECK(!display::anchorHudSpriteX(map, x) && x == 1382);  // no island panel this frame: untouched
    float p = 1670;
    display::anchorHudSpriteX("gml_Object_o_5islands_Draw_64", p);  // the panel draws
    CHECK(display::anchorHudSpriteX(map, x) && x == float(1382 + 330));
    RValue line[5] = {hudArgs(1490), hudArgs(200), hudArgs(1850), hudArgs(200), hudArgs(3)};
    CHECK(display::filterHudLine(map, 5, line) && line[0].real == 1490 + 330 && line[2].real == 1850 + 330);
    RValue surf[4] = {hudArgs(333), hudArgs(1452.5), hudArgs(162.5), hudArgs(0.75)};
    CHECK(display::filterHudSurface(map, 4, surf) && surf[0].real == 333 && surf[1].real == 1452.5 + 330);
    playFrame();  // next frame without the panel
    x = 1382;
    CHECK(!display::anchorHudSpriteX(map, x));
}

// ---- test 18: full-width dimming rectangles cover the whole screen ----
TEST(display_full_width_rectangles_cover_the_screen) {
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    float ya = 0, yb = 1080;  // full height; at 21:9 nothing changes vertically
    float a = 0, b = 1920;  // the island menu's dimming, GUI begin
    CHECK(display::anchorHudRect("gml_Object_o_5islands_Draw_74", a, ya, b, yb) && a == -330 && b == 2250);
    a = 1920; b = 2270;  // the parked panel background: both move right
    CHECK(display::anchorHudRect("gml_Object_o_5islands_Draw_64", a, ya, b, yb) && a == 2250 && b == 2600);
    a = 600; b = 1300;  // a centred box elsewhere: stays
    CHECK(!display::anchorHudRect("gml_Object_o_5islands_Draw_74", a, ya, b, yb) && a == 600 && b == 1300);
    a = 0; b = 1920;  // in the world draw: never
    CHECK(!display::anchorHudRect("gml_Object_o_fog_Draw_0", a, ya, b, yb) && a == 0);
    display::resetForTests();  // title / menus (pillarboxed): left alone
    a = 0; b = 1920;
    CHECK(!display::anchorHudRect("gml_Object_oMenuControl_Draw_64", a, ya, b, yb) && a == 0);
}

// ---- test 22: the pause snapshot (the whole frame saved as a sprite) fills the screen ----
static double g_sprW = 3440, g_sprH = 1440;
void fSprW(RValue& r, void*, void*, int n, RValue* a) { record("sprite_get_width", n, a); r = num(g_sprW); }
void fSprH(RValue& r, void*, void*, int n, RValue* a) { record("sprite_get_height", n, a); r = num(g_sprH); }
TEST(display_pause_snapshot_fills_the_screen) {
    display::bind("sprite_get_width", reinterpret_cast<void*>(&fSprW));
    display::bind("sprite_get_height", reinterpret_cast<void*>(&fSprH));
    display::resetForTests();
    display::publish(all(true));
    playFrame();
    const char* hud = "gml_Object_o_Persistent_Game_Control_Draw_64";
    float x = 0, y = 0, xs = 1, ys = 1;  // 3440x1440 frame; interface 1920x1080 at x1.3333 from x=440
    CHECK(display::fitFrameSprite(hud, 1444, x, y, xs, ys));
    CHECK(std::fabs(x + 330) < 0.01 && std::fabs(y) < 0.01 && std::fabs(xs - 0.75) < 1e-4 && std::fabs(ys - 0.75) < 1e-4);
    g_sprW = 64; g_sprH = 64;  // an ordinary HUD sprite: untouched
    x = 10; xs = 1;
    CHECK(!display::fitFrameSprite(hud, 106, x, y, xs, ys) && x == 10 && xs == 1);
    g_sprW = 3440; g_sprH = 1440;
    x = 0; xs = 1;  // in the world draw: untouched
    CHECK(!display::fitFrameSprite("gml_Object_oPlayer_Draw_0", 1444, x, y, xs, ys) && xs == 1);
    display::bind("sprite_get_width", nullptr);
    display::bind("sprite_get_height", nullptr);
}

// ---- test 24: screens narrower than 16:9 (16:10, Steam Deck) get a taller view (Vert+) ----
static display::Settings tall() {
    auto s = all(true);
    s.width = 1920; s.height = 1200;  // 16:10
    return s;
}
TEST(display_aspect_view_is_taller_below_16x9_and_wider_above) {
    auto v = display::aspectView(1920, 1080, 1.6);
    CHECK(v.w == 1920 && near(v.h, 1200));
    v = display::aspectView(2880, 1620, 1.6);
    CHECK(v.w == 2880 && near(v.h, 1800));
    v = display::aspectView(1920, 1080, 3440.0 / 1440.0);
    CHECK(near(v.w, 1080 * 3440.0 / 1440.0) && v.h == 1080);
    v = display::aspectView(1920, 1080, 16.0 / 9.0);
    CHECK(v.w == 1920 && v.h == 1080);
    v = display::aspectView(1000, 1000, 1.6);  // not a 16:9 view: left alone
    CHECK(v.w == 1000 && v.h == 1000);
}

TEST(display_view_requests_grow_taller_at_16x10) {
    display::resetForTests();
    display::publish(tall());
    RValue cam[3] = {num(7), num(2880), num(1620)};
    CHECK(display::filterViewSize("gml_Object_oCamera_Step_0", 3, cam));
    CHECK(cam[1].real == 2880 && near(cam[2].real, 1800));
    RValue p[4] = {num(1920), num(1080), num(1), num(10000)};
    CHECK(display::filterProjection("gml_Object_oCamera_Create_0", 4, p) && p[0].real == 1920 && near(p[1].real, 1200));
}

TEST(display_camera_step_makes_unsized_and_16x9_views_taller_at_16x10) {
    bindFakes();
    bindLiveView(true);
    display::resetForTests();
    auto s = tall();
    s.appSurface = s.viewport = s.edgeBars = false;
    display::publish(s);
    RValue p[4] = {num(1920), num(1080), num(1), num(10000)};
    display::filterProjection("gml_Object_oCamera_Create_0", 4, p);
    g_liveW = 0; g_liveH = 0;  // unsized
    display::afterCameraStep(nullptr, nullptr);
    auto* c = last("camera_set_view_size");
    CHECK(c && c->args[0] == 9 && c->args[1] == 1920 && near(c->args[2], 1200));

    g_calls.clear();  // a 16:9 view the game set elsewhere
    display::resetForTests();
    g_liveW = 1920; g_liveH = 1080;
    display::afterCameraStep(nullptr, nullptr);
    c = last("camera_set_view_size");
    CHECK(c && c->args[1] == 1920 && near(c->args[2], 1200));

    g_calls.clear();  // already the screen's shape: left alone
    display::resetForTests();
    g_liveW = 1920; g_liveH = 1200;
    display::afterCameraStep(nullptr, nullptr);
    CHECK(count("camera_set_view_size") == 0);

    s.horPlus = false;  // switched off live after a game request: back to its 16:9
    display::resetForTests();
    display::publish(tall());
    RValue cam[3] = {num(7), num(2880), num(1620)};
    display::filterViewSize("gml_Object_oCamera_Step_0", 3, cam);
    g_calls.clear();
    g_liveW = 2880; g_liveH = 1800;
    display::publish(s);
    display::afterCameraStep(nullptr, nullptr);
    c = last("camera_set_view_size");
    CHECK(c && c->args == std::vector<double>({7, 2880, 1620}));
    bindLiveView(false);
}

// What may be shown vertically: the room, plus whatever the game's own view shows.
TEST(display_vertical_span_keeps_what_the_game_shows) {
    auto s = display::visibleSpanY(1080, 0, 1080);
    CHECK(s.lo == 0 && s.hi == 1080);
    s = display::visibleSpanY(1080, -50, 1030);  // the game looks above the room: kept
    CHECK(s.lo == -50 && s.hi == 1080);
    s = display::visibleSpanY(0, 100, 1180);  // room height unknown: the game's view
    CHECK(s.lo == 100 && s.hi == 1180);
}

static double g_roomW = 4000, g_roomH = 1080;
static bool fRoomW(void*, int, RValue* out) { *out = num(g_roomW); return true; }
static bool fRoomH(void*, int, RValue* out) { *out = num(g_roomH); return true; }
TEST(display_lookat_keeps_a_taller_view_inside_the_room) {
    bindLiveView(true);
    display::bindVar("room_width", reinterpret_cast<void*>(&fRoomW));
    display::bindVar("room_height", reinterpret_cast<void*>(&fRoomH));
    display::resetForTests();
    display::publish(tall());
    RValue cam[3] = {num(9), num(1920), num(1080)};
    display::filterViewSize("gml_Object_oCamera_Step_0", 3, cam);  // game view 1920x1080 -> 1920x1200
    g_liveW = 1920; g_liveH = 1200;
    // centre at y 540 in a room 1080 tall: the game shows 0..1080; the taller view
    // would show 1080+, so it is centred on the room (stays 540, bars split evenly).
    RValue la[9] = {num(2000), num(540), num(-10), num(2000), num(540), num(0), num(0), num(1), num(0)};
    display::filterLookat("gml_Object_oCamera_Step_0", 9, la);
    CHECK(la[1].real == 540 && la[4].real == 540);
    g_roomH = 3000;  // a tall room, camera near the top: pushed down to stay inside
    RValue lb[9] = {num(2000), num(560), num(-10), num(2000), num(560), num(0), num(0), num(1), num(0)};
    CHECK(display::filterLookat("gml_Object_oCamera_Step_0", 9, lb));
    CHECK(near(lb[1].real, 600) && near(lb[4].real, 600) && lb[0].real == 2000);
    display::bindVar("room_width", nullptr);
    display::bindVar("room_height", nullptr);
    g_roomH = 1080;
    bindLiveView(false);
}

// Full-height interface rectangles (dimming) cover the whole taller screen.
TEST(display_full_height_rectangles_cover_the_screen_at_16x10) {
    display::resetForTests();
    display::publish(tall());
    playFrame();
    float x1 = 0, y1 = 0, x2 = 1920, y2 = 1080;
    CHECK(display::anchorHudRect("gml_Object_o_Persistent_Game_Control_Draw_64", x1, y1, x2, y2));
    CHECK(x1 == 0 && x2 == 1920 && y1 == -60 && y2 == 1140);
    x1 = 100; y1 = 100; x2 = 300; y2 = 200;  // an ordinary box: stays
    CHECK(!display::anchorHudRect("gml_Object_o_Persistent_Game_Control_Draw_64", x1, y1, x2, y2) && y1 == 100);
}

// ---- test 25: at 16:10 the HUD's side items reach the top edge, the area banner the bottom ----
TEST(display_hud_side_items_reach_the_top_at_16x10) {
    display::resetForTests();
    display::publish(tall());  // 1920x1200: the interface band has 60 units above and below
    playFrame();
    RValue a[2] = {num(40), num(40)};
    CHECK(display::filterHudX(kHudEvent, 2, a) && a[0].real == 40 && a[1].real == -20);  // health
    RValue b[2] = {num(1880), num(362)};
    CHECK(display::filterHudX(kHudEvent, 2, b) && b[1].real == 302);  // pause stats column moves together
    RValue c[2] = {num(960), num(300)};
    CHECK(!display::filterHudX(kHudEvent, 2, c) && c[1].real == 300);  // the pause menu stays centred
    float x = 117, y = -155;  // the HUD slid away while paused: stays out of sight
    CHECK(display::anchorHudSprite(kHudEvent, x, y) && x == 117 && y == -215);
    const char* banner = "gml_Object_o_Persistent_Game_Control_Draw_74";
    RValue d[2] = {num(960), num(1160)};
    CHECK(display::filterHudX(banner, 2, d) && d[0].real == 960 && d[1].real == 1220);  // area name: bottom
    display::publish(all(true));  // 21:9: no vertical change anywhere
    RValue e[2] = {num(40), num(40)};
    display::filterHudX(kHudEvent, 2, e);
    CHECK(e[1].real == 40);
}

// The area banner's dark box is a sprite stretched across the 16:9 width: it spans the
// screen on wide screens, and drops to the bottom edge on tall ones.
TEST(display_full_width_banner_sprite_spans_the_screen) {
    display::bind("sprite_get_width", reinterpret_cast<void*>(&fSprW));
    display::bind("sprite_get_height", reinterpret_cast<void*>(&fSprH));
    g_sprW = 197; g_sprH = 315;
    display::resetForTests();
    display::publish(all(true));  // 3440x1440
    playFrame();
    const char* banner = "gml_Object_o_Persistent_Game_Control_Draw_74";
    float x = 0, y = 1080, xs = float(1920.0 / 197), ys = -1;
    CHECK(display::fitFrameSprite(banner, 665, x, y, xs, ys));
    CHECK(x == -330 && std::fabs(xs * 197 - 2580) < 0.5 && y == 1080 && ys == -1);
    display::publish(tall());
    x = 0; y = 1080; xs = float(1920.0 / 197);
    CHECK(display::fitFrameSprite(banner, 665, x, y, xs, ys));
    CHECK(x == 0 && std::fabs(xs * 197 - 1920) < 0.5 && y == 1140);
    x = 0; y = 1080; xs = 1;  // a narrow sprite at the left: not this rule
    CHECK(!display::fitFrameSprite(banner, 665, x, y, xs, ys) && y == 1080);
    g_sprW = 3440; g_sprH = 1440;
    display::bind("sprite_get_width", nullptr);
    display::bind("sprite_get_height", nullptr);
}

// Menus (pillarboxed / letterboxed frame): black over the interface outside its 16:9 box,
// so things the game parks just off-screen don't show in the bars.
void fRect(RValue& r, void*, void*, int n, RValue* a) { record("draw_rectangle", n, a); r = num(0); }
void fQuiet(RValue& r, void*, void*, int, RValue*) { r = num(0); }
TEST(display_menus_cover_outside_the_interface_box) {
    bindFakes();
    display::bind("draw_rectangle", reinterpret_cast<void*>(&fRect));
    for (const char* n : {"draw_set_colour", "draw_set_alpha", "draw_get_colour", "draw_get_alpha"})
        display::bind(n, reinterpret_cast<void*>(&fQuiet));
    display::resetForTests();
    display::publish(tall());
    display::afterGuiEnd(nullptr, nullptr);  // no camera: a menu
    int rects = 0;
    bool top = false, bottom = false;
    for (auto& c : g_calls)
        if (c.fn == "draw_rectangle") {
            ++rects;
            top |= c.args[1] < 0 && c.args[3] <= 0;
            bottom |= c.args[1] >= 1080 && c.args[3] > 1080;
        }
    CHECK(rects >= 2 && top && bottom);
    g_calls.clear();
    playFrame();  // gameplay: nothing
    display::afterGuiEnd(nullptr, nullptr);
    CHECK(count("draw_rectangle") == 0);
    for (const char* n : {"draw_rectangle", "draw_set_colour", "draw_set_alpha", "draw_get_colour", "draw_get_alpha"})
        display::bind(n, nullptr);
}
