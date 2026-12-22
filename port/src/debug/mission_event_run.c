#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "rs64_game_prelude.h"
#include "dat.h"
#include "main/dat_file_loading.h"
#include "main/effect_objects.h"
#include "main/npc_slots.h"
#include "main/scene_slot_types.h"
#include "main/scene_slots.h"
#include "mission_overlay/objective_tracking.h"
#include "../mission_hooks.h"
#include "mission_event.h"

#define CAMERA_TARGET_NAME 0x64
#define CUTSCENE_MODE 7

extern u32 gMissionMode;

static struct Rs64MissionEvent event;
static int waiting;

static void note_camera(int frame) {
    const struct CameraObject *camera = gSceneViewSlots[0].camera;
    const char *item;
    const struct dat_item_header *target;
    const float *at;
    float forward[3];
    int i;

    if (gMissionMode != CUTSCENE_MODE || camera->itemName.name == NULL || camera->itemName.name == gCableCamItemName) {
        return;
    }
    item = getLevelDatItemByName(camera->itemName.name);
    if (item == NULL) {
        return;
    }
    target = getLevelDatItemByName((char *)item + *(const s32 *)(item + CAMERA_TARGET_NAME));
    if (target == NULL || target->npcSlot == 0xFFFF) {
        return;
    }
    at = getNpcFrame(target->npcSlot);
    if (at == NULL) {
        return;
    }
    for (i = 0; i < 3; i++) {
        forward[i] = camera->mtx.m[i][2];
    }
    printf("cutscene camera %s at frame %d is %.0f degrees off its target\n", camera->itemName.name, frame,
           rs64_aim_error(camera->pos.f, forward, at));
}

static void mission_frame(int frame) {
    if (!waiting || frame < event.frame) {
        note_camera(frame);
        return;
    }
    waiting = 0;
    if (event.index != 0) {
        setObjectiveCount(event.index, event.value);
    } else {
        startCutsceneCamera(event.camera);
    }
    printf("mission event at frame %d\n", frame);
}

void rs64_mission_event_install(void) {
    const char *text = getenv("RS64_MISSION_EVENT");

    if (text == NULL) {
        return;
    }
    if (!rs64_mission_event_parse(&event, text)) {
        fprintf(stderr, "rs64: RS64_MISSION_EVENT is <frame>:count:<index>:<value> or <frame>:camera:<name>\n");
        exit(1);
    }
    waiting = 1;
    rs64_mission_frame_hook = mission_frame;
}
