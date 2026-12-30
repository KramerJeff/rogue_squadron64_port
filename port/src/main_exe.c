#include "app_start.h"
#include "debug/debug.h"
#include "debug/draw_limits.h"
#include "debug/extra_triangles.h"
#include "debug/film.h"
#include "debug/land_tool.h"
#include "debug/mission_event.h"
#include "debug/model_view.h"
#include "debug/state_print.h"
#include "debug/static_models.h"

int main(int argc, char **argv) {
    rs64_debug_install();
    rs64_mission_event_install();
    rs64_mission_state_install();
    rs64_draw_limits_install();
    rs64_static_models_install();
    rs64_extra_triangles_install();
    rs64_wipe_direction_install();
    rs64_sky_tool_install();
    rs64_land_tool_install();
#ifndef _WIN32
    rs64_model_view_install();
#endif
#ifndef __ANDROID__
    rs64_film_install();
#endif
    return rs64_main(argc, argv);
}
