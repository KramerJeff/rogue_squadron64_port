#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "dat.h"
#include "main/dat_file_loading.h"
#include "hob.h"
#include "main/effect_objects.h"
#include "main/matrix_frame_math.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/scene_slot_types.h"
#include "main/scene_slots.h"
#include "player.h"
#include "mission_overlay/objective_tracking.h"
#include "mission_overlay/vector_angle_helpers.h"
#include "../mission_hooks.h"
#include "mission_event.h"

#define CAMERA_TARGET_NAME 0x64
#define CUTSCENE_MODE 7
#define ITEM_PLACE 0x10
#define NPC_POOL 0xC0
#define NO_SLOT 0xFFFF
#define PLAYER_LASER 1
#define SHIELD_PART "shield"

struct WdNpcSelf;
extern void *rs_malloc(u32, u16);
extern void rs_free(void *);
extern s32 npcShieldGeneratorUpdate(struct WdNpcSelf *, u16, void *);
extern u32 gMissionMode;
extern struct NpcContext *gNpcContextArray;

struct HitPlace {
    f32 pos[3];
    u8 pad0C[0x24 - 0xC];
    u32 part;
};

struct HitMessage {
    u16 source;
    u16 owner;
    u16 kind;
    u16 damage;
    struct HitPlace *place;
};

struct PartName {
    char name[9];
    u8 index;
};

static struct Rs64MissionEvent events[RS64_MISSION_EVENTS];
static int event_count;
static int done;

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

static int item_slot(const char *name) {
    const struct dat_item_header *item = getLevelDatItemByName((char *)name);

    return item == NULL ? NO_SLOT : item->npcSlot;
}

static int shield_near(const float *at) {
    int best = NO_SLOT;
    float least = 0.0f;
    int i;

    for (i = 0; i < NPC_POOL; i++) {
        const struct NpcContext *npc = &gNpcContextArray[i];
        const float *pos = npc->frame;
        float apart;

        if (npc->update_func != (npc_update)npcShieldGeneratorUpdate || pos == NULL || getNpcContextByIndex(npc->slot) != npc) {
            continue;
        }
        apart = (pos[0] - at[0]) * (pos[0] - at[0]) + (pos[2] - at[2]) * (pos[2] - at[2]);
        if (best == NO_SLOT || apart < least) {
            best = npc->slot;
            least = apart;
        }
    }
    return best;
}

static int has_part(int slot, const char *name) {
    const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)getNpcContextByIndex(slot)->mesh;
    const struct PartName *part = mesh == NULL ? NULL : mesh->object_entry->offs.hdr.namedEntryTables[0];
    const struct PartName *at;

    for (at = part; at != NULL && at->name[0] != '\0'; at++) {
        if (strncmp(at->name, name, sizeof(at->name)) == 0) {
            return 1;
        }
    }
    printf("no part %s, only", name);
    for (at = part; at != NULL && at->name[0] != '\0'; at++) {
        printf(" %s", at->name);
    }
    printf("\n");
    return 0;
}

static void hit(const struct Rs64MissionEvent *event) {
    struct HitMessage message = {NO_SLOT, NO_SLOT, PLAYER_LASER, event->value, NULL};
    struct HitPlace place;
    int slot = item_slot(event->name);
    const float *at = slot == NO_SLOT ? NULL : getNpcFrame(slot);
    char *part;

    if (at == NULL) {
        return;
    }
    if (strcmp(event->part, SHIELD_PART) == 0) {
        slot = shield_near(at);
        at = slot == NO_SLOT ? NULL : getNpcFrame(slot);
    } else if (!has_part(slot, event->part)) {
        return;
    }
    if (at == NULL) {
        return;
    }
    memset(&place, 0, sizeof(place));
    memcpy(place.pos, at, sizeof(place.pos));
    part = rs_malloc(sizeof(event->part), 0);
    memcpy(part, event->part, sizeof(event->part));
    place.part = (u32)(uintptr_t)part;
    message.place = &place;
    slotDispatcherIter(slot, 5, (void *)&message);
    rs_free(part);
}

static void place_player(const struct Rs64MissionEvent *event) {
    struct inner_player_struct *player = &gPlayers[0].inner;
    const char *item = getLevelDatItemByName((char *)event->name);
    int slot = item_slot(event->name);
    const float *at = slot == NO_SLOT ? NULL : getNpcFrame(slot);
    float x = -event->offset[0];
    float z = -event->offset[2];
    float length = sqrtf(x * x + z * z);
    float scratch[3];
    int i;

    if (item == NULL || length == 0.0f) {
        return;
    }
    if (at == NULL) {
        at = (const float *)(item + ITEM_PLACE);
    }
    for (i = 0; i < 3; i++) {
        player->frame.m[0][i] = at[i] + event->offset[i];
        player->frame.m[1][i] = i == 0 ? x / length : i == 2 ? z / length : 0.0f;
        player->frame.m[2][i] = i == 1 ? 1.0f : 0.0f;
    }
    buildMat34FromFrame((void *)&gPlayerCraftMatrices[0], player->frame.m, 1.0f);
    extractPosAndAnglesFromTransform((void *)&gPlayerCraftMatrices[0], scratch, player->flightParams);
    resetPlayerViewCamerasForCraft(0);
}

static void run(const struct Rs64MissionEvent *event) {
    switch (event->kind) {
    case RS64_EVENT_COUNT:
        setObjectiveCount(event->index, event->value);
        break;
    case RS64_EVENT_FLAG:
        setObjectiveBoolean(event->index, event->value);
        break;
    case RS64_EVENT_CAMERA:
        startCutsceneCamera(event->name);
        break;
    case RS64_EVENT_DAMAGE:
        printf("%s has %d health left\n", event->name, dealDamagetoDatItem(event->name, event->value));
        break;
    case RS64_EVENT_HIT:
        hit(event);
        break;
    case RS64_EVENT_NEAR:
        place_player(event);
        break;
    }
}

static void mission_frame(int frame) {
    int i;

    note_camera(frame);
    for (i = 0; i < event_count; i++) {
        if (!(done & 1 << i) && frame >= events[i].frame) {
            done |= 1 << i;
            run(&events[i]);
            printf("mission event at frame %d\n", frame);
        }
    }
}

void rs64_mission_event_install(void) {
    const char *text = getenv("RS64_MISSION_EVENT");

    if (text == NULL) {
        return;
    }
    event_count = rs64_mission_events_parse(events, text);
    if (event_count == 0) {
        fprintf(stderr, "rs64: RS64_MISSION_EVENT is up to %d of these, parted by ;\n"
                        "<frame>:count:<index>:<value>\n<frame>:flag:<index>:<0 or 1>\n<frame>:camera:<name>\n"
                        "<frame>:damage:<item>:<amount>\n<frame>:hit:<item>:<part or shield>:<amount>\n"
                        "<frame>:near:<item>:<x>:<y>:<z>\n", RS64_MISSION_EVENTS);
        exit(1);
    }
    rs64_mission_frame_hook = mission_frame;
}
