#include "levels.h"

#include "frame_rate.h"
#include "panel.h"
#include "perf_scene.h"

#define MODE_PAUSED 5
#define MISSION_CUTSCENE 0x104u

extern unsigned char gMenuOverlayActive;
extern unsigned char gCinematicActive;
extern unsigned int gMissionFlags;
extern unsigned int gMissionMode;

static int activity(void) {
    if (rs64_panel_open()) {
        return RS64_ACTIVITY_PAUSED;
    }
    if (gMenuOverlayActive) {
        return RS64_ACTIVITY_MENU;
    }
    if (gCinematicActive) {
        return RS64_ACTIVITY_CUTSCENE;
    }
    if (gMissionMode == MODE_PAUSED) {
        return RS64_ACTIVITY_PAUSED;
    }
    if (gMissionFlags & MISSION_CUTSCENE) {
        return RS64_ACTIVITY_CUTSCENE;
    }
    return rs64_frame_rate_in_flight() ? RS64_ACTIVITY_FLYING : RS64_ACTIVITY_OTHER;
}

void rs64_perf_scene_read(Rs64PerfScene *out) {
    out->activity = activity();
    out->level = gMenuOverlayActive ? -1 : (int)gCurrentLevel;
}
