#include <stdio.h>
#include <stdlib.h>

#include "rs64_game_prelude.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "mission_overlay/object_context_pool.h"
#include "player.h"
#include "../mission_hooks.h"
#include "mission_state.h"

#define NPC_SLOTS 0x800
#define HASH_START 2166136261u
#define HASH_STEP 16777619u

extern struct NpcSlotLink *gNpcSlotList;
extern u32 rngSeed;

static FILE *out;

static unsigned hash(unsigned h, const void *data, size_t size) {
    const unsigned char *at = data;

    while (size-- > 0) {
        h = (h ^ *at++) * HASH_STEP;
    }
    return h;
}

static unsigned hash_npc(unsigned h, const struct NpcContext *npc) {
    const struct ActorObject *actor = (const struct ActorObject *)(uintptr_t)npc->object;

    h = hash(h, &npc->slot, sizeof(npc->slot));
    h = hash(h, &npc->flags, sizeof(npc->flags));
    h = hash(h, &npc->priority, sizeof(npc->priority));
    if (npc->frame != NULL) {
        h = hash(h, npc->frame, sizeof(Vec3f));
    }
    if (actor != NULL && actor->status.b.hasSpawnData) {
        h = hash(h, &actor->health, sizeof(actor->health));
    }
    return h;
}

struct Rs64MissionState rs64_mission_state_read(void) {
    struct Rs64MissionState now = {rngSeed, 0, HASH_START, HASH_START};
    int slot;

    now.state = hash(now.state, &gPlayers[0].inner.currentHealth, sizeof(gPlayers[0].inner.currentHealth));
    for (slot = 0; slot < NPC_SLOTS; slot++) {
        const struct NpcContext *npc = gNpcSlotList[slot].npc;

        if (npc == NULL || npc->slot != slot) {
            continue;
        }
        now.objects++;
        now.state = hash_npc(now.state, npc);
        if (npc->mesh != 0) {
            const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)npc->mesh;

            now.mesh = hash(now.mesh, &npc->slot, sizeof(npc->slot));
            now.mesh = hash(now.mesh, mesh->meshdef0[0].mtx, sizeof(mesh->meshdef0[0].mtx));
        }
    }
    return now;
}

static void mission_step(int frame) {
    struct Rs64MissionState now = rs64_mission_state_read();

    fprintf(out, "%d seed %08x objects %d state %08x mesh %08x\n", frame, now.seed, now.objects, now.state, now.mesh);
}

void rs64_mission_state_install(void) {
    const char *path = getenv("RS64_MISSION_STATE");

    if (path == NULL) {
        return;
    }
    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "rs64: RS64_MISSION_STATE cannot write %s\n", path);
        exit(1);
    }
    setvbuf(out, NULL, _IOLBF, BUFSIZ);
    rs64_mission_step_hook = mission_step;
}
