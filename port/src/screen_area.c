#include <PR/ultratypes.h>

#include "levels.h"
#include "widescreen.h"

#define FILL_HEIGHT RS64_AREA_ZOOM
#define FIT_BOTH (RS64_AREA_ZOOM | RS64_AREA_FIT)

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

static const u8 menu_areas[MENU_SCREENS] = {
    [HANGAR] = FILL_HEIGHT,
    [BRIEFING] = FILL_HEIGHT,
    [TITLE_AND_MAIN_MENU] = FILL_HEIGHT,
    [RESULTS] = FILL_HEIGHT,
    [CRAWL] = FIT_BOTH,
    [CREDITS] = FIT_BOTH,
    [CONCERT_HALL] = FIT_BOTH,
};

unsigned rs64_screen_area(int mission_camera) {
    if (mission_camera) {
        return RS64_AREA_WIDE;
    }
    if (gMenuOverlayActive) {
        return gMenuOverlayScreen < MENU_SCREENS ? menu_areas[gMenuOverlayScreen] : 0;
    }
    if (gCinematicActive) {
        return gCurrentLevel == LEVEL_LOGO ? RS64_AREA_WIDE | FILL_HEIGHT : FILL_HEIGHT;
    }
    return 0;
}
