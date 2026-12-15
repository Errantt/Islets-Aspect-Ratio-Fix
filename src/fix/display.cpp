#include "display.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include "core/log.h"

namespace display {
Settings loadSettings(const std::wstring& ini) {
    Settings s;
    auto get = [&](const wchar_t* key, int def) {
        return static_cast<int>(GetPrivateProfileIntW(L"Display", key, def, ini.c_str()));
    };
    s.enabled = get(L"Enabled", 1) != 0;
    s.window = get(L"Window", 1) != 0;
    s.horPlus = get(L"HorPlus", 1) != 0;
    s.surfaces = get(L"Surfaces", 1) != 0;
    s.appSurface = get(L"AppSurface", 1) != 0;
    s.viewport = get(L"Viewport", 1) != 0;
    s.appSurfaceId = get(L"AppSurfaceId", -1);
    s.hud = get(L"Hud", 1) != 0;
    s.edgeBars = get(L"EdgeBars", 1) != 0;
    s.pillarboxMenus = get(L"PillarboxMenus", 1) != 0;
    s.lockZones = get(L"LockZones", 0) != 0;
    s.clearFrame = get(L"ClearFrame", 1) != 0;
    s.backgroundLayer = get(L"BackgroundLayer", 1) != 0;
    s.hudEdges = get(L"HudEdges", 1) != 0;
    wchar_t buf[32]{};
    GetPrivateProfileStringW(L"Display", L"HudMaxAspect", L"2.4", buf, 32, ini.c_str());
    s.hudMaxAspect = _wtof(buf);
    s.width = get(L"Width", 0);
    s.height = get(L"Height", 0);
    return s;
}

Size screenSize(const Settings& s) {
    if (s.width > 0 && s.height > 0) return {s.width, s.height};
    DEVMODEW dm{};
    dm.dmSize = sizeof dm;
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm))
        return {int(dm.dmPelsWidth), int(dm.dmPelsHeight)};
    return {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
}

double horPlusWidth(double w, double h, double screenAspect) {
    constexpr double k169 = 16.0 / 9.0;
    if (h <= 0 || std::fabs(w / h - k169) > 0.01) return w;
    if (screenAspect <= k169 + 0.001) return w;
    return h * screenAspect;
}

ViewSize aspectView(double w, double h, double screenAspect) {
    constexpr double k169 = 16.0 / 9.0;
    if (h <= 0 || screenAspect <= 0 || std::fabs(w / h - k169) > 0.01) return {w, h};
    if (screenAspect > k169 + 0.001) return {h * screenAspect, h};
    if (screenAspect < k169 - 0.001) return {w, w / screenAspect};
    return {w, h};
}

Span visibleSpanY(double roomH, double gameTop, double gameBottom) {
    if (roomH <= 0) return {gameTop, gameBottom};
    return {std::min(0.0, gameTop), std::max(roomH, gameBottom)};
}

bool isBaseSurface(double w, double h) { return w == 1920.0 && h == 1080.0; }

GuiMap guiMaximize(Size screen) {
    if (screen.w <= 0 || screen.h <= 0) return {};
    const double scale = std::min(screen.w / 1920.0, screen.h / 1080.0);
    return {scale, (screen.w - 1920.0 * scale) / 2, (screen.h - 1080.0 * scale) / 2};
}

Span visibleSpan(double roomW, bool haveZone, double zoneL, double zoneR, double gameL, double gameR) {
    Span s = haveZone ? Span{std::min(zoneL, gameL), std::max(zoneR, gameR)} : Span{0, roomW};
    if (roomW > 0) {
        s.lo = std::max(s.lo, 0.0);
        s.hi = std::min(s.hi, roomW);
    }
    return s;
}

double clampCentreIn(double cx, double viewW, double lo, double hi) {
    if (hi <= lo || viewW <= 0) return cx;
    if (hi - lo <= viewW) return (lo + hi) / 2;
    return std::clamp(cx, lo + viewW / 2, hi - viewW / 2);
}

Bars edgeBarsIn(double cx, double viewW, double lo, double hi, double screenW) {
    if (hi <= lo || viewW <= 0) return {};
    const double k = screenW / viewW;
    return {std::max(0.0, lo - (cx - viewW / 2)) * k, std::max(0.0, cx + viewW / 2 - hi) * k};
}

double hudShift(Size screen, double maxAspect) {
    if (screen.w <= 0 || screen.h <= 0) return 0;
    double a = double(screen.w) / screen.h;
    if (maxAspect > 0) a = std::min(a, maxAspect);
    if (a <= 16.0 / 9.0 + 1e-6) return 0;
    return -(1080.0 * a - 1920.0) / 2;
}

double backgroundScale(double s, double k) { return s * k; }
double backgroundX(double x, double gameCx, double viewCx, double k) { return viewCx + (x - gameCx) * k; }

double clampCentre(double cx, double viewW, double roomW) { return roomW > 0 ? clampCentreIn(cx, viewW, 0, roomW) : cx; }

Bars edgeBars(double cx, double viewW, double roomW, double screenW) {
    return roomW > 0 ? edgeBarsIn(cx, viewW, 0, roomW, screenW) : Bars{};
}

Size frameTarget(bool gameplay, bool pillarboxMenus, Size screen) {
    if (!gameplay && pillarboxMenus) return {1920, 1080};
    return screen;
}

namespace {
// Each field is read independently by game threads; a torn mix of two
// consecutive INI saves for one frame is harmless.
std::atomic<bool> g_enabled{false}, g_window{false}, g_horPlus{false}, g_surfaces{false};
std::atomic<bool> g_appSurface{false}, g_viewport{false};
std::atomic<bool> g_hud{false}, g_edgeBars{false}, g_pillarboxMenus{false}, g_lockZones{false},
    g_clearFrame{false}, g_backgroundLayer{false}, g_hudEdges{false};
std::atomic<double> g_hudMaxAspect{0};
std::atomic<int> g_w{0}, g_h{0}, g_appSurfaceId{-1};
// Auto-detected frame id (game thread only) and frames until the next search.
int g_detectedId = -1;
int g_searchIn = 0;

// The camera as the game last asked for it (its own 16:9 request) and the width
// actually in effect. Written by the filter and the camera step, both on the game thread.
std::mutex g_camMu;
bool g_haveCam = false;
double g_cam = 0, g_gameW = 0, g_gameH = 0, g_appliedW = 0, g_appliedH = 0;

using BuiltinFn = void (*)(RValue&, void*, void*, int, RValue*);
struct Bound { const char* name; BuiltinFn fn; };
Bound g_bound[] = {{"camera_set_view_size", nullptr}, {"surface_resize", nullptr}, {"surface_get_width", nullptr},
                   {"surface_get_height", nullptr},   {"surface_exists", nullptr}, {"view_get_wport", nullptr},
                   {"view_get_hport", nullptr},       {"view_set_wport", nullptr}, {"view_set_hport", nullptr},
                   {"view_get_camera", nullptr},      {"camera_get_view_x", nullptr}, {"camera_get_view_y", nullptr},
                   {"camera_get_view_width", nullptr}, {"camera_get_view_height", nullptr}, {"camera_set_view_pos", nullptr},
                   {"display_set_gui_maximize", nullptr}, {"draw_set_colour", nullptr}, {"draw_get_colour", nullptr},
                   {"draw_set_alpha", nullptr}, {"draw_get_alpha", nullptr}, {"draw_rectangle", nullptr},
                   {"surface_set_target", nullptr}, {"draw_clear", nullptr}, {"surface_reset_target", nullptr},
                   {"sprite_get_width", nullptr}, {"sprite_get_height", nullptr}};
using VarGetter = bool (*)(void* self, int index, RValue* out);
struct BoundVar { const char* name; VarGetter get; };
BoundVar g_vars[] = {{"room_width", nullptr},  {"room_height", nullptr}, {"application_surface", nullptr},
                     {"room", nullptr},        {"bbox_left", nullptr},   {"bbox_right", nullptr}};
BuiltinFn fn(const char* name) {
    for (auto& b : g_bound) if (std::strcmp(b.name, name) == 0) return b.fn;
    return nullptr;
}
RValue numV(double d) { RValue v{}; v.real = d; v.kind = 0; return v; }
// Calls a bound built-in with numeric arguments; false if it isn't bound.
bool invoke(const char* name, void* self, void* other, std::initializer_list<double> in, RValue* out = nullptr) {
    BuiltinFn f = fn(name);
    if (!f) return false;
    RValue args[12];
    int n = 0;
    for (double d : in)
        if (n < 12) args[n++] = numV(d);
    RValue r{};
    r.kind = 5;  // undefined until the built-in sets it
    f(r, self, other, n, args);
    if (out) *out = r;
    return true;
}
double toNumber(const RValue& r, double fallback) {
    switch (r.kind & 0x00FFFFFF) {
    case 0: return r.real;
    case 7: return double(int32_t(r.i64 & 0xFFFFFFFF));
    case 13: return r.i64 != 0 ? 1.0 : 0.0;  // bool: stored as a double (1.0) or an int; either way 0 is all-zero bits
    case 10: return double(r.i64);
    default: return fallback;
    }
}
double query(const char* name, void* self, void* other, std::initializer_list<double> in, double fallback) {
    RValue r{};
    if (!invoke(name, self, other, in, &r)) return fallback;
    return toNumber(r, fallback);
}
// An engine variable's value, or fallback if its getter isn't bound.
double var(const char* name, double fallback, void* self = nullptr) {
    for (auto& v : g_vars) {
        if (std::strcmp(v.name, name) != 0 || !v.get) continue;
        RValue r{};
        r.kind = 5;
        if (!v.get(self, int(0x80000000), &r)) return fallback;
        return toNumber(r, fallback);
    }
    return fallback;
}

bool isNum(const RValue& v) { return (v.kind & 0x00FFFFFF) == 0; }
bool setIfDifferent(RValue& v, double d) {
    if (v.real == d) return false;
    v.real = d;
    return true;
}
}  // namespace

void publish(const Settings& s) {
    Size sz = screenSize(s);
    g_w = sz.w;
    g_h = sz.h;
    g_window = s.window;
    g_horPlus = s.horPlus;
    g_surfaces = s.surfaces;
    g_appSurface = s.appSurface;
    g_viewport = s.viewport;
    g_appSurfaceId = s.appSurfaceId;
    g_hud = s.hud;
    g_edgeBars = s.edgeBars;
    g_pillarboxMenus = s.pillarboxMenus;
    g_lockZones = s.lockZones;
    g_clearFrame = s.clearFrame;
    g_backgroundLayer = s.backgroundLayer;
    g_hudEdges = s.hudEdges;
    g_hudMaxAspect = s.hudMaxAspect;
    g_enabled = s.enabled;
}

std::string describe() {
    char b[256];
    int w = g_w, h = g_h;
    std::snprintf(b, sizeof b,
                  "DISPLAY enabled=%d window=%d horplus=%d surfaces=%d appsurface=%d viewport=%d appsurfaceid=%d "
                  "hud=%d hudedges=%d hudmaxaspect=%.2f edgebars=%d pillarboxmenus=%d lockzones=%d clearframe=%d backgroundlayer=%d screen=%dx%d aspect=%.4f",
                  int(g_enabled), int(g_window), int(g_horPlus), int(g_surfaces), int(g_appSurface), int(g_viewport),
                  int(g_appSurfaceId), int(g_hud), int(g_hudEdges), double(g_hudMaxAspect), int(g_edgeBars), int(g_pillarboxMenus), int(g_lockZones), int(g_clearFrame), int(g_backgroundLayer), w, h,
                  h ? double(w) / h : 0.0);
    return b;
}

bool filterWindowSize(const char*, int argc, RValue* args) {
    if (!g_enabled || !g_window || argc < 2 || !isNum(args[0]) || !isNum(args[1])) return false;
    int w = g_w, h = g_h;
    if (w <= 0 || h <= 0) return false;
    bool a = setIfDifferent(args[0], w);
    bool b = setIfDifferent(args[1], h);
    return a || b;
}

// The view for a game request of gameW x gameH, under the live switches.
ViewSize wantedView(double gameW, double gameH) {
    int w = g_w, h = g_h;
    if (!g_enabled || !g_horPlus || w <= 0 || h <= 0) return {gameW, gameH};
    return aspectView(gameW, gameH, double(w) / h);
}
double wantedWidth(double gameW, double gameH) { return wantedView(gameW, gameH).w; }

bool filterViewSize(const char*, int argc, RValue* args) {
    if (argc < 3 || !isNum(args[0]) || !isNum(args[1]) || !isNum(args[2])) return false;
    const double gw = args[1].real, gh = args[2].real;
    const bool gameRequest = gh > 0 && std::fabs(gw / gh - 16.0 / 9.0) <= 0.01;
    const ViewSize v = wantedView(gw, gh);
    const bool a = setIfDifferent(args[1], v.w), b = setIfDifferent(args[2], v.h);
    if (gameRequest) {
        std::lock_guard lk(g_camMu);
        g_haveCam = true;
        g_cam = args[0].real;
        g_gameW = gw;
        g_gameH = gh;
        g_appliedW = args[1].real;
        g_appliedH = args[2].real;
    }
    return a || b;
}

bool filterSurfaceCreate(const char*, int argc, RValue* args) {
    if (!g_enabled || !g_surfaces || argc < 2 || !isNum(args[0]) || !isNum(args[1])) return false;
    if (!isBaseSurface(args[0].real, args[1].real)) return false;
    int w = g_w, h = g_h;
    if (w <= 0 || h <= 0) return false;
    bool a = setIfDifferent(args[0], w);
    bool b = setIfDifferent(args[1], h);
    return a || b;
}
void bind(const char* builtin, void* f) {
    for (auto& b : g_bound)
        if (std::strcmp(b.name, builtin) == 0) b.fn = reinterpret_cast<BuiltinFn>(f);
}
void bindVar(const char* name, void* getter) {
    for (auto& v : g_vars)
        if (std::strcmp(v.name, name) == 0) v.get = reinterpret_cast<VarGetter>(getter);
}

namespace {
bool hudOn() { return g_enabled && g_hud && g_w > 0 && g_h > 0; }
}  // namespace

void resultGuiWidth(const char*, int, RValue*, RValue& r) {
    if (hudOn() && isNum(r)) r.real = 1920;
}
void resultGuiHeight(const char*, int, RValue*, RValue& r) {
    if (hudOn() && isNum(r)) r.real = 1080;
}

namespace {
// Once, on the first camera step: what the frame and view port look like before
// any change, so the log shows which surface id is the frame.
void probeOnce(void* self, void* other) {
    static bool done = false;
    if (done) return;
    done = true;
    char b[160];
    int found = 0;
    for (int id = 0; id < 16; ++id) {
        if (query("surface_exists", self, other, {double(id)}, 0) == 0) continue;
        ++found;
        std::snprintf(b, sizeof b, "PROBE surface %d exists %.0fx%.0f", id,
                      query("surface_get_width", self, other, {double(id)}, -1),
                      query("surface_get_height", self, other, {double(id)}, -1));
        Log::line(b);
    }
    std::snprintf(b, sizeof b, "PROBE %d of surfaces 0-15 exist", found);
    Log::line(b);
    std::snprintf(b, sizeof b, "PROBE view 0 port %.0fx%.0f", query("view_get_wport", self, other, {0}, -1),
                  query("view_get_hport", self, other, {0}, -1));
    Log::line(b);
}
}  // namespace

namespace {
// Game-thread state for the camera, frame and interface (all hooks run on the game thread).
long g_frame = 0;                      // controller steps
GameplayTracker g_play;
// The camera lock object stepping this frame (boss arenas): its x bounds.
long g_zoneFrame = -1000;
double g_zoneL = 0, g_zoneR = 0;
double g_gameCx = 0;                   // the game's own camera centre this step, before the fix moved it
double g_centreY = 0;                  // the camera's centre y as drawn
double g_gameCy = 0;                   // the game's own centre y, before the fix moved it
double g_viewH = 0;                    // the view as drawn: height, world units
bool g_lookatThisStep = false;         // the camera placed itself with a look-at matrix this step
bool g_haveView = false;
double g_centre = 0, g_viewW = 0;      // the view as drawn: centre x and width, world units
bool g_guiApplied = false;
GuiMap g_gui{};
bool g_warnedRoom = false;

bool gameplay() { return g_play.gameplay(); }

double roomWidth();
// What may be shown this step, given the game's own camera centre.
Span spanNow(double gameCx) {
    double gw = 0;
    {
        std::lock_guard lk(g_camMu);
        gw = g_haveCam ? g_gameW : 0;
    }
    const bool zone = g_lockZones && g_frame - g_zoneFrame <= 1 && gameCx >= g_zoneL && gameCx <= g_zoneR;
    return visibleSpan(roomWidth(), zone, g_zoneL, g_zoneR, gameCx - gw / 2, gameCx + gw / 2);
}

double roomWidth() {
    double w = var("room_width", -1);
    if (w <= 0 && !g_warnedRoom) {
        g_warnedRoom = true;
        Log::line("EDGE room_width unavailable; view stays where the game puts it, no bars");
    }
    return w;
}

// The application surface's id: the engine's own variable, else the INI id, else auto-detected.
int frameId(void* self, void* other) {
    double v = var("application_surface", -1);
    if (v >= 0) {
        if (g_detectedId != int(v)) {
            g_detectedId = int(v);
            char b[64];
            std::snprintf(b, sizeof b, "FRAME application_surface is surface %d", g_detectedId);
            Log::line(b);
        }
        return g_detectedId;
    }
    if (g_appSurfaceId >= 0) return g_appSurfaceId;
    if (g_detectedId < 0 && --g_searchIn <= 0) {
        g_searchIn = 60;  // about once a second until found
        for (int i = 0; i < 64; ++i) {
            if (query("surface_exists", self, other, {double(i)}, 0) == 0) continue;
            if (!isBaseSurface(query("surface_get_width", self, other, {double(i)}, -1),
                               query("surface_get_height", self, other, {double(i)}, -1)))
                continue;
            g_detectedId = i;
            char b[64];
            std::snprintf(b, sizeof b, "FRAME auto-detected surface %d (1920x1080)", i);
            Log::line(b);
            break;
        }
    }
    return g_detectedId;
}

void sizeFrame(void* self, void* other, Size want, const char* why) {
    if (!g_appSurface) return;
    const int chosen = frameId(self, other);
    if (chosen < 0) return;
    const double id = chosen;
    if (fn("surface_exists") && query("surface_exists", self, other, {id}, 0) == 0) return;
    const double cw = query("surface_get_width", self, other, {id}, want.w);
    const double ch = query("surface_get_height", self, other, {id}, want.h);
    if (cw == want.w && ch == want.h) return;
    char b[112];
    std::snprintf(b, sizeof b, "FRAME surface %.0f %.0fx%.0f -> %dx%d (%s)", id, cw, ch, want.w, want.h, why);
    Log::line(b);
    invoke("surface_resize", self, other, {id, double(want.w), double(want.h)});
}

// Black before the game draws: world past the art stays black instead of keeping old frames.
void clearFrameNow(void* self, void* other) {
    const int id = frameId(self, other);
    if (id < 0 || !fn("surface_set_target") || !fn("draw_clear") || !fn("surface_reset_target")) return;
    if (fn("surface_exists") && query("surface_exists", self, other, {double(id)}, 0) == 0) return;
    if (query("surface_set_target", self, other, {double(id)}, 0) == 0) return;
    invoke("draw_clear", self, other, {0});
    invoke("surface_reset_target", self, other, {});
}

// The interface layer: 1920x1080 centred on the screen (Hud=1), or the engine default.
void placeGui(void* self, void* other) {
    const bool on = hudOn();
    GuiMap want = on ? guiMaximize({g_w, g_h}) : GuiMap{};
    if (g_guiApplied && want.scale == g_gui.scale && want.offsetX == g_gui.offsetX && want.offsetY == g_gui.offsetY)
        return;
    if (!invoke("display_set_gui_maximize", self, other, {want.scale, want.scale, want.offsetX, want.offsetY})) return;
    g_guiApplied = true;
    g_gui = want;
    char b[112];
    std::snprintf(b, sizeof b, "GUI scale %.4f offset %.1f,%.1f (%s)", want.scale, want.offsetX, want.offsetY,
                  on ? "1920x1080 centred" : "engine default");
    Log::line(b);
}
}  // namespace

// The camera object makes its camera with camera_create() (no view size) and a fixed
// 16:9 orthographic projection. Most rooms then size it every step, which rebuilds the
// projection from the widened size; a room that never does (the bonus ending room)
// would show the 16:9 projection stretched. Widen it where it's built, and remember the
// game's size so the camera step can give such a camera a matching view size.
std::atomic<double> g_projW{0}, g_projH{0};
bool filterProjection(const char* ctx, int argc, RValue* args) {
    if (!ctx || !std::strstr(ctx, "oCamera") || argc < 2 || !isNum(args[0]) || !isNum(args[1])) return false;
    const double w = args[0].real, h = args[1].real;
    if (h <= 0 || std::fabs(w / h - 16.0 / 9.0) > 0.01) return false;
    g_projW = w;
    g_projH = h;
    const ViewSize v = wantedView(w, h);
    const bool a = setIfDifferent(args[0], v.w), b = setIfDifferent(args[1], v.h);
    return a || b;
}

namespace {
// The game's own view height: its last 16:9 request, else its camera's projection.
double gameViewHeight() {
    {
        std::lock_guard lk(g_camMu);
        if (g_haveCam && g_gameH > 0) return g_gameH;
    }
    return g_projH;
}
}  // namespace

bool filterLookat(const char* ctx, int argc, RValue* args) {
    if (!g_enabled || !ctx || !std::strstr(ctx, "oCamera") || argc < 6) return false;
    for (int i = 0; i < 6; ++i)
        if (!isNum(args[i])) return false;
    g_centreY = g_gameCy = args[1].real;
    if (!g_edgeBars) {
        g_gameCx = g_centre = args[0].real;
        return false;
    }
    const double cam = query("view_get_camera", nullptr, nullptr, {0}, -1);
    const double w = cam >= 0 ? query("camera_get_view_width", nullptr, nullptr, {cam}, -1) : -1;
    const double h = cam >= 0 ? query("camera_get_view_height", nullptr, nullptr, {cam}, -1) : -1;
    if (w <= 0) return false;
    const double cx = args[0].real, cy = args[1].real;
    g_gameCx = cx;
    const Span sp = spanNow(cx);
    const double nc = clampCentreIn(cx, w, sp.lo, sp.hi);
    // Vertically only a view taller than the game's own (Vert+) is kept in: inside the
    // room, never hiding what the game itself shows.
    double ny = cy;
    const double gh = gameViewHeight();
    if (h > 0 && gh > 0 && h > gh + 0.5) {
        const Span sy = visibleSpanY(var("room_height", -1), cy - gh / 2, cy + gh / 2);
        ny = clampCentreIn(cy, h, sy.lo, sy.hi);
    }
    g_lookatThisStep = true;
    g_haveView = true;
    g_centre = nc;
    g_centreY = ny;
    g_viewW = w;
    g_viewH = h > 0 ? h : 0;
    if (nc == cx && ny == cy) return false;
    args[0].real += nc - cx;
    args[3].real += nc - cx;
    args[1].real += ny - cy;
    args[4].real += ny - cy;
    return true;
}

namespace {
// Background layer widening factor: the view as drawn over the game's own 16:9 view; 0 if not applicable.
double backgroundK(const char* ctx) {
    if (!g_enabled || !g_backgroundLayer || !g_haveView || !ctx || !std::strstr(ctx, "oCamera")) return 0;
    double gw = 0, gh = 0;
    {
        std::lock_guard lk(g_camMu);
        gw = g_haveCam ? g_gameW : 0;
        gh = g_haveCam ? g_gameH : 0;
    }
    // Wider (Hor+) or taller (Vert+) than the game's own view: grow by the larger factor.
    const double kw = gw > 0 ? g_viewW / gw : 0, kh = gh > 0 && g_viewH > 0 ? g_viewH / gh : 0;
    const double k = std::max(kw, kh);
    return k > 1.0001 ? k : 0;
}
}  // namespace

bool filterBackgroundScale(const char* ctx, int argc, RValue* args) {
    const double k = backgroundK(ctx);
    if (k == 0 || argc < 2 || !isNum(args[1])) return false;
    args[1].real = backgroundScale(args[1].real, k);
    return true;
}
bool filterBackgroundX(const char* ctx, int argc, RValue* args) {
    const double k = backgroundK(ctx);
    if (k == 0 || argc < 2 || !isNum(args[1])) return false;
    args[1].real = backgroundX(args[1].real, g_gameCx, g_centre, k);
    return true;
}
bool filterBackgroundY(const char* ctx, int argc, RValue* args) {
    const double k = backgroundK(ctx);
    if (k == 0 || argc < 2 || !isNum(args[1])) return false;
    args[1].real = backgroundX(args[1].real, g_gameCy, g_centreY, k);
    return true;
}

// The HUD event draws at fixed interface x: left-side items (health) go to the
// screen's left edge, right-side ones (shells, pause stats) to its right edge,
// centred ones stay. Applies during play, paused or not.
namespace {
// Interface events whose side items belong at the screen's edges: the HUD (health,
// shells, pause stats) and the sky-boat island panel, which slides in from the right
// and parks off-screen past x=1920.
// The island panel only moves its right side: its menu buttons sit left of centre.
// The panel's minimap is drawn by a shared map object in the GUI-end pass; it follows
// only on frames the island panel drew (the same object draws other maps too).
// Vertically (screens taller than 16:9): the HUD's side items go to the top or bottom
// edge with their column (the centred pause menu stays); the area-name banner (the
// controller's GUI-begin pass) goes to the bottom edge whole.
enum class Vertical { None, SideItems, All };
struct EdgeEvent { const char* name; bool left, right, withIslandPanel; Vertical vertical; };
constexpr EdgeEvent kEdgeEvents[] = {
    {"gml_Object_o_Persistent_Game_Control_Draw_64", true, true, false, Vertical::SideItems},
    {"gml_Object_o_5islands_Draw_64", false, true, false, Vertical::None},
    {"gml_Object_oMapDraw_fromscript_Draw_75", false, true, true, Vertical::None},
    {"gml_Object_o_Persistent_Game_Control_Draw_74", false, false, false, Vertical::All}};
constexpr const char* kIslandPanel = "gml_Object_o_5islands_Draw_64";
long g_islandPanelFrame = -1000;
// Only clearly side-placed items move; the middle third (menus, prompts) stays.
constexpr double kLeftBand = 640, kRightBand = 1280;

const EdgeEvent* edgeEvent(const char* ctx) {
    if (!g_enabled || !g_hud || !g_hudEdges || !ctx) return nullptr;
    for (auto& e : kEdgeEvents)
        if (std::strcmp(ctx, e.name) == 0) return g_play.gameplay() ? &e : nullptr;
    return nullptr;
}

// Interface units between the 16:9 band and the screen's top (and bottom) edge.
double hudShiftY() {
    const GuiMap m = guiMaximize({g_w, g_h});
    return m.scale > 0 ? m.offsetY / m.scale : 0;
}

// y moves to the top or bottom edge; x (as the game gave it) says whether it is a side item.
bool anchorHudY(const char* ctx, double x, double& y) {
    const EdgeEvent* ev = edgeEvent(ctx);
    if (!ev || ev->vertical == Vertical::None) return false;
    if (ev->vertical == Vertical::SideItems && x >= kLeftBand && x <= kRightBand) return false;
    const double dy = hudShiftY();
    if (dy <= 0) return false;
    y += y < 540 ? -dy : dy;
    return true;
}

bool anchorHud(const char* ctx, double& x) {
    const EdgeEvent* ev = edgeEvent(ctx);
    if (!ev) return false;
    if (ev->name == kEdgeEvents[1].name) g_islandPanelFrame = g_frame;
    if (ev->withIslandPanel && g_islandPanelFrame != g_frame) return false;
    const double dx = hudShift({g_w, g_h}, g_hudMaxAspect);
    if (dx == 0) return false;
    if (x < kLeftBand && ev->left) { x += dx; return true; }
    if (x > kRightBand && ev->right) { x -= dx; return true; }
    return false;
}
}  // namespace

bool filterHudX(const char* ctx, int argc, RValue* args) {
    if (argc < 1 || !args || (args[0].kind & 0x00FFFFFF) != 0) return false;
    const double x0 = args[0].real;
    bool changed = anchorHud(ctx, args[0].real);
    if (argc >= 2 && isNum(args[1])) changed |= anchorHudY(ctx, x0, args[1].real);
    return changed;
}

bool filterHudLine(const char* ctx, int argc, RValue* args) {
    if (argc < 3 || !args || !isNum(args[0]) || !isNum(args[2])) return false;
    const bool a = anchorHud(ctx, args[0].real), b = anchorHud(ctx, args[2].real);
    return a || b;
}

bool filterHudSurface(const char* ctx, int argc, RValue* args) {
    if (argc < 2 || !args || !isNum(args[1])) return false;
    return anchorHud(ctx, args[1].real);
}

bool anchorHudRect(const char* ctx, float& x1, float& y1, float& x2, float& y2) {
    if (!g_enabled || !g_hud || !ctx || !g_play.gameplay()) return false;
    const bool gui = std::strstr(ctx, "_Draw_64") || std::strstr(ctx, "_Draw_74") || std::strstr(ctx, "_Draw_75");
    bool changed = false;
    // A full-height rectangle (dimming, fades) on a screen taller than 16:9: to the
    // screen's top and bottom.
    if (gui && std::min(y1, y2) <= 0 && std::max(y1, y2) >= 1080) {
        const GuiMap m = guiMaximize({g_w, g_h});
        const double dy = m.scale > 0 ? m.offsetY / m.scale : 0;
        if (dy > 0) {
            float& lo = y1 <= y2 ? y1 : y2;
            float& hi = y1 <= y2 ? y2 : y1;
            lo = float(lo - dy);
            hi = float(hi + dy);
            changed = true;
        }
    }
    if (gui && std::min(x1, x2) <= 0 && std::max(x1, x2) >= 1920) {
        // A full-width rectangle: stretch it to the whole screen.
        const double dx = hudShift({g_w, g_h}, 0);
        if (dx == 0) return changed;
        float& lo = x1 <= x2 ? x1 : x2;
        float& hi = x1 <= x2 ? x2 : x1;
        lo = float(lo + dx);
        hi = float(hi - dx);
        return true;
    }
    double a = x1, b = x2;
    const bool ma = anchorHud(ctx, a), mb = anchorHud(ctx, b);
    x1 = float(a);
    x2 = float(b);
    return changed || ma || mb;
}

// The pause screen saves the whole frame as a sprite and draws it 1:1 in the interface
// layer, which fits only when both are 1920x1080. Map a frame-sized sprite back to
// screen pixels so it covers the screen exactly.
bool fitFrameSprite(const char* ctx, int sprite, float& x, float& y, float& xs, float& ys) {
    if (!ctx || !hudOn() || !g_play.gameplay() || !fn("sprite_get_width") || !fn("sprite_get_height")) return false;
    if (!std::strstr(ctx, "_Draw_64") && !std::strstr(ctx, "_Draw_74") && !std::strstr(ctx, "_Draw_75")) return false;
    const double w = query("sprite_get_width", nullptr, nullptr, {double(sprite)}, -1);
    const double h = query("sprite_get_height", nullptr, nullptr, {double(sprite)}, -1);
    if (w != g_w || h != g_h) {
        // A sprite stretched across the 16:9 width (the area banner's box): across the
        // screen, and to the top or bottom edge with the rest of its event.
        if (!edgeEvent(ctx) || x > 0.5f || x + w * xs < 1919.5) return false;
        const double dx = hudShift({g_w, g_h}, 0);
        double yy = y;
        const bool moved = anchorHudY(ctx, x, yy);
        if (dx == 0 && !moved) return false;
        xs = float(xs * (1920 - 2 * dx) / 1920);
        x = float(x + dx);
        y = float(yy);
        return true;
    }
    const GuiMap m = guiMaximize({g_w, g_h});
    if (m.scale <= 0) return false;
    x = float((x - m.offsetX) / m.scale);
    y = float((y - m.offsetY) / m.scale);
    xs = float(xs / m.scale);
    ys = float(ys / m.scale);
    return true;
}

bool anchorHudSprite(const char* ctx, float& x, float& y) {
    double dx = x, dy = y;
    const bool a = anchorHud(ctx, dx), b = anchorHudY(ctx, x, dy);
    x = float(dx);
    y = float(dy);
    return a || b;
}

bool anchorHudSpriteX(const char* ctx, float& x) {
    double d = x;
    if (!anchorHud(ctx, d)) return false;
    x = float(d);
    return true;
}

void resetForTests() {
    g_detectedId = -1;
    g_searchIn = 0;
    g_frame = 0;
    g_play = GameplayTracker{};
    g_zoneFrame = -1000;
    g_lookatThisStep = false;
    g_haveView = false;
    g_guiApplied = false;
    g_warnedRoom = false;
    g_projW = 0;
    g_projH = 0;
    g_islandPanelFrame = -1000;
    g_viewH = 0;
    g_gameCy = g_centreY = 0;
    std::lock_guard lk(g_camMu);
    g_haveCam = false;
}

void afterCameraStep(void* self, void* other) {
    if (fn("surface_exists")) probeOnce(self, other);
    g_play.cameraStepped(var("room", -1));
    // 1. Live Hor+/Vert+: the game only sets the view while zooming, so re-apply on change.
    double cam = 0, gw = 0, gh = 0;
    bool reapply = false;
    {
        std::lock_guard lk(g_camMu);
        if (g_haveCam) {
            const ViewSize want = wantedView(g_gameW, g_gameH);
            if (want.w != g_appliedW || want.h != g_appliedH) {
                reapply = true;
                cam = g_cam;
                gw = want.w;
                gh = want.h;
                g_appliedW = want.w;
                g_appliedH = want.h;
            }
        }
    }
    if (reapply) invoke("camera_set_view_size", self, other, {cam, gw, gh});

    // Some rooms make a camera the game never sizes (the bonus ending room, others), or
    // size it elsewhere at 16:9: a view whose shape is not the screen's would be
    // stretched over the frame, so reshape view 0's camera to the screen's (widened on
    // wide screens, taller on narrow ones), and remember it for live toggling.
    if (!reapply && g_enabled && g_horPlus && fn("camera_get_view_height") && g_w > 0 && g_h > 0) {
        const double c = query("view_get_camera", self, other, {0}, -1);
        const double vw = c >= 0 ? query("camera_get_view_width", self, other, {c}, -1) : -1;
        const double vh = c >= 0 ? query("camera_get_view_height", self, other, {c}, -1) : -1;
        static double s_loggedCam = -1;
        if (c >= 0 && c != s_loggedCam) {
            s_loggedCam = c;
            char buf[160];
            std::snprintf(buf, sizeof buf, "VIEW camera %.0f is %.1fx%.1f (screen %dx%d)", c, vw, vh, int(g_w), int(g_h));
            Log::line(buf);
        }
        const double screenAspect = double(g_w) / g_h;
        const double ph = g_projH, pw = g_projW;
        auto apply = [&](double baseW, double baseH, ViewSize want) {
            {
                std::lock_guard lk(g_camMu);
                g_haveCam = true;
                g_cam = c;
                g_gameW = baseW;
                g_gameH = baseH;
                g_appliedW = want.w;
                g_appliedH = want.h;
            }
            invoke("camera_set_view_size", self, other, {c, want.w, want.h});
        };
        if (c >= 0 && (vw <= 0 || vh <= 0) && ph > 0) {
            // Never sized: give it the projection's size, reshaped (as zooming would).
            const ViewSize want = wantedView(pw, ph);
            char buf[160];
            std::snprintf(buf, sizeof buf, "UNSIZED camera %.0f in room %.0f: sized %.1fx%.1f from its %.0fx%.0f projection",
                          c, var("room", -1), want.w, want.h, pw, ph);
            Log::line(buf);
            apply(pw, ph, want);
        } else if (vw > 0 && vh > 0 && vw / vh < screenAspect - 0.01) {
            apply(vw, vh, {vh * screenAspect, vh});  // narrower than the screen: wider
        } else if (vw > 0 && vh > 0 && screenAspect < 16.0 / 9.0 - 0.001 && vw / vh > screenAspect + 0.01) {
            apply(vw, vh, {vw, vw / screenAspect});  // a narrow screen: taller
        }
    }

    const int w = g_w, h = g_h;
    const bool lookat = g_lookatThisStep;
    g_lookatThisStep = false;
    if (!g_enabled || w <= 0 || h <= 0) return;

    // 2. Room edges. A look-at camera was handled in its filter; otherwise move the view itself.
    if (g_edgeBars && !lookat && fn("camera_get_view_x")) {
        const double c = query("view_get_camera", self, other, {0}, -1);
        const double vx = c >= 0 ? query("camera_get_view_x", self, other, {c}, 0) : 0;
        const double vw = c >= 0 ? query("camera_get_view_width", self, other, {c}, -1) : -1;
        if (vw > 0) {
            const double cx = vx + vw / 2;
            g_gameCx = cx;
            const Span sp = spanNow(cx);
            const double nc = clampCentreIn(cx, vw, sp.lo, sp.hi);
            g_haveView = true;
            g_centre = nc;
            g_viewW = vw;
            if (nc != cx)
                invoke("camera_set_view_pos", self, other,
                       {c, nc - vw / 2, query("camera_get_view_y", self, other, {c}, 0)});
        }
    }

    // 3. The frame (application surface) at the screen size, and the interface layer.
    sizeFrame(self, other, {w, h}, "gameplay");
    if (g_clearFrame) clearFrameNow(self, other);
    placeGui(self, other);
    // 4. View 0's port: where the camera draws inside the frame.
    if (g_viewport) {
        if (query("view_get_wport", self, other, {0}, w) != w) invoke("view_set_wport", self, other, {0, double(w)});
        if (query("view_get_hport", self, other, {0}, h) != h) invoke("view_set_hport", self, other, {0, double(h)});
    }
}

void afterControllerStep(void* self, void* other) {
    ++g_frame;
    g_play.roomIs(var("room", -1));
    if (!g_enabled || g_w <= 0 || g_h <= 0) return;
    placeGui(self, other);
    if (!gameplay()) {
        g_haveView = false;
        sizeFrame(self, other, frameTarget(false, g_pillarboxMenus, {g_w, g_h}), "menu");
    }
}

void afterGuiBegin(void* self, void* other) {
    if (!g_enabled || !g_edgeBars || !g_haveView || !gameplay() || !fn("draw_rectangle")) return;
    const Span sp = spanNow(g_gameCx);
    const Bars bars = edgeBarsIn(g_centre, g_viewW, sp.lo, sp.hi, g_w);
    // Top and bottom (a taller view on a narrow screen): the same rule, in y.
    Bars tb{};
    const double gh = gameViewHeight();
    if (g_viewH > 0 && gh > 0 && g_viewH > gh + 0.5) {
        const Span sy = visibleSpanY(var("room_height", -1), g_gameCy - gh / 2, g_gameCy + gh / 2);
        tb = edgeBarsIn(g_centreY, g_viewH, sy.lo, sy.hi, g_h);
    }
    if (bars.left < 0.5 && bars.right < 0.5 && tb.left < 0.5 && tb.right < 0.5) return;
    // Screen pixels to interface coordinates.
    const GuiMap m = g_guiApplied ? g_gui : GuiMap{};
    auto gx = [&](double px) { return (px - m.offsetX) / m.scale; };
    auto gy = [&](double py) { return (py - m.offsetY) / m.scale; };
    const double top = gy(0) - 2, bottom = gy(g_h) + 2;
    const double colour = query("draw_get_colour", self, other, {}, 16777215);
    const double alpha = query("draw_get_alpha", self, other, {}, 1);
    invoke("draw_set_colour", self, other, {0});
    invoke("draw_set_alpha", self, other, {1});
    if (bars.left >= 0.5) invoke("draw_rectangle", self, other, {gx(0) - 2, top, gx(bars.left), bottom, 0});
    if (bars.right >= 0.5) invoke("draw_rectangle", self, other, {gx(g_w - bars.right), top, gx(g_w) + 2, bottom, 0});
    if (tb.left >= 0.5) invoke("draw_rectangle", self, other, {gx(0) - 2, top, gx(g_w) + 2, gy(tb.left), 0});
    if (tb.right >= 0.5) invoke("draw_rectangle", self, other, {gx(0) - 2, gy(g_h - tb.right), gx(g_w) + 2, bottom, 0});
    invoke("draw_set_colour", self, other, {colour});
    invoke("draw_set_alpha", self, other, {alpha});
}
// Menus: the frame is boxed at 16:9 and the interface over it may draw past that box
// (the HUD parked just off-screen): black over everything outside it.
void afterGuiEnd(void* self, void* other) {
    if (!hudOn() || gameplay() || !fn("draw_rectangle")) return;
    const GuiMap m = guiMaximize({g_w, g_h});
    if (m.scale <= 0 || (m.offsetX < 0.5 && m.offsetY < 0.5)) return;
    const double l = -m.offsetX / m.scale - 2, r = (g_w - m.offsetX) / m.scale + 2;
    const double t = -m.offsetY / m.scale - 2, b = (g_h - m.offsetY) / m.scale + 2;
    const double colour = query("draw_get_colour", self, other, {}, 16777215);
    const double alpha = query("draw_get_alpha", self, other, {}, 1);
    invoke("draw_set_colour", self, other, {0});
    invoke("draw_set_alpha", self, other, {1});
    if (m.offsetY >= 0.5) {
        invoke("draw_rectangle", self, other, {l, t, r, 0, 0});
        invoke("draw_rectangle", self, other, {l, 1080, r, b, 0});
    }
    if (m.offsetX >= 0.5) {
        invoke("draw_rectangle", self, other, {l, t, 0, b, 0});
        invoke("draw_rectangle", self, other, {1920, t, r, b, 0});
    }
    invoke("draw_set_colour", self, other, {colour});
    invoke("draw_set_alpha", self, other, {alpha});
}
void afterLockZoneStep(void* self, void*) {
    const double l = var("bbox_left", 0, self), r = var("bbox_right", 0, self);
    if (r <= l) return;
    if (l != g_zoneL || r != g_zoneR || g_frame - g_zoneFrame > 1) {
        char b[96];
        std::snprintf(b, sizeof b, "ZONE camera lock %.0f..%.0f (game camera centre %.1f)", l, r, g_gameCx);
        Log::line(b);
    }
    g_zoneL = l;
    g_zoneR = r;
    g_zoneFrame = g_frame;
}
}  // namespace display
