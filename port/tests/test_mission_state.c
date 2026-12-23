#include <stdint.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "dat.h"
#include "main/dat_file_loading.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/terrain_grid_raster.h"
#include "mission_overlay/object_context_pool.h"
#include "player.h"

#include "../src/debug/state_print.h"
#include "../src/input/script.h"
#include "../src/mission_hooks.h"

#include "rs64_test.h"

#include "level_objectives.h"
#include "mission_state.h"
#include "mission_stats.h"

struct NpcContext *gNpcContextArray;
struct NpcContext **gNpcContextArrayPtrs;
s32 gNpcNextOpenSlot;
u32 rngSeed;
struct player_struct gPlayers[1];
OSContPad *gBoundControllerPads;
s32 gMissionDifficulty;
u32 gMissionMode;
u32 gMissionFlags;
s32 gObjectiveCounts[0x80];
u8 gObjectiveBooleans[0x80];
f32 gObjectiveTimers[8];
struct mission_stats missionStats;
struct MissionState gMissionState;
struct LevelDat gLevelDat;
struct hmp_related_linked_list *gDoublyLinkedNodePool12;
void (*rs64_mission_step_hook)(int frame);

static struct NpcContext npcs[0xC0];
static struct NpcContext *free_npcs[0xC0];
static struct MeshInstance mesh;
static struct ActorObject actor;
static OSContPad pads[4];
static s32 table[4];
static s32 item[0x30];
static struct Rs64DebrisView building;
static struct {
    struct MeshInstance mesh;
    struct meshdef0_inner child;
} model;
static struct object_entry entry;
static struct meshdef0_prelude prelude;

s32 updateDestructionDebrisNpc(struct NpcContext *self, u16 msg, void *arg) {
    (void)self;
    (void)msg;
    (void)arg;
    return 0;
}
static float place[2][3];

static struct Rs64MissionState scene(void) {
    int i;

    memset(npcs, 0, sizeof(npcs));
    memset(&mesh, 0, sizeof(mesh));
    memset(&actor, 0, sizeof(actor));
    memset(place, 0, sizeof(place));
    memset(gPlayers, 0, sizeof(gPlayers));
    memset(pads, 0, sizeof(pads));
    memset(table, 0, sizeof(table));
    memset(item, 0, sizeof(item));
    memset(&building, 0, sizeof(building));
    memset(&missionStats, 0, sizeof(missionStats));
    gNpcContextArray = npcs;
    gNpcContextArrayPtrs = free_npcs;
    for (i = 2; i < 0xC0; i++) {
        free_npcs[i - 2] = &npcs[i];
    }
    gNpcNextOpenSlot = 0xC0 - 3;
    gBoundControllerPads = pads;
    gMissionDifficulty = 1;
    gMissionMode = 0;
    gMissionFlags = 0;
    gObjectiveCounts[5] = 0;
    gObjectiveTimers[2] = 0.0f;
    gMissionState.numLives[0] = 3;
    rngSeed = 7;
    for (i = 0; i < 2; i++) {
        npcs[i].slot = 5 + i;
        npcs[i].frame = (void *)place[i];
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
    gNpcContextArrayPtrs[++gNpcNextOpenSlot] = &npcs[0];
    actor.status.b.hasSpawnData = 0;
    actor.health = 0x10;
    now = rs64_mission_state_read();
    checkf(now.objects == 1, "a destroyed object whose slot still points at it is not counted, %d", now.objects);
    actor.status.b.hasSpawnData = 1;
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

TEST(health_kept_in_the_level_table_shows_in_the_state_hash) {
    struct Rs64MissionState was;

    scene();
    actor.status.b.hasSpawnData = 0;
    actor.health = (s32)(uintptr_t)table;
    table[1] = 40;
    was = rs64_mission_state_read();
    table[1] = 39;
    changes(was, 1, 0, "a turret's health at this difficulty");
    was = rs64_mission_state_read();
    table[2] = 5;
    changes(was, 0, 0, "health at another difficulty");
    actor.health = 0;
    rs64_mission_state_read();
}

TEST(a_building_s_health_shows_in_the_state_hash) {
    struct Rs64MissionState was;

    scene();
    npcs[1].update_func = updateDestructionDebrisNpc;
    npcs[1].ctx = (void *)&building;
    building.item = (u8 *)item;
    item[0x6C / 4 + 1] = 200;
    was = rs64_mission_state_read();
    item[0x6C / 4 + 1] = 190;
    changes(was, 1, 0, "a building's health");
}

static void mission_changes(struct Rs64MissionState was, const char *what) {
    struct Rs64MissionState now = rs64_mission_state_read();

    checkf(now.mission != was.mission && now.state == was.state, "%s: mission hash", what);
}

TEST(mission_progress_shows_in_the_mission_hash) {
    struct Rs64MissionState was = scene();

    missionStats.shots_landed++;
    mission_changes(was, "a shot that hit");
    was = scene();
    gObjectiveCounts[5]++;
    mission_changes(was, "an objective count");
    was = scene();
    gObjectiveTimers[2] = 1.0f;
    mission_changes(was, "an objective timer");
    was = scene();
    gMissionMode = 4;
    mission_changes(was, "the mission mode");
    was = scene();
    gMissionFlags = 4;
    mission_changes(was, "the mission flags");
    was = scene();
    gMissionState.numLives[0]--;
    mission_changes(was, "a life");
}

TEST(a_turned_barrel_shows_in_the_parts_hash_only) {
    struct Rs64MissionState was;

    scene();
    memset(&model, 0, sizeof(model));
    memset(&entry, 0, sizeof(entry));
    npcs[0].mesh = (u32)(uintptr_t)&model.mesh;
    model.mesh.object_entry = &entry;
    entry.meshdef0_prelude_offset = &prelude;
    prelude.meshdef0_count = 2;
    was = rs64_mission_state_read();
    model.mesh.meshdef0[1].mtx[0][1] = 0.5f;
    changes(was, 0, 0, "a turned barrel");
    check(rs64_mission_state_read().parts != was.parts, "a turned barrel: parts hash");
}

TEST(an_item_waiting_in_the_grid_shows_in_the_waiting_hash_only) {
    static u16 heads[4] = {0xFFFF, 0xFFFF, 0, 0xFFFF};
    static struct hmp_related_linked_list node;
    static u32 waiting[0x20];
    struct Rs64MissionState was;

    scene();
    node.next = 0xFFFF;
    node.kind = 3;
    node.payload = (u32)(uintptr_t)waiting;
    waiting[2] = sizeof(waiting);
    gDoublyLinkedNodePool12 = &node;
    gLevelDat.cellHeads = heads;
    gLevelDat.width = 2;
    gLevelDat.depth = 2;
    was = rs64_mission_state_read();
    waiting[0x6C / 4 + 1] = 5;
    changes(was, 0, 0, "a waiting item's health");
    check(rs64_mission_state_read().waiting != was.waiting, "a waiting item's health: waiting hash");
    was = rs64_mission_state_read();
    waiting[0x10 / 4] = 5;
    check(rs64_mission_state_read().waiting != was.waiting, "a waiting item's place: waiting hash");
    was = rs64_mission_state_read();
    heads[2] = 0xFFFF;
    check(rs64_mission_state_read().waiting != was.waiting, "an item that leaves: waiting hash");
    gLevelDat.cellHeads = NULL;
}

TEST(the_pad_the_game_read_is_reported) {
    struct Rs64MissionState now;

    scene();
    pads[0].button = 0x8000;
    pads[0].stick_x = -60;
    pads[0].stick_y = 5;
    now = rs64_mission_state_read();
    check(now.button == 0x8000 && now.stick_x == -60 && now.stick_y == 5, "the pad is on the line");
}
