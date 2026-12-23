#include <stdint.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "mission_overlay/object_context_pool.h"
#include "player.h"

#include "../src/debug/mission_state.h"
#include "../src/mission_hooks.h"

#include "rs64_test.h"

struct NpcSlotLink *gNpcSlotList;
u32 rngSeed;
struct player_struct gPlayers[1];
void (*rs64_mission_step_hook)(int frame);

static struct NpcSlotLink slots[0x800];
static struct NpcContext npcs[2];
static struct MeshInstance mesh;
static struct ActorObject actor;
static float place[2][3];

static struct Rs64MissionState scene(void) {
    int i;

    memset(slots, 0, sizeof(slots));
    memset(npcs, 0, sizeof(npcs));
    memset(&mesh, 0, sizeof(mesh));
    memset(&actor, 0, sizeof(actor));
    memset(place, 0, sizeof(place));
    memset(gPlayers, 0, sizeof(gPlayers));
    rngSeed = 7;
    gNpcSlotList = slots;
    for (i = 0; i < 2; i++) {
        npcs[i].slot = 5 + i;
        npcs[i].frame = (void *)place[i];
        slots[5 + i].npc = &npcs[i];
        slots[100 + i].npc = &npcs[i];
    }
    npcs[0].mesh = (u32)(uintptr_t)&mesh;
    npcs[0].object = (u32)(uintptr_t)&actor;
    actor.status.b.hasSpawnData = 1;
    actor.health = 10;
    return rs64_mission_state_read();
}

TEST(each_live_object_counts_once) {
    struct Rs64MissionState now = scene();

    checkf(now.objects == 2 && now.seed == 7, "%d objects, seed %u", now.objects, now.seed);
    slots[6].npc = NULL;
    check(rs64_mission_state_read().objects == 1, "a freed slot is not counted");
}

TEST(the_same_scene_gives_the_same_hashes) {
    struct Rs64MissionState a = scene();
    struct Rs64MissionState b = scene();

    check(a.state == b.state && a.mesh == b.mesh, "the hashes repeat");
}

static void changes(struct Rs64MissionState was, int state, int in_mesh, const char *what) {
    struct Rs64MissionState now = rs64_mission_state_read();

    checkf((now.state != was.state) == state, "%s: state hash", what);
    checkf((now.mesh != was.mesh) == in_mesh, "%s: mesh hash", what);
}

TEST(a_change_shows_in_its_own_hash) {
    struct Rs64MissionState was = scene();

    place[1][2] = 0.001f;
    changes(was, 1, 0, "a small move");
    was = scene();
    actor.health--;
    changes(was, 1, 0, "one point of damage");
    was = scene();
    gPlayers[0].inner.currentHealth = 3;
    changes(was, 1, 0, "the player's health");
    was = scene();
    npcs[1].flags = 1;
    changes(was, 1, 0, "a flag");
    was = scene();
    mesh.meshdef0[0].mtx[1][1] = 0.02f;
    changes(was, 0, 1, "a bigger mesh");
}

TEST(an_actor_without_its_own_health_is_skipped) {
    struct Rs64MissionState was;

    scene();
    actor.status.b.hasSpawnData = 0;
    was = rs64_mission_state_read();
    actor.health = 0x10;
    changes(was, 0, 0, "a table address");
}
