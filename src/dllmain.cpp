// Islets Ultrawide Fix: version.dll proxy entry point.
// Resolves game scripts, events and engine built-ins by name and hooks the few the fix
// needs; the [Display] switches (re-read every second) decide what each hook changes.
// With [Debug] Trace=1 it also hooks and logs many more calls, for bug reports.
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "core/builtins.h"
#include "core/inline_draw.h"
#include "core/config.h"
#include "core/diag.h"
#include "core/ini_watch.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/pe_image.h"
#include "core/yyc_scripts.h"
#include "fix/display.h"
#include "hooks/gate.h"
#include "hooks/targets.h"
#include "hooks/trace.h"
#include "proxy/proxy.h"

#define IUF_VERSION "1.0.2"
#ifdef _WIN64
#define IUF_ARCH "x64"
#else
#define IUF_ARCH "x86"
#endif

namespace {
namespace fs = std::filesystem;
HMODULE g_self = nullptr;

fs::path modulePath(HMODULE m) {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(m, buf.data(), DWORD(buf.size()));
        if (n < buf.size()) { buf.resize(n); return buf; }
        buf.resize(buf.size() * 2);
    }
}

std::string hex(uint64_t v) { char b[24]; std::snprintf(b, sizeof b, "0x%llx", (unsigned long long)v); return b; }

bool openLog(const fs::path& gameDir, size_t maxBytes) {
    for (auto& c : paths::logCandidates(gameDir.wstring())) {
        std::error_code ec;
        fs::create_directories(fs::path(c).parent_path(), ec);
        if (Log::open(c, maxBytes)) {
            Log::line("Islets Ultrawide Fix " IUF_VERSION " (" IUF_ARCH ")");
            Log::line("log: " + fs::path(c).string());
            return true;
        }
    }
    return false;
}

// The [Display] switches act through these built-ins' arguments.
trace::ArgFilter scriptFilterFor(const std::string& script) {
    if (script == "gml_Script_scribble_draw") return &display::filterHudX;
    if (script == "gml_Script_better_scaling_draw_surface") return &display::filterHudSurface;
    return nullptr;
}
trace::ArgFilter filterFor(const std::string& builtin) {
    if (builtin == "draw_text") return &display::filterHudX;
    if (builtin == "draw_line_width") return &display::filterHudLine;
    if (builtin == "matrix_build_projection_ortho") return &display::filterProjection;
    if (builtin == "window_set_size") return &display::filterWindowSize;
    if (builtin == "camera_set_view_size") return &display::filterViewSize;
    if (builtin == "surface_create") return &display::filterSurfaceCreate;
    if (builtin == "matrix_build_lookat") return &display::filterLookat;
    if (builtin == "layer_background_xscale" || builtin == "layer_background_yscale") return &display::filterBackgroundScale;
    if (builtin == "layer_x") return &display::filterBackgroundX;
    if (builtin == "layer_y") return &display::filterBackgroundY;
    return nullptr;
}
trace::ResultFilter resultFor(const std::string& builtin) {
    if (builtin == "display_get_gui_width") return &display::resultGuiWidth;
    if (builtin == "display_get_gui_height") return &display::resultGuiHeight;
    return nullptr;
}
trace::EventAfter afterFor(const std::string& event) {
    if (event == "gml_Object_oCamera_Step_0" || event == "gml_Object_oCamera_noplayer_Step_0")
        return &display::afterCameraStep;
    if (event == "gml_Object_o_Persistent_Game_Control_Step_0") return &display::afterControllerStep;
    if (event == "gml_Object_o_Persistent_Game_Control_Draw_74") return &display::afterGuiBegin;
    if (event == "gml_Object_o_Persistent_Game_Control_Draw_75") return &display::afterGuiEnd;
    if (event.starts_with("gml_Object_camera_") && event.ends_with("_Step_0")) return &display::afterLockZoneStep;
    return nullptr;
}
bool eventsOnly(const std::string& builtin) {
    for (auto n : kEventOnlyBuiltins)
        if (builtin == n) return true;
    return false;
}

struct Target { std::string name; uint64_t va; enum Kind { Script, Event, Builtin } kind; };

DWORD WINAPI worker(LPVOID) {
    const std::wstring ini = (modulePath(g_self).parent_path() / L"IsletsUltrawideFix.ini").wstring();
    Config cfg = config::load(ini);
    trace::setVerbose(cfg.trace);
    fs::path exe = modulePath(nullptr);
    openLog(exe.parent_path(), size_t(cfg.maxLogMB) << 20);  // the fix runs without a log too
    Log::line("exe: " + exe.string());
    display::publish(display::loadSettings(ini));
    std::string displayState = display::describe();
    Log::line(displayState);

    auto img = PeImage::fromModule(GetModuleHandleW(nullptr));
    if (!img) { Log::line("ERROR cannot parse game exe headers; doing nothing"); Log::line("READY 0 hooks"); return 0; }
    BuildInfo b = diag::identify(*img, {});
    std::string secs;
    for (auto& s : b.sections) secs += (secs.empty() ? "" : ",") + s;
    Log::line("build: pe_timestamp=" + hex(b.peTimestamp) + " packer=" + b.packer + " sections=" + secs +
              " base=" + hex(img->imageBase()));

    // Packed exes decrypt after load: retry until both resolve or time runs out.
    std::optional<YycScripts> scripts;
    std::optional<Builtins> builtins;
    const DWORD start = GetTickCount();
    auto timeLeft = [&] { return GetTickCount() - start <= DWORD(cfg.resolveTimeoutMs); };
    for (;;) {
        if (!scripts) scripts = YycScripts::build(*img);
        if (!builtins) builtins = Builtins::build(*img, kTracedBuiltins);
        if ((scripts && builtins) || !gate::retryLookups(b.packer) || !timeLeft()) break;
        Sleep(100);
    }
    Log::line("lookup took " + std::to_string(GetTickCount() - start) + " ms; scripts table " +
              (scripts ? hex(scripts->tableVa()) + " (" + std::to_string(scripts->count()) + " entries)" : "NOT FOUND") +
              "; built-in registration " + (builtins ? hex(builtins->registrationVa()) : "NOT FOUND"));

    // Collect targets, logging what was and wasn't found.
    const uint64_t base = img->imageBase();
    std::vector<Target> want;
    auto note = [&](const std::string& name, std::optional<uint64_t> va, Target::Kind k) {
        if (va) {
            if (cfg.trace) Log::line("RESOLVED " + name + " " + hex(*va) + " (rva " + hex(*va - base) + ")");
            want.push_back({name, *va, k});
        } else Log::line("MISSING " + name);
    };
    for (auto n : targets::kTracedScripts) note(std::string(n), scripts ? scripts->find(n) : std::nullopt, Target::Script);
    if (scripts) {
        auto d = targets::dedupeByVa(targets::selectEvents(*scripts));
        for (auto& [alias, kept] : d.aliases) Log::line("ALIAS " + alias + " = " + kept + " (same code; logged under " + kept + ")");
        for (auto& [name, va] : d.unique) note(name, va, Target::Event);
    }
    for (auto n : kTracedBuiltins) note(std::string(n), builtins ? builtins->find(n) : std::nullopt, Target::Builtin);

    // Packed: wait until the code we would patch has stopped changing.
    bool stable = false;
    if (b.packer != "none" && builtins) {
        std::vector<uint64_t> vas;
        for (auto& t : want) vas.push_back(t.va);
        const DWORD gateStart = GetTickCount();
        while (!stable && GetTickCount() - gateStart <= DWORD(cfg.resolveTimeoutMs)) {
            auto s1 = gate::snapshot(*img, vas);
            Sleep(500);
            bool stillOk = Builtins::build(*img, kTracedBuiltins).has_value();
            stable = stillOk && !s1.empty() && gate::snapshot(*img, vas) == s1;
        }
        Log::line(std::string("packed exe: target bytes ") + (stable ? "stable" : "NOT stable"));
    }
    if (!gate::safeToHook(b.packer, builtins.has_value(), stable)) {
        Log::line("NOT SAFE TO HOOK (packer=" + b.packer + "); doing nothing");
        want.clear();
    }

    // Without tracing, built-ins the fix doesn't change aren't hooked. Scripts and events
    // always are: they tell the fix's filters which game code is drawing.
    std::vector<Target> hooks;
    for (auto& t : want)
        if (cfg.trace || t.kind != Target::Builtin || filterFor(t.name) || resultFor(t.name)) hooks.push_back(t);
    Log::line("hooking " + std::to_string(hooks.size()) + " of " + std::to_string(want.size()) + " resolved names");
    bool mh = !want.empty() && trace::init();
    if (!want.empty() && !mh) Log::line("ERROR MinHook init failed; no hooks");
    if (mh) {
        for (auto& t : hooks) {
            bool ok = t.kind == Target::Script ? trace::hookScript(t.name.c_str(), reinterpret_cast<void*>(t.va), scriptFilterFor(t.name))
                    : t.kind == Target::Event  ? trace::hookEvent(t.name.c_str(), reinterpret_cast<void*>(t.va), afterFor(t.name))
                                               : trace::hookBuiltin(t.name.c_str(), reinterpret_cast<void*>(t.va),
                                                                    filterFor(t.name), resultFor(t.name), eventsOnly(t.name));
            if (!ok) Log::line("HOOK FAILED " + t.name);
        }
        // The fix calls some built-ins itself (through the hook where there is one).
        for (auto& t : want)
            if (t.kind == Target::Builtin) display::bind(t.name.c_str(), reinterpret_cast<void*>(t.va));
        // Built-ins only the fix calls (not hooked), and engine variable getters.
        if (auto fixFns = Builtins::build(*img, kFixBuiltins)) {
            for (auto n : kFixBuiltins)
                if (auto va = fixFns->find(n)) display::bind(std::string(n).c_str(), reinterpret_cast<void*>(*va));
            for (auto& m : fixFns->missing()) Log::line("MISSING " + m);
        } else Log::line("MISSING fix built-ins (draw colour/alpha, view_get_camera)");
        if (auto vars = Builtins::build(*img, kEngineVars)) {
            for (auto n : kEngineVars)
                if (auto va = vars->find(n)) {
                    Log::line("RESOLVED var " + std::string(n) + " " + hex(*va));
                    display::bindVar(std::string(n).c_str(), reinterpret_cast<void*>(*va));
                }
        } else Log::line("MISSING engine variables (room_width, application_surface)");
        // The direct sprite draws YYC compiles draw_sprite(_ext) into (the HUD health bar).
        const std::pair<const char*, trace::InlineDraw> inl[] = {{"draw_sprite_ext", trace::InlineDraw::SpriteExt},
                                                                {"draw_sprite", trace::InlineDraw::Sprite}};
        for (auto [name, kind] : inl) {
            auto w = builtins ? builtins->find(name) : std::nullopt;
            auto va = w ? inline_draw::find(*img, *w) : std::nullopt;
            const std::string label = std::string("yyc ") + name;
            if (!va) { Log::line("MISSING " + label); continue; }
            Log::line("RESOLVED " + label + " " + hex(*va) + " (rva " + hex(*va - base) + ")");
            if (!trace::hookInlineDraw(label.c_str(), reinterpret_cast<void*>(*va), kind, &display::anchorHudSprite))
                Log::line("HOOK FAILED " + label);
        }
        trace::setInlineExtFit(&display::fitFrameSprite);
        {  // draw_rectangle's direct routine (the island panel's background)
            auto w = builtins ? builtins->find("draw_rectangle") : std::nullopt;
            auto va = w ? inline_draw::findTail(*img, *w) : std::nullopt;
            if (!va) Log::line("MISSING yyc draw_rectangle");
            else {
                Log::line("RESOLVED yyc draw_rectangle " + hex(*va) + " (rva " + hex(*va - base) + ")");
                if (!trace::hookInlineRect("yyc draw_rectangle", reinterpret_cast<void*>(*va), &display::anchorHudRect))
                    Log::line("HOOK FAILED yyc draw_rectangle");
            }
        }
        if (trace::hookCount() && !trace::enableAll()) Log::line("ERROR enabling hooks failed");
    }
    Log::line("READY " + std::to_string(trace::hookCount()) + " hooks");

    if (!trace::hookCount()) { Log::line("nothing hooked; stopping"); return 0; }

    // Live INI: re-read [Display] when its folder changes (the INI saved); log the state
    // whenever it changes. With tracing, also flush repeat counts once a second.
    IniWatch watch(modulePath(g_self).parent_path().wstring());
    if (!watch.ok()) Log::line("live settings unavailable (no change notification); restart to apply INI edits");
    if (!watch.ok() && !cfg.trace) return 0;
    for (;;) {
        if (watch.ok() ? watch.wait(cfg.trace ? 1000 : INFINITE) : (Sleep(1000), false)) {
            display::publish(display::loadSettings(ini));
            if (std::string now = display::describe(); now != displayState) { Log::line(now); displayState = now; }
        }
        if (cfg.trace) Log::tick();
    }
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
        proxy::init();
        // Only inside the game; anywhere else this DLL just forwards version.dll.
        if (paths::isGameExe(modulePath(nullptr).wstring()))
            if (HANDLE t = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
