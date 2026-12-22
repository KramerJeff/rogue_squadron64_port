#include <PR/ultratypes.h>

#include "levels.h"
#include "main/display_list_builder.h"
#include "widescreen.h"

#define FILL_HEIGHT RS64_AREA_ZOOM
#define FIT_BOTH (RS64_AREA_ZOOM | RS64_AREA_FIT)
#define SIDES_3D RS64_AREA_WIDE
#define CUTSCENE_ASPECT (640.0f / 340.0f)
#define LOGO_ASPECT (4.0f / 3.0f)
#define LOGO_FLIGHT_FRAME 107
#define LOGO_NO_GROUND 0.1f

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
