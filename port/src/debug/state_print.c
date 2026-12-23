#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "rs64_game_prelude.h"
#include "dat.h"
#include "level_objectives.h"
#include "main/craft_npc_spawning.h"
#include "main/dat_file_loading.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/terrain_grid_raster.h"
#include "mission_overlay/mission_flow.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_state.h"
#include "mission_stats.h"
#include "player.h"
#include "../input/script.h"
#include "../mission_hooks.h"
#include "state_print.h"

#define NPC_POOL 0xC0
#define HASH_START 2166136261u
#define HASH_STEP 16777619u
#define ITEM_HEALTH 0x6C
#define ITEM_PLACE 0x10
#define ITEM_PLACE_SIZE 0x24
#define ITEM_HEALTH_SIZE 0x10
#define NO_NODE 0xFFFF
#define LEVEL_ITEM 3
#define SLOW_CYCLE 5

extern struct NpcContext *gNpcContextArray;
extern struct NpcContext **gNpcContextArrayPtrs;
extern s32 gNpcNextOpenSlot;
extern u32 rngSeed;
extern s32 gMissionDifficulty;
extern OSContPad *gBoundControllerPads;
extern struct hmp_related_linked_list *gDoublyLinkedNodePool12;

static FILE *out;
static int slow_ms;

static unsigned hash(unsigned h, const void *data, size_t size) {
    const unsigned char *at = data;

    while (size-- > 0) {
        h = (h ^ *at++) * HASH_STEP;
    }
    return h;
}

static const s32 *npc_health(const struct NpcContext *npc) {
    const struct ActorObject *actor = (const struct ActorObject *)(uintptr_t)npc->object;

    if (npc->update_func == updateDestructionDebrisNpc) {
        const struct Rs64DebrisView *building = npc->ctx;

        return (const s32 *)(building->item + ITEM_HEALTH) + gMissionDifficulty;
    }
    if (actor == NULL) {
        return NULL;
    }
    if (actor->status.b.hasSpawnData) {
        return &actor->health;
    }
    return actor->health == 0 ? NULL : (const s32 *)(uintptr_t)(u32)actor->health + gMissionDifficulty;
}

static unsigned hash_npc(unsigned h, const struct NpcContext *npc) {
    const s32 *health = npc_health(npc);

    h = hash(h, &npc->slot, sizeof(npc->slot));
    h = hash(h, &npc->flags, sizeof(npc->flags));
    h = hash(h, &npc->priority, sizeof(npc->priority));
    if (npc->frame != NULL) {
        h = hash(h, npc->frame, sizeof(Vec3f));
    }
    if (health != NULL) {
        h = hash(h, health, sizeof(*health));
    }
    return h;
}

static unsigned hash_parts(unsigned h, const struct MeshInstance *mesh) {
    int count = mesh->object_entry == NULL ? 0 : mesh->object_entry->meshdef0_prelude_offset->meshdef0_count;
    int i;

    for (i = 1; i < count; i++) {
        h = hash(h, mesh->meshdef0[i].mtx, sizeof(mesh->meshdef0[i].mtx));
    }
    return h;
}

static unsigned hash_mission(unsigned h) {
    h = hash(h, &missionStats, sizeof(missionStats));
    h = hash(h, &gMissionMode, sizeof(gMissionMode));
    h = hash(h, &gMissionFlags, sizeof(gMissionFlags));
    h = hash(h, gObjectiveCounts, sizeof(gObjectiveCounts));
    h = hash(h, gObjectiveBooleans, sizeof(gObjectiveBooleans));
    h = hash(h, gObjectiveTimers, sizeof(gObjectiveTimers));
    h = hash(h, gMissionState.numLives, sizeof(gMissionState.numLives));
    h = hash(h, &gMissionState.secondaryWeapon, sizeof(gMissionState.secondaryWeapon));
    return hash(h, &gMissionState.completedObjectiveFlags, sizeof(gMissionState.completedObjectiveFlags));
}

static unsigned hash_waiting(unsigned h) {
    int cells = gLevelDat.cellHeads == NULL ? 0 : gLevelDat.width * gLevelDat.depth;
    int cell;
    u16 node;

    for (cell = 0; cell < cells; cell++) {
        for (node = gLevelDat.cellHeads[cell]; node != NO_NODE; node = gDoublyLinkedNodePool12[node].next) {
            const unsigned char *item = RS64_P32(gDoublyLinkedNodePool12[node].payload);
            const struct dat_item_header *head = (const void *)item;

            if (gDoublyLinkedNodePool12[node].kind != LEVEL_ITEM) {
                continue;
            }
            h = hash(h, &cell, sizeof(cell));
            h = hash(h, &head->subtype, sizeof(head->subtype));
            h = hash(h, &head->npcSlot, sizeof(head->npcSlot));
            h = hash(h, item + ITEM_PLACE, sizeof(Vec3f));
            if (head->item_size >= ITEM_HEALTH + ITEM_HEALTH_SIZE) {
                h = hash(h, item + ITEM_PLACE, ITEM_PLACE_SIZE);
                h = hash(h, item + ITEM_HEALTH, ITEM_HEALTH_SIZE);
            }
        }
    }
    return h;
}

struct Rs64MissionState rs64_mission_state_read(void) {
    struct Rs64MissionState now = {0, 0, 0, rngSeed, 0, HASH_START, HASH_START, HASH_START, HASH_START, HASH_START};
    unsigned char is_free[NPC_POOL] = {0};
    int i;

    if (gBoundControllerPads != NULL) {
        now.button = gBoundControllerPads[0].button;
        now.stick_x = gBoundControllerPads[0].stick_x;
        now.stick_y = gBoundControllerPads[0].stick_y;
    }
    now.mission = hash_mission(now.mission);
    now.waiting = hash_waiting(now.waiting);
    now.state = hash(now.state, &gPlayers[0].inner.currentHealth, sizeof(gPlayers[0].inner.currentHealth));
    for (i = 0; i <= gNpcNextOpenSlot; i++) {
        is_free[gNpcContextArrayPtrs[i] - gNpcContextArray] = 1;
    }
    for (i = 0; i < NPC_POOL; i++) {
        const struct NpcContext *npc = &gNpcContextArray[i];

        if (is_free[i]) {
            continue;
        }
        now.objects++;
        now.state = hash_npc(now.state, npc);
        if (npc->mesh != 0) {
            const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)npc->mesh;

            now.mesh = hash(now.mesh, &npc->slot, sizeof(npc->slot));
            now.mesh = hash(now.mesh, mesh->meshdef0[0].mtx, sizeof(mesh->meshdef0[0].mtx));
            now.parts = hash_parts(now.parts, mesh);
        }
    }
    return now;
}

static void mission_step(int frame) {
    struct Rs64MissionState now = rs64_mission_state_read();

    fprintf(out, "%d pad %04x %d %d seed %08x objects %d state %08x mesh %08x parts %08x mission %08x waiting %08x\n", frame, now.button,
            now.stick_x, now.stick_y, now.seed, now.objects, now.state, now.mesh, now.parts, now.mission,
            now.waiting);
    if (slow_ms > 0) {
        usleep((useconds_t)(slow_ms * (frame % SLOW_CYCLE)) * 1000);
    }
}

void rs64_mission_state_install(void) {
    const char *path = getenv("RS64_MISSION_STATE");
    const char *slow = getenv("RS64_MISSION_SLOW");

    if (path == NULL) {
        return;
    }
    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "rs64: RS64_MISSION_STATE cannot write %s\n", path);
        exit(1);
    }
    slow_ms = slow == NULL ? 0 : atoi(slow);
    setvbuf(out, NULL, _IOLBF, BUFSIZ);
    rs64_mission_step_hook = mission_step;
}
