#pragma once
#include "pe_image.h"
#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Engine built-ins traced in phase 0 (see docs/builtins-notes.md).
inline constexpr std::array<std::string_view, 131> kTracedBuiltins = {
    "camera_set_view_size", "camera_set_view_pos", "camera_get_view_width", "camera_get_view_height",
    "camera_get_view_x", "camera_get_view_y",
    "view_set_wport", "view_set_hport", "surface_resize", "surface_create", "window_set_size",
    "window_get_width", "window_get_height", "display_get_width", "display_get_height",
    "display_set_gui_size", "display_set_gui_maximize", "display_get_gui_width", "display_get_gui_height",
    "application_surface_draw_enable", "window_set_fullscreen",
    // phase 1: called by the fix itself (frame and view-port sizing)
    "surface_get_width", "surface_get_height", "surface_exists", "view_get_wport", "view_get_hport",
    // test 5: how the camera is placed and what draws full-screen surfaces
    "matrix_build_lookat", "camera_set_view_mat", "draw_surface", "draw_surface_ext", "draw_surface_stretched",
    "draw_surface_stretched_ext", "draw_surface_part_ext", "draw_sprite_ext", "draw_sprite_stretched",
    "draw_sprite_stretched_ext", "draw_rectangle",
    // test 6: what draws the vignette and the pause dimming
    "draw_sprite", "draw_sprite_part", "draw_sprite_part_ext", "draw_sprite_general", "draw_sprite_tiled_ext",
    "draw_rectangle_colour", "shader_set", "draw_surface_part",
    // test 8: how the camera moves and sizes the background layer
    "layer_x", "layer_y", "layer_background_xscale", "layer_background_yscale", "layer_get_id",
    "layer_background_get_id", "layer_hspeed", "layer_background_htiled", "layer_background_stretch",
    // test 9: what the HUD, pause menu and area banner draw with (traced inside events only)
    "draw_self", "draw_text", "draw_text_ext", "draw_text_transformed", "draw_text_ext_transformed",
    "draw_text_colour", "draw_text_transformed_colour", "draw_text_ext_transformed_colour", "draw_sprite_pos", "draw_healthbar",
    "draw_line", "draw_line_width", "draw_triangle", "draw_circle", "draw_roundrect",
    "draw_roundrect_ext", "draw_primitive_begin", "draw_primitive_begin_texture", "vertex_submit", "matrix_set",
    // test 11: every draw function, to find what draws the health bar
    "draw_arrow", "draw_circle_colour", "draw_ellipse", "draw_ellipse_colour", "draw_flush",
    "draw_line_colour", "draw_line_width_colour", "draw_point", "draw_point_colour", "draw_primitive_end",
    "draw_roundrect_colour", "draw_roundrect_colour_ext", "draw_sprite_tiled", "draw_surface_general", "draw_surface_tiled",
    "draw_surface_tiled_ext", "draw_text_ext_colour", "draw_tile", "draw_tilemap", "draw_triangle_colour",
    "draw_vertex", "draw_vertex_colour", "draw_vertex_texture", "draw_vertex_texture_colour",
    // test 12: how cameras are made and projected
    "camera_set_proj_mat", "matrix_build_projection_ortho", "matrix_build_projection_perspective", "camera_create", "camera_create_view", "view_set_camera", "camera_apply", "camera_set_view_border", "view_set_visible",
    // test 19: how the pause screen keeps the world on screen
    "surface_copy", "surface_copy_part", "sprite_delete", "surface_free",
    "instance_deactivate_all", "instance_deactivate_object", "instance_deactivate_region", "instance_activate_all",
    "instance_activate_object", "instance_activate_region", "application_surface_enable", "draw_enable_drawevent",
    "layer_set_visible", "sprite_get_width", "sprite_get_height",
    // test 20: how the pause snapshot is made and shown
    "layer_sprite_create", "layer_sprite_change",
    "layer_sprite_xscale", "layer_sprite_yscale", "layer_background_create", "layer_background_change",
    "layer_background_sprite", "layer_create", "layer_depth"};

// Built-ins the fix calls directly, never hooked: they run hundreds of times a frame.
inline constexpr std::array<std::string_view, 8> kFixBuiltins = {
    "draw_set_colour", "draw_get_colour", "draw_set_alpha",     "draw_get_alpha",
    "view_get_camera", "draw_clear",      "surface_set_target", "surface_reset_target"};
// Traced only inside hooked game events (GUI draws): they run hundreds of times a frame.
inline constexpr std::array<std::string_view, 60> kEventOnlyBuiltins = {
    "draw_sprite_ext", "draw_sprite_stretched", "draw_sprite_stretched_ext", "draw_rectangle", "draw_sprite",
    "draw_sprite_part", "draw_sprite_part_ext", "draw_sprite_general", "draw_sprite_tiled_ext",
    "draw_rectangle_colour", "draw_surface_part",
    "draw_self", "draw_text", "draw_text_ext", "draw_text_transformed", "draw_text_ext_transformed",
    "draw_text_colour", "draw_text_transformed_colour", "draw_text_ext_transformed_colour", "draw_sprite_pos", "draw_healthbar",
    "draw_line", "draw_line_width", "draw_triangle", "draw_circle", "draw_roundrect",
    "draw_roundrect_ext", "draw_primitive_begin", "draw_primitive_begin_texture", "vertex_submit", "matrix_set",
    // test 11: every draw function, to find what draws the health bar
    "draw_arrow", "draw_circle_colour", "draw_ellipse", "draw_ellipse_colour", "draw_flush",
    "draw_line_colour", "draw_line_width_colour", "draw_point", "draw_point_colour", "draw_primitive_end",
    "draw_roundrect_colour", "draw_roundrect_colour_ext", "draw_sprite_tiled", "draw_surface", "draw_surface_ext",
    "draw_surface_general", "draw_surface_part_ext", "draw_surface_stretched", "draw_surface_stretched_ext", "draw_surface_tiled",
    "draw_surface_tiled_ext", "draw_text_ext_colour", "draw_tile", "draw_tilemap", "draw_triangle_colour",
    "draw_vertex", "draw_vertex_colour", "draw_vertex_texture", "draw_vertex_texture_colour"};

// Engine variables (getter: bool get(CInstance* self, int arrayIndex, RValue* out)).
inline constexpr std::array<std::string_view, 6> kEngineVars = {"room_width", "room_height", "application_surface",
                                                               "room",       "bbox_left",   "bbox_right"};

// Finds built-in C functions from the runtime's registration sequence. x64:
//   lea rdx,[fn] ; mov r8d,argc ; lea rcx,[name] ; call Function_Add
// x86 (cdecl): push flag ; push argc ; push fn ; push name ; call Function_Add
class Builtins {
public:
    static std::optional<Builtins> build(const PeImage& img, std::span<const std::string_view> names);
    std::optional<uint64_t> find(std::string_view name) const;
    const std::vector<std::string>& missing() const { return missing_; }
    uint64_t registrationVa() const { return registration_; }
    size_t count() const { return byName_.size(); }

private:
    std::map<std::string, uint64_t, std::less<>> byName_;
    std::vector<std::string> missing_;
    uint64_t registration_ = 0;
};
