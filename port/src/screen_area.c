#include <PR/ultratypes.h>

#include "levels.h"
#include "main/display_list_builder.h"
#include "gfx/hd_pack.h"
#include "widescreen.h"

#define FILL_HEIGHT RS64_AREA_ZOOM
#define FIT_BOTH (RS64_AREA_ZOOM | RS64_AREA_FIT)
#define SIDES_3D RS64_AREA_WIDE
#define CUTSCENE_ASPECT (640.0f / 340.0f)
#define LOGO_ASPECT (4.0f / 3.0f)
#define LOGO_FLIGHT_FRAME 107
#define LOGO_NO_GROUND 0.1f
#define WIPE_COLUMN (5.0f / 14.0f)
#define WIPE_ROW (1.0f / 7.0f)
#define WIPE_MOST_SIDES 4

enum {
    HANGAR = 0,
    BRIEFING = 1,
    TITLE_AND_MAIN_MENU = 2,
    RESULTS = 3,
    CRAWL = 6,
    CREDITS = 8,
    CONCERT_HALL = 10,
    MENU_SCREENS = 13
};

extern u8 gMenuOverlayActive;
extern u16 gMenuOverlayScreen;
extern u8 gCinematicActive;
extern enum Level gCurrentLevel;
extern s32 gCutsceneFrame;

static float cutscene_reach = 1.0f;

static const u8 menu_areas[MENU_SCREENS] = {
    [HANGAR] = SIDES_3D | FILL_HEIGHT,
    [BRIEFING] = SIDES_3D | FILL_HEIGHT,
    [TITLE_AND_MAIN_MENU] = FILL_HEIGHT,
    [RESULTS] = FILL_HEIGHT,
    [CRAWL] = SIDES_3D | FIT_BOTH,
    [CREDITS] = FIT_BOTH,
    [CONCERT_HALL] = FIT_BOTH,
};

static unsigned mission_area(void) {
    rs64_widescreen_set_flight_lines(rs64_shown_lines(gDisplayFullHeight - (s32)gScreenHeight, gVideoFlags[3]));
    return SIDES_3D | FILL_HEIGHT;
}

unsigned rs64_screen_area(int mission_camera) {
    if (mission_camera) {
        return mission_area();
    }
    if (gMenuOverlayActive || gCinematicActive) {
        rs64_widescreen_set_flight_lines(0.0f);
    }
    if (gMenuOverlayActive) {
        return gMenuOverlayScreen < MENU_SCREENS ? menu_areas[gMenuOverlayScreen] : 0;
    }
    if (gCinematicActive) {
        return SIDES_3D | FILL_HEIGHT;
    }
    return 0;
}

int rs64_far_sky(int mission_camera) {
    return mission_camera || (gCinematicActive && !gMenuOverlayActive);
}

float rs64_camera_wide_scale(int mission_camera, float picture_aspect) {
    float scale = rs64_widescreen_wide_scale();

    if (scale <= 1.0f || mission_camera) {
        return scale;
    }
    if (!(rs64_screen_area(0) & RS64_AREA_WIDE) || !(picture_aspect > 0.0f)) {
        return 1.0f;
    }
    scale = rs64_widescreen_current() / picture_aspect;
    return scale > 1.0f ? scale : 1.0f;
}

int rs64_cutscene_cells(int n64_cells) {
    cutscene_reach = rs64_camera_wide_scale(0, gCurrentLevel == LEVEL_LOGO ? LOGO_ASPECT : CUTSCENE_ASPECT);
    return (int)((float)n64_cells * cutscene_reach + 0.999f);
}

float rs64_terrain_wide_scale(int mission_camera, float picture_aspect) {
    float scale = rs64_camera_wide_scale(mission_camera, picture_aspect);

    if (scale > 1.0f && gCinematicActive && gCurrentLevel == LEVEL_LOGO && gCutsceneFrame < LOGO_FLIGHT_FRAME) {
        return LOGO_NO_GROUND;
    }
    return mission_camera || scale < cutscene_reach ? scale : cutscene_reach;
}

void rs64_fit_screen_wipe(float m[4][3]) {
    if (rs64_widescreen_wide_scale() <= 1.0f && (!rs64_hd_pack_is_open() || rs64_hd_pack_wide_art_only())) {
        return;
    }
    m[0][0] = WIPE_COLUMN;
    m[1][1] = WIPE_ROW;
    m[3][0] = m[3][1] = 0.0f;
}

int rs64_wipe_side_columns(int columns) {
    float reach = (rs64_widescreen_wide_scale() - 1.0f) * (float)columns / 2.0f;
    int sides;

    if (!rs64_widescreen_wide_art() || !rs64_hd_pack_is_open() || reach <= 0.0f) {
        return 0;
    }
    sides = (int)reach;
    sides += (float)sides < reach;
    return sides < WIPE_MOST_SIDES ? sides : WIPE_MOST_SIDES;
}

int rs64_boot_logos_showing(void) {
    return gCinematicActive && gCurrentLevel == LEVEL_LOGO;
}
