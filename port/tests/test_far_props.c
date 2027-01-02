#include "rs64_game_prelude.h"
#include "common.h"
#include "dat.h"
#include "game_settings.h"
#include "levels.h"
#include "npc_common.h"
#include "player.h"
#include "main/craft_npc_spawning.h"
#include "main/dat_file_loading.h"
#include "main/debris_npcs.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/matrix_frame_math.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/scene_slot_types.h"
#include "main/terrain_grid_raster.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "mission_overlay/object_context_pool.h"

#include "../src/draw_distance.h"
#include "../src/far_props.h"
#include "../src/settings.h"

#include "rs64_test.h"

#define LOW_CAMERA_REACH 29.1f
#define N64_FAR 38.0f
#define PARTS 4
#define GRID 60
#define NODES 400
#define ITEM_WORDS 0x40
#define ITEM_Z 50.0f
#define FAR_AWAY -1000.0f
#define LEAVE_FRAMES 30
#define CROWD_START 5.2f
#define CROWD_STEP 0.2f

RS64_ZERO_STUB(clearPendingAndDestroyChildNpc);
RS64_ZERO_STUB(destroyObjectOwnedNpcSlot);
RS64_ZERO_STUB(initActorGun);
RS64_ZERO_STUB(initActorTargeting);
RS64_ZERO_STUB(setObjectDetailLevel);
RS64_ZERO_STUB(updateActorTargetSelection);
RS64_ZERO_STUB(resetMeshFrameStamp);

struct SceneViewSlot gSceneViewSlots[1];
struct GameSettings gGameSettings;
struct player_struct gPlayers[1];
u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
u8 gCinematicActive;
s32 gCutsceneFrame;
enum Level gCurrentLevel;
u32 gMissionFlags;
u32 gMissionMode;
u32 gFrameCounter;
u32 gScreenWidth = 0x200;
u32 gScreenHeight = 0x154;
s32 gDisplayFullHeight = 0x180;
f32 gViewAspectScale = 5.0f / 3.0f;
u8 gVideoFlags[16];
s32 gMissionDifficulty;
u16 gMeshInstanceIdFreeTop;
u8 gMeshInstanceIdFreeList[0x80];
u16 gNpcCategoryHeads[0x20];
u8 gTurretFireEnabled[8];
s32 gObjectiveCounts[0x80];
u8 gObjectiveBooleans[0x80];
u16 gDoublyLinkedNodePool12FreeHead;
struct hmp_related_linked_list *gDoublyLinkedNodePool12;
extern struct hobObjectListItem hobObjectListItems[];
extern u16 hobObjectHashMap[25];
extern u16 numHobObjectsLoaded;
extern u16 gVisibilityBucketEvenCount;
extern u16 gVisibilityBucketOddCount;
extern u8 gMeshInstancePoolFreeCount;
extern s32 gNpcNextOpenSlot;

static const char *const model_names[] = {"prop",       "prop_dst",   "i_gtu_hi", "i_gtu_hi_dst", "i_mtu_hi",  "megaturret",
                                          "megaturdst", "r_tur_hi",   "r_tur_dst", "b_ttu_hi",     "b_ttu_dst", "b_lrsp",
                                          "r_pow",      "bld_a_dst",  "bld_b_dst", "bld_c_dst",    "fueltnk_dst",
                                          "tie_fighter", "tie_inter", "tie_bomber", "tie_d",       "probe_droid", "reb_transport",
                                          "cargo_v01",  "r_combat",   "raptor",    "assault_boat", "waveskimmer", "atat",
                                          "atst",       "atpt_imp",   "tankdroid",   "gt_strun",   "gt_rprun",     "gt_civrun"};
#define MODELS (int)(sizeof(model_names) / sizeof(model_names[0]))

struct part_name {
    u8 name[9];
    u8 index;
};

static struct part_name part_names[] = {{"top_tran", 1}, {"barrel_t", 2}, {"rohr_tra", 3}, {"barrels", 3}, {"dish", 2}, {"rot_a", 1}, {"", 0}};
static struct meshdef0 bones[PARTS];
static struct {
    struct meshdef0_prelude list;
    struct meshdef0_prelude_entry more[PARTS - 1];
} skeleton;
static struct {
    struct meshdef1_prelude list;
    struct meshdef1 *more[PARTS * 2];
} detail;
static struct meshdef0_prelude one_part;
static struct meshdef1_prelude one_detail;
static struct meshdef1 source;
static struct object_entry models[MODELS];
static struct hmp_related_linked_list nodes[NODES];
static u16 heads[GRID * GRID];
static u32 items[NODES][ITEM_WORDS];
static struct CameraObject scene_camera;
static struct ActorObject actor;
static struct dat_file_header level_file;
static u32 buckets[0x100];
static int draw_step;
static int rands;
static int blocks;
static s32 actor_health;

int rs64_settings_get(Rs64Setting s) {
    return s == RS64_SET_DRAW_DISTANCE ? draw_step : 0;
}

f32 sampleTerrainHeightAtWorldXz(f32 x, f32 z, void *unused, f32 *out) {
    (void)unused;
    (void)out;
    return 2.0f + x * 0.125f + z * 0.0625f;
}

u16 rand(void) {
    rands++;
    return 0;
}

static u8 arena[0x400000] __attribute__((aligned(16)));
static u32 arena_used;

void *rs_malloc(u32 size, u16 flags) {
    void *at = arena + arena_used;

    (void)flags;
    arena_used += (size + 15) & ~15u;
    if (arena_used > sizeof(arena)) {
        __builtin_trap();
    }
    __builtin_memset(at, 0, size);
    blocks++;
    return at;
}

void rs_free(void *block) {
    blocks -= block != NULL;
}

u32 getTotalFreeHeapSize(void) {
    return 0x1000000;
}

s32 createMeshGlows(struct GlowNode *glow, struct MeshInstance *mesh) {
    (void)mesh;
    rand();
    glow->glowType = 0xFF;
    return 0;
}

static struct {
    int made;
    int released;
    int queued;
    int start[8];
    f32 blinked;
    f32 z[8];
    void *draw;
    u8 cached;
} lights;
u8 gGlowMatrixFreeCount;

s32 createMeshGlowsFrom(struct GlowNode *glow, struct MeshInstance *mesh, s32 start) {
    (void)mesh;
    if (lights.made < 8) {
        lights.start[lights.made] = start;
    }
    lights.made++;
    glow->glowType = 4;
    return 1;
}

void releaseMeshGlows(struct GlowNode *glow, void *mesh) {
    (void)mesh;
    lights.released += glow->glowType == 4;
}

void advanceMeshGlowBlink(struct GlowNode *glow, void *mesh, f32 dt) {
    (void)mesh;
    lights.blinked += glow->glowType == 4 ? dt : 0.0f;
}

void queueMeshGlowsForDraw(struct GlowNode *glow, struct UnkDatAttachOwner *mesh, struct UnkDatCamera *draw) {
    if (glow->glowType == 4 && lights.queued < 8) {
        lights.z[lights.queued++] = ((struct MeshInstance *)mesh)->meshdef0[0].mtx[3][2];
        lights.draw = draw;
        lights.cached |= gGlowMatrixFreeCount;
    }
}

s32 setNpcHealth(struct ActorObject *object, s32 *health, void *item) {
    (void)object;
    (void)item;
    actor_health = health[gMissionDifficulty];
    return actor_health;
}

s32 getNpcCurrentHealth(struct ActorObject *object) {
    (void)object;
    return actor_health;
}

s32 createAndInitObject(struct ActorObject **out, s32 extra, struct NpcContext *npc,
                        void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *), struct UnkObjectSpawnData *spawn) {
    (void)extra;
    *out = &actor;
    init(npc, NULL, spawn);
    return 1;
}

s32 initActorRenderDescriptorIfUninit(struct ActorObject *object, u8 destroyed, struct UnkActorRenderDesc *item, u8 save,
                                      struct ObjectiveCallArgs *objective) {
    (void)object;
    (void)save;
    (void)objective;
    if (!destroyed) {
        insertDatItemIntoGrid(item, (f32 *)((u8 *)item + 0x10));
    }
    return 1;
}

static void name_model(int i) {
    int single = __builtin_strcmp(model_names[i], "r_pow") == 0;
    int sum = 0;
    const char *p;
    int at;

    __builtin_memset(&models[i], 0, sizeof(models[i]));
    __builtin_strncpy(models[i].object_name, model_names[i], sizeof(models[i].object_name));
    models[i].meshdef0 = bones;
    models[i].meshdef0_prelude_offset = single ? &one_part : &skeleton.list;
    models[i].offs.hdr.meshdef1_prelude_offsets[0] = single ? &one_detail : &detail.list;
    models[i].offs.hdr.meshdef1_prelude_offsets[1] = single ? &one_detail : &detail.list;
    models[i].offs.hdr.namedEntryTables[0] = part_names;
    models[i].afloat = 0.5f;
    models[i].ashort = single;
    models[i].bshort = 1;
    models[i].afloat_list[2] = 2.0f + i * 0.1f;
    for (p = model_names[i]; *p != 0; p++) {
        sum += *p;
    }
    at = numHobObjectsLoaded;
    numHobObjectsLoaded = hobObjectListItems[at].nextIndex;
    hobObjectListItems[at].object_entry = &models[i];
    hobObjectListItems[at].nextIndex = hobObjectHashMap[sum % 25];
    hobObjectHashMap[sum % 25] = at;
}

static void build_models(void) {
    static const u32 links[PARTS] = {2 << 6, 1 << 12 | 3 << 6, 2 << 12 | 4 << 6, 3 << 12};
    int i;
    int k;

    __builtin_memset(bones, 0, sizeof(bones));
    for (i = 0; i < PARTS; i++) {
        bones[i].flags = i == 0 ? 0 : 15;
        for (k = 0; k < 3; k++) {
            bones[i].somevector0[k] = 0.25f * (i + k);
            bones[i].somevector1[k] = 1.0f + 0.125f * i;
            bones[i].somevector2[k] = 0.5f * i - 0.25f * k;
        }
        bones[i].somequat0[0] = 0.8f;
        bones[i].somequat0[2] = 0.6f;
        meshdef0_offset_convert(&bones[i], 0, 0, 0, 0);
        skeleton.list.ents[i].flags = links[i];
        skeleton.list.ents[i].meshdef0_offset = &bones[i];
        detail.list.meshdef1_offsets_mostly[i * 2] = &source;
        detail.list.meshdef1_offsets_mostly[i * 2 + 1] = NULL;
    }
    skeleton.list.meshdef0_count = PARTS;
    skeleton.list.meshdef1_count = PARTS;
    detail.list.meshdef0_count = PARTS;
    detail.list.meshdef1_count = PARTS;
    one_part.ents[0].meshdef0_offset = &bones[0];
    one_part.meshdef0_count = 1;
    one_part.meshdef1_count = 1;
    one_detail.meshdef1_offsets_mostly[0] = &source;
    one_detail.meshdef0_count = 1;
    one_detail.meshdef1_count = 1;
    initMeshObjectTables();
    for (i = 0; i < MODELS; i++) {
        name_model(i);
    }
}

static struct SceneViewCamera *view(void) {
    return &gSceneViewSlots[0].cam;
}

static void set_step(int step) {
    draw_step = step;
    rs64_mission_cells(2048);
    rs64_draw_ratio(LOW_CAMERA_REACH);
    view()->farPlane = rs64_long_far(N64_FAR);
}

static void mission(int step) {
    int i;

    rs64_far_props_end();
    arena_used = 0;
    __builtin_memset(gSceneViewSlots, 0, sizeof(gSceneViewSlots));
    __builtin_memset(gPlayers, 0, sizeof(gPlayers));
    __builtin_memset(gObjectiveBooleans, 0, sizeof(gObjectiveBooleans));
    __builtin_memset(gObjectiveCounts, 0, sizeof(gObjectiveCounts));
    __builtin_memset(items, 0, sizeof(items));
    view()->width = 0x200;
    view()->height = 0x154;
    view()->fov = 45.0f;
    view()->nearPlane = 0.1171875f;
    for (i = 0; i < 3; i++) {
        ((f32 (*)[3])&view()->mtx)[i][i] = 1.0f;
    }
    gSceneViewSlots[0].camera = &scene_camera;
    gGameSettings.expansionPakPresent = 1;
    gMissionDifficulty = 1;
    gFrameCounter = 1;
    build_models();
    initNpcSlotList();
    allocNpcContextArrays();
    for (i = 0; i < 0x20; i++) {
        gNpcCategoryHeads[i] = allocateNpcSlot(NULL);
    }
    gDoublyLinkedNodePool12 = nodes;
    for (i = 0; i < NODES; i++) {
        nodes[i].next = i + 1 < NODES ? i + 1 : 0xFFFF;
    }
    gDoublyLinkedNodePool12FreeHead = 0;
    __builtin_memset(heads, 0xFF, sizeof(heads));
    gLevelDat.cellHeads = heads;
    __builtin_memset(buckets, 0, sizeof(buckets));
    level_file.buckets = RS64_U32(buckets);
    gLevelDat.file = &level_file;
    gLevelDat.originX = -120.0f;
    gLevelDat.originZ = -120.0f;
    gLevelDat.width = GRID;
    gLevelDat.depth = GRID;
    set_step(step);
}

static u32 *add_item(int i, int type, f32 x, f32 z) {
    u32 *item = items[i];
    f32 *f = (f32 *)item;

    *(u16 *)item = type;
    f[4] = x;
    f[5] = 1.0f;
    f[6] = z;
    f[7] = 10.0f;
    f[8] = 35.0f;
    f[9] = 5.0f;
    f[10] = 1.0f;
    f[11] = type == DAT_TYPE_0_RADAR_DISH || type == DAT_TYPE_0_POWER_UP ? 1.0f : 1.5f;
    f[12] = type == DAT_TYPE_0_RADAR_DISH || type == DAT_TYPE_0_POWER_UP ? 1.0f : 1.25f;
    item[0x5C / 4] = RS64_U32(model_names[0]);
    item[0x6C / 4 + 1] = 10;
    insertDatItemIntoGrid(item, f + 4);
    return item;
}

static int drawn(const struct MeshInstance **first) {
    const struct meshdef0_inner *at = (const void *)view()->scene;
    int count = 0;

    for (; at != NULL; at = (const void *)at->next_meshdef0_pointer) {
        if (count++ == 0 && first != NULL) {
            *first = (const void *)((const u8 *)at - offsetof(struct MeshInstance, meshdef0));
        }
    }
    return count;
}

static int stand_ins(void) {
    static const f32 eye[3];

    view()->scene = NULL;
    rs64_far_props(view(), eye);
    return drawn(NULL);
}

static int whole_frame(f32 player_z, int *stood_in, const struct MeshInstance **model) {
    struct NpcRenderMsg draw = {(struct UnkRenderCtx *)view(), 0, NULL};
    f32 dt = 1.0f / 30.0f;

    gPlayers[0].inner.frame.v.pos[2] = player_z;
    gFrameCounter++;
    slotDispatcherIter(0, 3, &dt);
    updateActiveGridCellState(getPlayerPosition(0));
    *stood_in = stand_ins();
    slotDispatcherIter(0, 4, &draw);
    return drawn(model);
}

static const int still_types[] = {DAT_UNKNOWN_00,
                                  DAT_TYPE_0_52,
                                  DAT_TYPE_0_GENERIC_BUILDING,
                                  DAT_TYPE_0_IMPERIAL_TRAIN_PILLAR,
                                  DAT_TYPE_0_REBEL_TRAIN_PILLAR,
                                  DAT_TYPE_0_IMPERIAL_PLATFORM,
                                  DAT_TYPE_0_4B,
                                  DAT_TYPE_0_EXHAUST_PORT,
                                  DAT_TYPE_0_GUN_TURRET,
                                  DAT_TYPE_0_MISSLE_TURRET,
                                  DAT_TYPE_0_MEGA_TURRENT,
                                  DAT_TYPE_0_REBEL_TURRET,
                                  DAT_TYPE_0_TALORAAN_TURRET,
                                  DAT_TYPE_0_RADAR_DISH,
                                  DAT_TYPE_0_POWER_UP};
#define STILL_TYPES (int)(sizeof(still_types) / sizeof(still_types[0]))

static const int other_types[] = {DAT_TYPE_0_TIE_FIGHTER, DAT_TYPE_0_CLOUD_CAR, DAT_TYPE_0_ATAT,    DAT_TYPE_0_ATST,
                                  DAT_TYPE_0_ATPT,        DAT_TYPE_0_SHUTTLE,     DAT_TYPE_0_SHIELD,  DAT_TYPE_0_TANK_DROID,
                                  DAT_TYPE_7_11,          DAT_TYPE_7_18,          DAT_TYPE_7_19,      DAT_TYPE_0_B_SOLDIER,
                                  DAT_TYPE_0_21,          DAT_TYPE_0_POWER_GENERATOR};

TEST(still_things_get_a_stand_in_and_others_do_not) {
    int i;

    for (i = 0; i < STILL_TYPES; i++) {
        mission(RS64_DIST_FAR);
        add_item(0, still_types[i], 0.0f, ITEM_Z);
        checkf(stand_ins() == 1, "type 0x%02X waiting at %.0f is drawn", still_types[i], ITEM_Z);
    }
    for (i = 0; i < (int)(sizeof(other_types) / sizeof(other_types[0])); i++) {
        mission(RS64_DIST_FAR);
        add_item(0, other_types[i], 0.0f, ITEM_Z);
        checkf(stand_ins() == 0, "type 0x%02X is left out", other_types[i]);
    }
}

TEST(at_n64_nothing_is_drawn_or_made) {
    int before;

    mission(RS64_DIST_N64);
    add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, 30.0f);
    before = blocks;
    check(stand_ins() == 0 && blocks == before, "n64: no model and no copy");
}

TEST(the_condition_and_the_far_plane_decide) {
    u32 *item;

    mission(RS64_DIST_FAR);
    item = add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, ITEM_Z);
    item[0x60 / 4] = 5;
    check(stand_ins() == 0, "not while its condition is not met");
    gObjectiveBooleans[4] = 1;
    check(stand_ins() == 1, "from when it is");
    mission(RS64_DIST_FAR);
    add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, 70.0f);
    check(stand_ins() == 0, "far: not at 70");
    set_step(RS64_DIST_MAX);
    check(stand_ins() == 1, "max: at 70");
}

TEST(copies_go_when_the_view_is_no_longer_long) {
    int before;

    mission(RS64_DIST_FAR);
    before = blocks;
    add_item(0, DAT_TYPE_0_GUN_TURRET, 0.0f, ITEM_Z);
    stand_ins();
    check(blocks == before + 1, "one copy");
    stand_ins();
    check(blocks == before + 1, "kept, not made again");
    __builtin_memset(heads, 0xFF, sizeof(heads));
    check(stand_ins() == 0 && blocks == before, "an item that leaves the grid takes its copy along");
    add_item(1, DAT_TYPE_0_GUN_TURRET, 0.0f, ITEM_Z);
    check(stand_ins() == 1 && blocks == before + 1, "another item, another copy");
    set_step(RS64_DIST_N64);
    check(stand_ins() == 0 && blocks == before, "n64: the copy is freed");
    set_step(RS64_DIST_FAR);
    stand_ins();
    rs64_far_props_end();
    check(blocks == before, "the end of a mission frees it");
}

static void same_place(const struct MeshInstance *was, const struct MeshInstance *now, int type, int frame) {
    int parts = type == DAT_TYPE_0_POWER_UP ? 1 : PARTS;
    int i;
    int k;

    checkf(was->object_entry == now->object_entry, "type 0x%02X, frame %d: %s, not %s", type, frame, now->object_entry->object_name,
           was->object_entry->object_name);
    checkf(was->currentLod == now->currentLod, "type 0x%02X, frame %d: the same detail", type, frame);
    for (i = 0; i < parts; i++) {
        for (k = 0; k < 12; k++) {
            f32 a = was->meshdef0[i].mtx[k / 3][k % 3];
            f32 b = now->meshdef0[i].mtx[k / 3][k % 3];

            checkf(a - b < 0.001f && b - a < 0.001f, "type 0x%02X, frame %d: part %d moves from %f to %f", type, frame, i, a, b);
        }
    }
}

static struct {
    struct MeshInstance mesh;
    struct meshdef0_inner more[PARTS];
} first_model;

static void crosses(int type, int health, int wreck) {
    const struct MeshInstance *model = NULL;
    u32 *item;
    int stood_in;
    int real = 0;
    int back = 0;
    int i;

    mission(RS64_DIST_FAR);
    item = add_item(0, type, 0.0f, ITEM_Z);
    if (type == DAT_TYPE_0_GENERIC_BUILDING || type == DAT_TYPE_0_GUN_TURRET || health <= 0) {
        item[0x6C / 4 + 1] = health;
        item[0x90 / 4] = wreck;
    }
    checkf(whole_frame(0.0f, &stood_in, &model) == 1 && stood_in == 1, "type 0x%02X: the stand-in is drawn first", type);
    if (model == NULL) {
        return;
    }
    __builtin_memcpy(&first_model, model, offsetof(struct MeshInstance, meshdef0) + PARTS * sizeof(struct meshdef0_inner));
    for (i = 0; i < LEAVE_FRAMES; i++) {
        checkf(whole_frame(i == 0 ? 20.0f : 0.0f, &stood_in, &model) == 1, "type 0x%02X, frame %d: exactly one model", type, i);
        same_place(&first_model.mesh, model, type, i);
        real += !stood_in;
        back += stood_in;
    }
    checkf(real > 0 && back > 0, "type 0x%02X: real for %d frames, a stand-in for %d", type, real, back);
}

TEST(a_stand_in_and_the_real_thing_change_places_unseen) {
    int i;

    for (i = 0; i < STILL_TYPES; i++) {
        crosses(still_types[i], 10, 0);
    }
}

TEST(wrecks_come_back_as_wrecks) {
    int wreck;
    int i;

    for (wreck = 0; wreck <= 4; wreck++) {
        crosses(DAT_TYPE_0_GENERIC_BUILDING, 0, wreck);
    }
    for (i = 0; i < STILL_TYPES; i++) {
        if (still_types[i] == DAT_TYPE_0_GUN_TURRET || still_types[i] == DAT_TYPE_0_MISSLE_TURRET || still_types[i] == DAT_TYPE_0_MEGA_TURRENT ||
            still_types[i] == DAT_TYPE_0_REBEL_TURRET || still_types[i] == DAT_TYPE_0_TALORAAN_TURRET) {
            crosses(still_types[i], 0, 0);
        }
    }
}

TEST(a_building_that_leaves_no_wreck_is_not_drawn) {
    u32 *item;

    mission(RS64_DIST_FAR);
    item = add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, ITEM_Z);
    item[0x6C / 4 + 1] = 0;
    item[0x90 / 4] = 5;
    check(stand_ins() == 0, "nothing stands there");
}

TEST(a_stand_in_changes_nothing_the_game_reads) {
    static u32 items_before[NODES][ITEM_WORDS];
    static struct hmp_related_linked_list nodes_before[NODES];
    int slots;
    int pooled;
    int before;
    int i;

    mission(RS64_DIST_MAX);
    for (i = 0; i < STILL_TYPES; i++) {
        add_item(i, still_types[i], i * 2.0f - 14.0f, ITEM_Z);
    }
    __builtin_memcpy(items_before, items, sizeof(items));
    __builtin_memcpy(nodes_before, nodes, sizeof(nodes));
    slots = gNpcNextOpenSlot;
    pooled = gMeshInstancePoolFreeCount;
    rands = 0;
    before = blocks;
    check(stand_ins() == STILL_TYPES, "all are drawn");
    checkf(blocks == before + STILL_TYPES, "%d copies from the heap, not the game's pool", blocks - before);
    check(rands == 0, "no random number is drawn");
    check(gNpcNextOpenSlot == slots, "no object is made");
    check(gMeshInstancePoolFreeCount == pooled, "the game's model pool is left alone");
    check(gVisibilityBucketEvenCount == 0 && gVisibilityBucketOddCount == 0, "so are the odd and even frames");
    check(__builtin_memcmp(items_before, items, sizeof(items)) == 0, "the items are unchanged");
    check(__builtin_memcmp(nodes_before, nodes, sizeof(nodes)) == 0, "so is the grid");
}

TEST(a_stand_in_blinks_its_lights_where_it_stands) {
    int draw;

    mission(RS64_DIST_MAX);
    add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, ITEM_Z);
    add_item(1, DAT_TYPE_0_GENERIC_BUILDING, 3.0f, ITEM_Z + 4.0f);
    __builtin_memset(&lights, 0, sizeof(lights));
    gGlowMatrixFreeCount = 9;
    rands = 0;
    check(stand_ins() == 2, "both are drawn");
    rs64_far_lights(&draw, 0.25f);
    checkf(lights.made == 2 && lights.queued == 2 && lights.draw == &draw, "%d made, %d drawn", lights.made, lights.queued);
    check(lights.z[0] + lights.z[1] == ITEM_Z * 2.0f + 4.0f, "where the stand-ins are");
    check(lights.blinked == 0.5f, "each blinks by the frame's time");
    check(lights.start[0] != lights.start[1], "they do not blink together");
    check(lights.start[0] >= 0 && lights.start[0] < 0x800 && lights.start[1] >= 0 && lights.start[1] < 0x800, "they start where the game's may");
    check(lights.cached == 0 && gGlowMatrixFreeCount == 9, "the game's glow matrices are left alone");
    check(rands == 0, "no random number is drawn");
    stand_ins();
    check(lights.made == 2, "the lights stay with their stand-in");
    draw_step = RS64_DIST_N64;
    rs64_draw_ratio(LOW_CAMERA_REACH);
    lights.queued = 0;
    stand_ins();
    rs64_far_lights(&draw, 0.25f);
    check(lights.released == 2 && lights.queued == 0, "at n64 they are gone");
    gGlowMatrixFreeCount = 0;
}

TEST(a_crowd_keeps_to_its_share_of_the_tables) {
    const struct meshdef0_inner *at;
    int i;

    mission(RS64_DIST_MAX);
    for (i = 0; i < 300; i++) {
        add_item(i, DAT_UNKNOWN_00, 0.0f, CROWD_START + i * CROWD_STEP);
    }
    checkf(stand_ins() == 256 / PARTS, "%d stand-ins of %d parts", drawn(NULL), PARTS);
    for (at = (const void *)view()->scene; at != NULL; at = (const void *)at->next_meshdef0_pointer) {
        checkf(at->mtx[3][2] < CROWD_START + (256 / PARTS) * CROWD_STEP - CROWD_STEP * 0.5f, "the nearest are kept, not the one at %f", at->mtx[3][2]);
    }
}

TEST(the_most_open_prop_of_a_name_is_found) {
    float place[4][3];

    mission(RS64_DIST_MAX);
    add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, 40.0f);
    add_item(1, DAT_TYPE_0_GENERIC_BUILDING, 1.0f, 40.0f);
    add_item(2, DAT_TYPE_0_GENERIC_BUILDING, 9.0f, 30.0f);
    add_item(3, DAT_TYPE_0_GUN_TURRET, 1.0f, 41.0f);
    check(rs64_far_props_place("prop", place), "found");
    check(place[3][0] == 9.0f && place[3][2] == 30.0f, "the one with the most room around it");
    check(rs64_far_props_place("i_gtu_hi", place) && place[3][2] == 41.0f, "a turret by its model's name");
    check(!rs64_far_props_place("nothing", place), "an unknown name is not found");
}

TEST(a_wreck_is_shown_by_destroying_a_building_that_leaves_it) {
    float place[4][3];
    u32 *other;
    u32 *flat;
    u32 *item;
    int i;

    mission(RS64_DIST_FAR);
    other = add_item(0, DAT_TYPE_0_GENERIC_BUILDING, 0.0f, 40.0f);
    other[0x90 / 4] = 1;
    flat = add_item(1, DAT_TYPE_0_GENERIC_BUILDING, 9.0f, 30.0f);
    flat[0x90 / 4] = 2;
    item = add_item(2, DAT_TYPE_0_GENERIC_BUILDING, 1.0f, 41.0f);
    item[0x90 / 4] = 2;
    for (i = 0; i < 3; i++) {
        ((f32 *)flat)[0x94 / 4 + i] = 0.01f;
        ((f32 *)item)[0x94 / 4 + i] = 4.0f;
    }
    check(rs64_far_props_place("bld_b_dst", place) && place[3][0] == 1.0f, "the one that leaves a wreck big enough to see");
    check((s32)item[0x6C / 4 + 1] == 0, "it is destroyed");
    check(other[0x6C / 4 + 1] == 10 && flat[0x6C / 4 + 1] == 10, "the others still stand");
    check(!rs64_far_props_place("fueltnk_dst", place), "no building leaves that wreck");
}

static const struct {
    int type;
    const char *model;
    int walks;
} vehicles[] = {{DAT_TYPE_0_TIE_FIGHTER, "tie_fighter", 0},     {DAT_TYPE_0_TIE_INTERCEPTOR, "tie_inter", 0},
                {DAT_TYPE_0_TIE_BOMBER, "tie_bomber", 0},       {DAT_TYPE_0_TIE_D, "tie_d", 0},
                {DAT_TYPE_0_PROBE_DROID, "probe_droid", 0},     {DAT_TYPE_0_REBEL_TRANSPORT, "reb_transport", 0},
                {DAT_TYPE_0_CARGO_01, "cargo_v01", 0},          {DAT_TYPE_0_REBEL_COMBAT, "r_combat", 0},
                {DAT_TYPE_0_HEAVY_RAPTOR_SHUTTLE, "raptor", 0}, {DAT_TYPE_0_21, "prop", 0},
                {DAT_TYPE_0_ASSAULT_BOAT, "assault_boat", 1},   {DAT_TYPE_0_WAVE_SKIMMER, "waveskimmer", 1},
                {DAT_TYPE_0_ATAT, "atat", 1},                   {DAT_TYPE_0_ATST, "atst", 1},
                {DAT_TYPE_0_ATPT, "atpt_imp", 1},               {DAT_TYPE_0_TANK_DROID, "tankdroid", 1}};
#define VEHICLES (int)(sizeof(vehicles) / sizeof(vehicles[0]))
#define PATH_WORD 0x38

static u32 *add_vehicle(int type, const char *path) {
    u32 *item = add_item(0, type, 0.0f, ITEM_Z);

    __builtin_strcpy((char *)&item[PATH_WORD], path);
    item[0x8C / 4] = PATH_WORD * 4;
    return item;
}

static const f32 *shown_root(void) {
    const struct MeshInstance *mesh = NULL;

    return drawn(&mesh) > 0 ? (const f32 *)mesh->meshdef0[0].mtx : NULL;
}

static const char *shown_model(void) {
    const struct MeshInstance *mesh = NULL;

    return drawn(&mesh) > 0 ? (const char *)mesh->object_entry->object_name : "nothing";
}

TEST(a_parked_vehicle_is_drawn_where_it_will_stand) {
    int i;

    for (i = 0; i < VEHICLES; i++) {
        const f32 *root;

        mission(RS64_DIST_FAR);
        add_vehicle(vehicles[i].type, "-");
        checkf(stand_ins() == 1, "%s waits", vehicles[i].model);
        checkf(__builtin_strncmp(shown_model(), vehicles[i].model, 16) == 0, "%s is shown, want %s", shown_model(), vehicles[i].model);
        root = shown_root();
        checkf(root != NULL && root[9] == 0.0f && root[10] == 1.0f && root[11] == ITEM_Z, "%s stands at its place", vehicles[i].model);
    }
}

TEST(a_waiting_probe_droid_is_as_big_as_the_real_one) {
    const f32 *root;
    u32 *item;
    f32 size;

    mission(RS64_DIST_MAX);
    item = add_vehicle(DAT_TYPE_0_PROBE_DROID, "-");
    ((f32 *)item)[0x28 / 4] = ((f32 *)item)[0x2C / 4] = ((f32 *)item)[0x30 / 4] = 0.014f;
    check(stand_ins() == 1, "the droid waits");
    root = shown_root();
    size = root == NULL ? 0.0f : sqrtfAsm(root[0] * root[0] + root[3] * root[3] + root[6] * root[6]);
    checkf(size > 0.0339f && size < 0.0341f, "the droid is %f big, not 0.034", size);
}

TEST(a_destroyed_vehicle_gets_no_stand_in) {
    mission(RS64_DIST_FAR);
    add_vehicle(DAT_TYPE_0_TIE_FIGHTER, "-")[0x6C / 4 + 1] = 0;
    check(stand_ins() == 0, "a TIE with no health is left out");
}

static u32 route[0x10];
static struct {
    f32 points[8][3];
    f32 keys[8];
} route_line;
static struct data_hashmap_bucket route_entry[2];

static void lay_route(const char *name) {
    u32 hash = 0xFFFF;
    const char *c;
    int i;

    for (c = name; *c != 0; c++) {
        hash = (u8)*c + (u16)hash * 33;
    }
    for (i = 0; i < 8; i++) {
        route_line.points[i][0] = (i - 1) * 4.0f;
        route_line.points[i][1] = 1.0f;
        route_line.points[i][2] = 0.0f;
        route_line.keys[i] = i * 0.2f;
    }
    route[0x1C / 4] = 8;
    route[0x20 / 4] = RS64_U32(route_line.points);
    ((f32 *)route)[0x10 / 4] = 3.0f;
    ((f32 *)route)[0x14 / 4] = 0.0f;
    ((f32 *)route)[0x18 / 4] = ITEM_Z - 2.0f;
    ((f32 *)route)[0x24 / 4] = 40.0f;
    route_entry[0].dat_entry = RS64_U32(route);
    route_entry[0].entry_name = RS64_U32(name);
    route_entry[1].dat_entry = 0xFFFFFFFF;
    buckets[hash & 0xFF] = RS64_U32(route_entry);
}

TEST(a_walker_waits_on_the_ground_at_the_start_of_its_path) {
    static const char name[] = "walk";
    int i;

    for (i = 0; i < VEHICLES; i++) {
        u32 *item;
        const f32 *root;

        if (vehicles[i].type == DAT_TYPE_0_PROBE_DROID) {
            continue;
        }
        mission(RS64_DIST_FAR);
        lay_route(name);
        item = add_vehicle(vehicles[i].type, name);
        checkf(stand_ins() == vehicles[i].walks, "%s on a path", vehicles[i].model);
        root = shown_root();
        if (!vehicles[i].walks || root == NULL) {
            continue;
        }
        checkf(root[9] > 2.5f && root[9] < 4.0f, "%s starts at x %g, want about 3", vehicles[i].model, root[9]);
        checkf(root[11] == ITEM_Z - 2.0f, "%s starts at z %g, want %g", vehicles[i].model, root[11], ITEM_Z - 2.0f);
        checkf(root[10] == sampleTerrainHeightAtWorldXz(root[9], root[11], NULL, NULL), "%s stands on the ground", vehicles[i].model);
        checkf(root[2] > 0.0f && __builtin_fabsf(root[8]) < 0.001f * root[2], "%s faces along its path", vehicles[i].model);
        ((f32 *)item)[0x94 / 4] = 1.0f;
        checkf(stand_ins() == 0, "%s beside its path is left out", vehicles[i].model);
    }
}

static const struct {
    int type;
    const char *model;
} people[] = {{DAT_TYPE_0_IMPERIAL_TROOPER, "gt_strun"}, {DAT_TYPE_0_REBEL_PILOT, "gt_rprun"}, {DAT_TYPE_0_CIVILIAN, "gt_civrun"}};
#define KINDS_OF_PEOPLE (int)(sizeof(people) / sizeof(people[0]))
#define ON_PATH 3
#define IN_BOX 6
#define IN_CIRCLE 7

static void lay_place(const char *name, int kind) {
    lay_route(name);
    ((u8 *)route)[2] = kind;
}

static f32 ground_under(const f32 *root) {
    return sampleTerrainHeightAtWorldXz(root[9], root[11], NULL, NULL);
}

TEST(a_person_waits_on_the_ground_at_their_own_spot) {
    static const int places[] = {IN_BOX, IN_CIRCLE};
    static const char name[] = "yard";
    int i;
    int k;

    for (i = 0; i < KINDS_OF_PEOPLE; i++) {
        for (k = 0; k < 2; k++) {
            const f32 *root;
            u32 *item;

            mission(RS64_DIST_FAR);
            lay_place(name, places[k]);
            item = add_vehicle(people[i].type, name);
            ((f32 *)item)[5] = 7.0f;
            checkf(stand_ins() == 1, "%s waits in an area", people[i].model);
            checkf(__builtin_strncmp(shown_model(), people[i].model, 16) == 0, "%s is shown, want %s", shown_model(), people[i].model);
            root = shown_root();
            checkf(root != NULL && root[9] == 0.0f && root[11] == ITEM_Z, "%s stands at their own spot", people[i].model);
            checkf(root != NULL && root[10] == ground_under(root), "%s stands on the ground", people[i].model);
        }
    }
}

TEST(a_person_who_stays_put_waits_at_the_height_of_the_item) {
    const f32 *root;

    mission(RS64_DIST_FAR);
    add_vehicle(DAT_TYPE_0_CIVILIAN, "-");
    check(stand_ins() == 1, "someone who goes nowhere is drawn");
    root = shown_root();
    check(root != NULL && root[9] == 0.0f && root[10] == 1.0f && root[11] == ITEM_Z, "where the level puts them");
}

TEST(a_person_on_a_path_waits_at_its_start) {
    static const char name[] = "walk";
    const f32 *root;
    u32 *item;

    mission(RS64_DIST_FAR);
    lay_place(name, ON_PATH);
    item = add_vehicle(DAT_TYPE_0_CIVILIAN, name);
    check(stand_ins() == 1, "someone on a path is drawn");
    root = shown_root();
    check(root != NULL && root[9] > 2.5f && root[9] < 4.0f && root[11] == ITEM_Z - 2.0f, "at the start of the path");
    check(root != NULL && root[10] == ground_under(root), "on the ground");
    ((f32 *)item)[0x94 / 4] = 1.0f;
    check(stand_ins() == 0, "someone beside their path is left out");
}

TEST(a_person_is_as_big_and_turned_as_the_real_one) {
    static const char name[] = "yard";
    const f32 *root;
    f32 want[4][3];
    Mat4x3 frame;
    int i;

    mission(RS64_DIST_FAR);
    lay_place(name, IN_BOX);
    add_vehicle(DAT_TYPE_0_IMPERIAL_TROOPER, name);
    stand_ins();
    root = shown_root();
    setFrameFromEulerAngles(frame, 10.0f, 35.0f, 5.0f);
    frame[0][0] = 0.0f;
    frame[0][1] = root != NULL ? root[10] : 0.0f;
    frame[0][2] = ITEM_Z;
    buildMat34FromFrame(want, frame, 2.0f);
    check(root != NULL, "the trooper is drawn");
    for (i = 0; root != NULL && i < 12; i++) {
        checkf(__builtin_fabsf(root[i] - want[i / 3][i % 3]) < 0.001f, "number %d is %f, want %f", i, root[i], want[i / 3][i % 3]);
    }
}

TEST(people_who_are_dead_lost_or_early_are_left_out) {
    static const char name[] = "yard";
    u32 *item;

    mission(RS64_DIST_FAR);
    lay_place(name, IN_BOX);
    item = add_vehicle(DAT_TYPE_0_IMPERIAL_TROOPER, name);
    item[0x60 / 4] = 5;
    check(stand_ins() == 0, "not before their condition is met");
    gObjectiveBooleans[4] = 1;
    check(stand_ins() == 1, "from when it is");
    item[0x6C / 4 + 1] = 0;
    check(stand_ins() == 0, "not without health");
    mission(RS64_DIST_FAR);
    add_vehicle(DAT_TYPE_0_IMPERIAL_TROOPER, "nowhere");
    check(stand_ins() == 0, "not when the level has no such place");
    mission(RS64_DIST_N64);
    lay_place(name, IN_BOX);
    add_vehicle(DAT_TYPE_0_IMPERIAL_TROOPER, name);
    check(stand_ins() == 0, "n64: nobody");
}
