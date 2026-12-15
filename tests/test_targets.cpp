#include "fixtures.h"
#include "core/pe_image.h"
#include "core/yyc_scripts.h"
#include "hooks/targets.h"
#include "hooks/trace.h"
#include <algorithm>

static bool has(const std::vector<std::pair<std::string, uint64_t>>& v, std::string_view n) {
    return std::any_of(v.begin(), v.end(), [&](auto& e) { return e.first == n; });
}

TEST(targets_all_traced_scripts_exist_in_epic_build) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    if (!s) { CHECK(false); return; }
    for (auto n : targets::kTracedScripts) CHECK(s->find(n).has_value());
}

TEST(targets_events_selected_by_prefix_and_suffix) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    auto s = YycScripts::build(*img);
    if (!s) { CHECK(false); return; }
    auto ev = targets::selectEvents(*s);
    CHECK(has(ev, "gml_Object_oCamera_Step_0"));
    CHECK(has(ev, "gml_Object_camera_sticky_deathmatch_Draw_75"));
    CHECK(has(ev, "gml_Object_GameControl_Draw_75"));
    CHECK(has(ev, "gml_Object_A3_Boss_Control_Draw_64"));
    CHECK(!has(ev, "gml_Object_oPlayer_Other_5"));
    CHECK(!has(ev, "gml_Script_set_resolution"));
    CHECK(has(ev, "gml_Object_GameControl_Draw_0"));  // world draws too (test 7: find the vignette)
    CHECK(ev.size() > 100 && ev.size() <= trace::kMaxEvents);
}
