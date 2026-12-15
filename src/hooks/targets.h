#pragma once
#include "core/yyc_scripts.h"
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What phase 0 traces, by name.
namespace targets {
inline constexpr std::array<std::string_view, 11> kTracedScripts = {
    "gml_Script_scribble_draw", "gml_Script_scribble_set_transform",  // test 9: HUD/menu text and where it goes
    "gml_Script_set_resolution", "gml_Script_resolution_apply", "gml_Script_auto_set_resolution",
    "gml_Script_change_resolution", "gml_Script_change_window_mode", "gml_Script_scr_reset_window",
    "gml_Script_better_scaling_draw_sprite", "gml_Script_better_scaling_draw_surface", "gml_Script_Camera_Return"};

// Camera/map objects (every event) plus every GUI draw event (Draw_64 GUI, Draw_74 GUI begin, Draw_75 GUI end).
inline constexpr std::array<std::string_view, 5> kEventPrefixes = {
    "gml_Object_oCamera", "gml_Object_camera_", "gml_Object_o_camera_trigger_", "gml_Object_o_swingcamera_",
    "gml_Object_o_fullmap_surf_"};
// test 7: also every world draw (Draw, Draw Begin, Draw End) to find what draws the vignette.
inline constexpr std::array<std::string_view, 6> kEventSuffixes = {"_Draw_64", "_Draw_74", "_Draw_75",
                                                                   "_Draw_0",  "_Draw_72", "_Draw_73"};
// Single events the fix runs after: the always-present controller's step.
inline constexpr std::array<std::string_view, 3> kEventNames = {"gml_Object_o_Persistent_Game_Control_Step_0",
    "gml_Object_o_Persistent_Game_Control_Draw_0", "gml_Object_GameControl_Draw_0"};

std::vector<std::pair<std::string, uint64_t>> selectEvents(const YycScripts& scripts);

// The linker may fold identical functions onto one address. Keep the first name
// per VA; report the rest as (alias, kept name).
struct Deduped {
    std::vector<std::pair<std::string, uint64_t>> unique;
    std::vector<std::pair<std::string, std::string>> aliases;
};
Deduped dedupeByVa(const std::vector<std::pair<std::string, uint64_t>>& in);
}  // namespace targets
