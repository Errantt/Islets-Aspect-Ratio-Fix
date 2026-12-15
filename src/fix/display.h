#pragma once
#include "core/rvalue.h"
#include <string>

// The 21:9 prototype: what each [Display] switch changes, as pure functions the
// hooks call. Everything here is unit tested; the hooks only route arguments.
namespace display {
struct Settings {
    bool enabled = true;   // master switch
    bool window = true;    // game's window/frame size requests become the screen size
    bool horPlus = true;   // widen the 16:9 camera view to the screen's aspect, same height
    bool surfaces = true;  // full-screen 1920x1080 surfaces follow the screen size
    bool appSurface = true;  // the game's frame (application surface) is resized to the screen
    bool viewport = true;    // view 0's port (where the camera draws in the frame) is the screen size
    int appSurfaceId = -1;   // surface id of the application surface; -1 = auto-detect (logged)
    bool hud = true;         // the game's 1920x1080 interface layer is centred at 16:9, scaled to the screen height
    bool edgeBars = true;    // the wider view stays inside the room; black bars where the room is narrower
    bool pillarboxMenus = true;
    bool lockZones = false;  // experiment (test 6): limit the view to the camera trigger object's bounds; wrong, off
    bool hudEdges = true;    // HUD items move out to the screen's edges during play (menus stay centred)
    double hudMaxAspect = 2.4;  // how wide the HUD may spread: 21:9-ish; wider screens keep it inside (0 = no limit)
    bool backgroundLayer = true;     // the background layer kept behind the camera (sky, clouds) is scaled up with the wider view
    bool clearFrame = true;  // clear the frame to black each step: world the art doesn't cover shows black, not old frames  // outside gameplay (title, menus) the frame goes back to 1920x1080, pillarboxed
    int width = 0;         // screen size override; 0 = the desktop's current mode
    int height = 0;
};
struct Size { int w = 0, h = 0; };
inline constexpr int kApplicationSurface = 0;

Settings loadSettings(const std::wstring& iniPath);
// Override from settings, else the primary desktop's real mode (not DPI-scaled).
Size screenSize(const Settings& s);

// Hor+: a 16:9 view of height h becomes h * screenAspect wide. Views that are not
// 16:9, or screens no wider than 16:9, are returned unchanged.
double horPlusWidth(double w, double h, double screenAspect);
// The view for any screen: a 16:9 view of w x h keeps its height and widens on wider
// screens (Hor+), keeps its width and grows taller on narrower ones (Vert+). Views that
// are not 16:9 are returned unchanged.
struct ViewSize { double w = 0, h = 0; };
ViewSize aspectView(double w, double h, double screenAspect);
// The game's full-screen surfaces are created at its 1920x1080 base size.
bool isBaseSurface(double w, double h);

// Live state: the worker publishes the INI's settings (and the screen size they
// imply) once a second; the hook filters below read the latest copy.
void publish(const Settings& s);
std::string describe();  // one log line: switches, screen size, aspect

// trace::ArgFilter implementations. Each edits only numeric arguments and
// returns true when it changed something.
bool filterWindowSize(const char* ctx, int argc, RValue* args);     // window_set_size(w, h)
bool filterViewSize(const char* ctx, int argc, RValue* args);       // camera_set_view_size(cam, w, h)
bool filterSurfaceCreate(const char* ctx, int argc, RValue* args);  // surface_create(w, h, ...)

// Where the game's 1920x1080 interface layer lands on the screen: fit inside, centred.
struct GuiMap { double scale = 1, offsetX = 0, offsetY = 0; };
GuiMap guiMaximize(Size screen);
// Centre for a view viewW wide so it stays inside a room roomW wide; a room narrower
// than the view is centred. roomW <= 0 (unknown) leaves cx unchanged.
double clampCentre(double cx, double viewW, double roomW);
// Screen pixels at the left and right that show world past the room's edges, for a
// view viewW wide centred at cx in a room roomW wide, drawn screenW pixels wide.
struct Bars { double left = 0, right = 0; };
Bars edgeBars(double cx, double viewW, double roomW, double screenW);
// Interval of world x that may be shown: the room, or (in a camera lock zone) the zone
// joined with what the game's own 16:9 view shows, cut to the room.
struct Span { double lo = 0, hi = 0; };
Span visibleSpan(double roomW, bool haveZone, double zoneL, double zoneR, double gameL, double gameR);
double clampCentreIn(double cx, double viewW, double lo, double hi);
// World y that may be shown: the room (0..roomH), joined with what the game's own view
// shows (gameTop..gameBottom), so nothing the game shows is ever hidden. roomH <= 0
// (unknown): only the game's view.
Span visibleSpanY(double roomH, double gameTop, double gameBottom);
Bars edgeBarsIn(double cx, double viewW, double lo, double hi, double screenW);

// The background layer the camera keeps behind the view (sky, clouds) is sized for the game's 16:9 view.
// Widened by k = wide view / 16:9 view, uniformly, about the view drawn: a scale grows
// by k, and a position the game puts relative to its own camera centre gameCx moves
// out by k around the view's centre viewCx.
double backgroundScale(double s, double k);
double backgroundX(double x, double gameCx, double viewCx, double k);

// Gameplay = the current room has a running game camera. Pausing stops the camera
// but stays in the room, so the frame stays wide.
class GameplayTracker {
public:
    void roomIs(double room) { room_ = room; }
    void cameraStepped(double room) { camRoom_ = room; }
    bool gameplay() const { return camRoom_ == room_; }
private:
    double room_ = -1e9, camRoom_ = -2e9;
};

// How far (interface units, negative = left) the HUD moves so its left edge meets the
// screen's, for a screen no wider than maxAspect (0 = any). 0 at 16:9 or narrower.
double hudShift(Size screen, double maxAspect);

// Size the frame should have: the screen in gameplay, or 1920x1080 in menus when
// pillarboxing is on.
Size frameTarget(bool gameplay, bool pillarboxMenus, Size screen);

// trace::ResultFilter: with the interface centred at 16:9, the game still sees a
// 1920x1080 interface layer.
void resultGuiWidth(const char* ctx, int argc, RValue* args, RValue& result);
void resultGuiHeight(const char* ctx, int argc, RValue* args, RValue& result);
// trace::ArgFilter for matrix_build_lookat in the camera's step: keeps the view inside the room.
bool filterLookat(const char* ctx, int argc, RValue* args);
// trace::ArgFilters for the camera's background layer (only from the camera's own events).
bool filterBackgroundScale(const char* ctx, int argc, RValue* args);  // layer_background_x/yscale(bg, s)
bool filterBackgroundX(const char* ctx, int argc, RValue* args);      // layer_x(layer, x)
bool filterBackgroundY(const char* ctx, int argc, RValue* args);      // layer_y(layer, y)

// Engine built-ins this module calls itself (from the resolved addresses; calls
// go through the trace hooks, so they are logged like the game's own).
void bind(const char* builtin, void* fn);
// Engine variable getters: bool get(CInstance* self, int arrayIndex, RValue* out).
void bindVar(const char* var, void* getter);
// Runs on the game thread after oCamera_Step_0. Re-applies Hor+ when the switch
// changes (the game only sets the view while zooming), and keeps the frame and
// view 0's port at the screen size. Each change is made once, not every frame.
void afterCameraStep(void* self, void* other);
// After the always-present controller's step: interface layer placement, and the
// frame back to 1920x1080 once no camera has run for a few frames (menus).
void afterControllerStep(void* self, void* other);
// After a camera lock object's step: remembers its horizontal bounds.
void afterLockZoneStep(void* self, void* other);
// draw_text / scribble_draw filter: HUD items move out to their side's screen edge.
bool filterHudX(const char* ctx, int argc, RValue* args);
// draw_line_width (x1, x2) and better_scaling_draw_surface (x is its second argument).
bool filterHudLine(const char* ctx, int argc, RValue* args);
bool filterHudSurface(const char* ctx, int argc, RValue* args);
// matrix_build_projection_ortho filter: the camera object's fixed 16:9 projection, widened.
bool filterProjection(const char* ctx, int argc, RValue* args);
// Same, for the direct sprite draws YYC compiles draw_sprite(_ext) into (the health bar).
bool anchorHudSpriteX(const char* ctx, float& x);
// Both: side items to the screen's side edges, and (screens taller than 16:9) to the top
// or bottom edge.
bool anchorHudSprite(const char* ctx, float& x, float& y);
// The pause snapshot: a sprite the size of the frame drawn in an interface event during
// play is mapped back to screen pixels (position and scale).
bool fitFrameSprite(const char* ctx, int sprite, float& x, float& y, float& xs, float& ys);
// draw_rectangle's direct routine: full-width (or full-height) rectangles in GUI events
// (dimming) cover the whole screen during play; others follow the side anchoring.
bool anchorHudRect(const char* ctx, float& x1, float& y1, float& x2, float& y2);
// After the controller's GUI-begin draw: black bars over world past the room's edges.
void afterGuiBegin(void* self, void* other);
// After the controller's GUI-end draw: in menus, black over the interface outside its 16:9 box.
void afterGuiEnd(void* self, void* other);
// Forget the detected frame and the last camera (tests only).
void resetForTests();
}  // namespace display
