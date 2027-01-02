#include "rs64_game_prelude.h"
#include "common.h"
#include "dat.h"
#include "npc_common.h"
#include "main/craft_npc_spawning.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"
#include "main/debris_npcs.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/matrix_frame_math.h"
#include "main/mesh_objects.h"
#include "main/model_animation.h"
#include "main/model_projection_helpers.h"
#include "main/scene_slot_types.h"
#include "main/terrain_grid_raster.h"
#include "main/terrain_sampling.h"
#include "draw_distance.h"
#include "far_props.h"

#define PROBE_DROID_GROWTH 0.02f
#define MAX_COPIES 384
#define MAX_PARTS 256
#define MAX_TURNS 1024
#define MAX_POSED 64
#define NOT_POSED 0x7F
#define SPARE_HEAP 0x200000
#define NO_NODE 0xFFFF
#define LEVEL_ITEM 3
#define WIDEST_CORNER 1.3f
#define WIDEST_MODEL 16.0f
#define NO_WRECK 5
#define MOST_ROOM 1e9f
#define LEAST_WRECK 0.15f
#define PLACE_PATH 3
#define PLACE_BOX 6
#define PLACE_CIRCLE 7

struct LevelItem {
    u16 type;
    u8 pad02[0x10 - 0x02];
    Vec3f pos;
    Vec3f rot;
    Vec3f scale;
    u8 pad34[0x5C - 0x34];
    u32 name;
    u8 pad60[0x6C - 0x60];
    s32 health[4];
    u8 pad7C[0x90 - 0x7C];
    s32 wreck;
    Vec3f wreck_scale;
};

struct Vehicle {
    u8 pad00[0x4C];
    s32 flags;
    u8 pad50[0x8C - 0x50];
    s32 path_name;
    f32 speed;
    f32 beside;
    f32 beside_turn;
    f32 start_time;
    f32 lowered;
};

struct Route {
    u8 pad00[0x02];
    u8 kind;
    u8 pad03[0x10 - 0x03];
    Vec3f at;
    u8 pad1C[0x24 - 0x1C];
    f32 length;
};

_Static_assert(offsetof(struct LevelItem, pos) == 0x10, "the item's place at 0x10");
_Static_assert(offsetof(struct LevelItem, name) == 0x5C, "the item's model at 0x5C");
_Static_assert(offsetof(struct LevelItem, health) == 0x6C, "the item's health at 0x6C");
_Static_assert(offsetof(struct LevelItem, wreck_scale) == 0x94, "the wreck's size at 0x94");
_Static_assert(offsetof(struct Vehicle, path_name) == 0x8C, "the vehicle's path at 0x8C");
_Static_assert(offsetof(struct Vehicle, lowered) == 0xA0, "the vehicle's lowering at 0xA0");
_Static_assert(offsetof(struct Route, kind) == 0x02, "the kind of place at 0x02");
_Static_assert(offsetof(struct Route, length) == 0x24, "the route's length at 0x24");

struct Copy {
    const struct LevelItem *item;
    struct MeshInstance *mesh;
    struct GlowNode lights;
    Mat4x3 frame;
    Mat4x3 root;
    f32 size;
    f32 distance;
    int dead;
    int waiting;
};

struct Turn {
    f32 (*part)[3];
    Mat4x3 other;
};

extern struct hmp_related_linked_list *gDoublyLinkedNodePool12;
extern s32 gMissionDifficulty;
extern u8 gMeshInstancePoolFreeCount;
extern u8 gGlowMatrixFreeCount;

static struct Copy copies[MAX_COPIES];
static int copy_count;
static struct Turn turns[MAX_TURNS];
static int turn_count;
static int turns_swapped;
static int chosen[MAX_COPIES];
static int shown;

static int is_turret(const struct LevelItem *item) {
    switch (item->type) {
        case DAT_TYPE_0_GUN_TURRET:
        case DAT_TYPE_0_MISSLE_TURRET:
        case DAT_TYPE_0_MEGA_TURRENT:
        case DAT_TYPE_0_REBEL_TURRET:
        case DAT_TYPE_0_TALORAAN_TURRET:
            return 1;
        default:
            return 0;
    }
}

static int stands_still(const struct LevelItem *item) {
    switch (item->type) {
        case DAT_UNKNOWN_00:
        case DAT_TYPE_0_52:
        case DAT_TYPE_0_GENERIC_BUILDING:
        case DAT_TYPE_0_IMPERIAL_TRAIN_PILLAR:
        case DAT_TYPE_0_REBEL_TRAIN_PILLAR:
        case DAT_TYPE_0_IMPERIAL_PLATFORM:
        case DAT_TYPE_0_4B:
        case DAT_TYPE_0_EXHAUST_PORT:
        case DAT_TYPE_0_RADAR_DISH:
        case DAT_TYPE_0_POWER_UP:
            return 1;
        default:
            return is_turret(item);
    }
}

static const char *vehicle_name(const struct LevelItem *item) {
    switch (item->type) {
        case DAT_TYPE_0_TIE_FIGHTER:
            return "tie_fighter";
        case DAT_TYPE_0_TIE_INTERCEPTOR:
            return "tie_inter";
        case DAT_TYPE_0_TIE_BOMBER:
            return "tie_bomber";
        case DAT_TYPE_0_TIE_D:
            return "tie_d";
        case DAT_TYPE_0_PROBE_DROID:
            return "probe_droid";
        case DAT_TYPE_0_REBEL_TRANSPORT:
            return "reb_transport";
        case DAT_TYPE_0_CARGO_01:
            return "cargo_v01";
        case DAT_TYPE_0_REBEL_COMBAT:
            return "r_combat";
        case DAT_TYPE_0_HEAVY_RAPTOR_SHUTTLE:
            return "raptor";
        case DAT_TYPE_0_21:
            return RS64_P32(item->name);
        case DAT_TYPE_0_ASSAULT_BOAT:
            return "assault_boat";
        case DAT_TYPE_0_WAVE_SKIMMER:
            return "waveskimmer";
        case DAT_TYPE_0_ATAT:
            return "atat";
        case DAT_TYPE_0_ATST:
            return "atst";
        case DAT_TYPE_0_ATPT:
            return "atpt_imp";
        case DAT_TYPE_0_TANK_DROID:
            return "tankdroid";
        default:
            return NULL;
    }
}

static int keeps_to_the_ground(const struct LevelItem *item) {
    switch (item->type) {
        case DAT_TYPE_0_ASSAULT_BOAT:
        case DAT_TYPE_0_WAVE_SKIMMER:
        case DAT_TYPE_0_ATAT:
        case DAT_TYPE_0_ATST:
        case DAT_TYPE_0_ATPT:
        case DAT_TYPE_0_TANK_DROID:
            return 1;
        default:
            return 0;
    }
}

static char *path_name(const struct LevelItem *item) {
    return (char *)item + ((const struct Vehicle *)item)->path_name;
}

static int waits_as_a_vehicle(const struct LevelItem *item) {
    if (vehicle_name(item) == NULL || item->health[gMissionDifficulty] <= 0) {
        return 0;
    }
    if (item->type == DAT_TYPE_0_PROBE_DROID || *path_name(item) == '-') {
        return 1;
    }
    return keeps_to_the_ground(item) && ((const struct Vehicle *)item)->beside == 0.0f &&
           (item->type != DAT_TYPE_0_ATAT || ((const struct Vehicle *)item)->flags >= 0) &&
           findDatItemInTableByName(gLevelDat.file, NULL, path_name(item)) != NULL;
}

static const char *person_name(const struct LevelItem *item) {
    switch (item->type) {
        case DAT_TYPE_0_IMPERIAL_TROOPER:
            return "gt_strun";
        case DAT_TYPE_0_REBEL_PILOT:
            return "gt_rprun";
        case DAT_TYPE_0_CIVILIAN:
            return "gt_civrun";
        default:
            return NULL;
    }
}

static int waits_as_a_person(const struct LevelItem *item) {
    const struct Route *place;

    if (person_name(item) == NULL || item->health[gMissionDifficulty] <= 0) {
        return 0;
    }
    if (*path_name(item) == '-') {
        return 1;
    }
    place = findDatItemInTableByName(gLevelDat.file, NULL, path_name(item));
    return place != NULL && (place->kind == PLACE_BOX || place->kind == PLACE_CIRCLE ||
                             (place->kind == PLACE_PATH && ((const struct Vehicle *)item)->beside == 0.0f));
}

static int is_dead(const struct LevelItem *item) {
    return (item->type == DAT_TYPE_0_GENERIC_BUILDING || is_turret(item)) && item->health[gMissionDifficulty] <= 0;
}

static const char *turret_name(int type, int dead) {
    switch (type) {
        case DAT_TYPE_0_MISSLE_TURRET:
            return dead ? "i_gtu_hi_dst" : "i_mtu_hi";
        case DAT_TYPE_0_MEGA_TURRENT:
            return dead ? "megaturdst" : "megaturret";
        case DAT_TYPE_0_REBEL_TURRET:
            return dead ? "r_tur_dst" : "r_tur_hi";
        case DAT_TYPE_0_TALORAAN_TURRET:
            return dead ? "b_ttu_dst" : "b_ttu_hi";
        default:
            return dead ? "i_gtu_hi_dst" : "i_gtu_hi";
    }
}

static const char *const wreck_names[] = {"bld_a_dst", "bld_b_dst", "bld_c_dst", "fueltnk_dst"};

static const char *wreck_name(const struct LevelItem *item) {
    return item->wreck >= 1 && item->wreck <= 4 ? wreck_names[item->wreck - 1] : RS64_P32(item->name);
}

static struct MeshInstance *new_mesh(const char *name) {
    struct MeshInstance *mesh;
    u8 pooled = gMeshInstancePoolFreeCount;

    if (name == NULL || getTotalFreeHeapSize() < SPARE_HEAP) {
        return NULL;
    }
    gMeshInstancePoolFreeCount = 0;
    mesh = instantiateHobObjectByName((char *)name);
    gMeshInstancePoolFreeCount = pooled;
    return mesh;
}

static void free_mesh(struct MeshInstance *mesh) {
    mesh->currentLod = 0;
    releaseMeshInstance(mesh);
}

static void free_copy(struct Copy *copy) {
    releaseMeshGlows(&copy->lights, copy->mesh);
    free_mesh(copy->mesh);
}

static s32 blink_start(const struct LevelItem *item) {
    return (s32)(item->pos[0] * 317.0f + item->pos[2] * 911.0f) & 0x7FF;
}

static f32 largest(const f32 *v) {
    f32 most = v[0] > v[1] ? v[0] : v[1];

    return most > v[2] ? most : v[2];
}

static void turn_and_place(struct Copy *copy, const struct LevelItem *item) {
    rotateMat34X(copy->root, item->rot[0]);
    rotateMat34Y(copy->root, item->rot[1]);
    rotateMat34Z(copy->root, item->rot[2]);
    translateMat34(copy->root, item->pos[0], item->pos[1], item->pos[2]);
}

static int make_wreck(struct Copy *copy, const struct LevelItem *item) {
    struct MeshInstance *whole = item->wreck == NO_WRECK ? NULL : new_mesh(RS64_P32(item->name));
    f32 radius;
    f32 shrink;
    Vec3f scale;
    int i;

    if (whole == NULL) {
        return 0;
    }
    radius = whole->object_entry->afloat_list[2] * largest(item->scale);
    shrink = whole->object_entry->afloat;
    free_mesh(whole);
    copy->mesh = new_mesh(wreck_name(item));
    if (copy->mesh == NULL) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        scale[i] = item->wreck_scale[i] != 0.0f ? item->wreck_scale[i] * 0.25f : item->scale[i] * shrink;
    }
    copy->size = radius / copy->mesh->object_entry->afloat_list[2];
    buildScaleMat34(copy->root, scale[0], scale[1], scale[2]);
    turn_and_place(copy, item);
    return 1;
}

static const char *model_name(const struct LevelItem *item, int dead) {
    if (is_turret(item)) {
        return turret_name(item->type, dead);
    }
    if (vehicle_name(item) != NULL) {
        return vehicle_name(item);
    }
    if (person_name(item) != NULL) {
        return person_name(item);
    }
    switch (item->type) {
        case DAT_TYPE_0_RADAR_DISH:
            return "b_lrsp";
        case DAT_TYPE_0_POWER_UP:
            return "r_pow";
        default:
            return RS64_P32(item->name);
    }
}

static void stand_at_path_start(struct Copy *copy, const struct LevelItem *item) {
    const struct Vehicle *vehicle = (const struct Vehicle *)item;
    int tank = item->type == DAT_TYPE_0_TANK_DROID;
    u32 spline[3];
    Vec3f turn = {0.0f, 0.0f, 0.0f};
    Mat4x3 rot;
    struct Route *route = findDatItemInTableByName(gLevelDat.file, spline, path_name(item));
    f32 at = tank ? 0.0f : vehicle->start_time * vehicle->speed / route->length;
    int i;

    setupActorAnchorTransformType1(spline, route->at, copy->frame[0], turn, at > 1.0f ? 0.0f : at);
    buildRotationMatrixX(rot, turn[0]);
    rotateMat34Y(rot, turn[1]);
    for (i = 0; i < 3; i++) {
        copy->frame[1][i] = rot[i][2];
        copy->frame[2][i] = rot[i][1];
    }
    copy->frame[0][1] = sampleTerrainHeightAtWorldXz(copy->frame[0][0], copy->frame[0][2], NULL, NULL);
    if (item->type == DAT_TYPE_0_ASSAULT_BOAT || item->type == DAT_TYPE_0_WAVE_SKIMMER) {
        copy->frame[0][1] -= vehicle->lowered * 0.25f;
    }
}

static void place_vehicle(struct Copy *copy, const struct LevelItem *item) {
    f32 unit = 1.0f / copy->mesh->object_entry->afloat;

    switch (item->type) {
        case DAT_TYPE_0_TIE_FIGHTER:
        case DAT_TYPE_0_TIE_INTERCEPTOR:
        case DAT_TYPE_0_TIE_BOMBER:
        case DAT_TYPE_0_TIE_D:
            buildMat34FromFrameScaled3(copy->root, copy->frame, (f32 *)item->scale);
            return;
        case DAT_TYPE_0_PROBE_DROID:
            buildMat34FromFrame(copy->root, copy->frame, copy->size);
            return;
        case DAT_TYPE_0_21:
            unit = 1.0f;
            break;
        default:
            copy->size = item->scale[0] * unit;
            break;
    }
    if (*path_name(item) != '-') {
        stand_at_path_start(copy, item);
        buildMat34FromFrame(copy->root, copy->frame, copy->size);
        return;
    }
    buildScaleMat34(copy->root, unit * item->scale[0], unit * item->scale[1], unit * item->scale[2]);
    turn_and_place(copy, item);
}

static void place_person(struct Copy *copy, const struct LevelItem *item) {
    copy->size = item->scale[0] / copy->mesh->object_entry->afloat;
    if (*path_name(item) != '-') {
        const struct Route *place = findDatItemInTableByName(gLevelDat.file, NULL, path_name(item));

        if (place->kind == PLACE_PATH) {
            stand_at_path_start(copy, item);
        } else {
            copy->frame[0][1] = sampleTerrainHeightAtWorldXz(copy->frame[0][0], copy->frame[0][2], NULL, NULL);
        }
    }
    buildMat34FromFrame(copy->root, copy->frame, copy->size);
}

static int make_copy(struct Copy *copy, const struct LevelItem *item) {
    int facing_back = item->type == DAT_TYPE_0_RADAR_DISH;

    copy->item = item;
    copy->dead = is_dead(item);
    setFrameFromEulerAngles(copy->frame, item->rot[0], item->rot[1] + (facing_back ? 180.0f : 0.0f), item->rot[2]);
    __builtin_memcpy(copy->frame[0], item->pos, sizeof(copy->frame[0]));
    __builtin_memset(copy->frame[3], 0, sizeof(copy->frame[3]));
    if (item->type == DAT_TYPE_0_GENERIC_BUILDING && copy->dead) {
        return make_wreck(copy, item);
    }
    copy->mesh = new_mesh(model_name(item, copy->dead));
    if (copy->mesh == NULL) {
        return 0;
    }
    copy->size = largest(item->scale);
    if (vehicle_name(item) != NULL) {
        place_vehicle(copy, item);
        return 1;
    }
    if (person_name(item) != NULL) {
        place_person(copy, item);
        return 1;
    }
    if (is_turret(item)) {
        copy->size = item->scale[0] / copy->mesh->object_entry->afloat;
        buildScaleMat34(copy->root, item->scale[0], item->scale[1], item->scale[2]);
        turn_and_place(copy, item);
        return 1;
    }
    switch (item->type) {
        case DAT_UNKNOWN_00:
        case DAT_TYPE_0_52:
            buildRotationMatrixX(copy->root, item->rot[0]);
            rotateMat34Y(copy->root, item->rot[1]);
            rotateMat34Z(copy->root, item->rot[2]);
            applyScaleToMat3x4(copy->root, item->scale[0], item->scale[1], item->scale[2]);
            translateMat34(copy->root, item->pos[0], item->pos[1], item->pos[2]);
            break;
        case DAT_TYPE_0_RADAR_DISH:
            copy->size = item->scale[0] / copy->mesh->object_entry->afloat;
            buildMat34FromFrame(copy->root, copy->frame, copy->size);
            break;
        case DAT_TYPE_0_POWER_UP:
            buildMat34FromFrame(copy->root, copy->frame, item->scale[0]);
            break;
        default:
            buildMat34FromFrameScaled3(copy->root, copy->frame, (f32 *)item->scale);
            break;
    }
    return 1;
}

static struct Copy *copy_of(const struct LevelItem *item) {
    int i;

    for (i = 0; i < copy_count; i++) {
        if (copies[i].item == item && copies[i].dead == is_dead(item)) {
            return &copies[i];
        }
    }
    if (copy_count == MAX_COPIES || !make_copy(&copies[copy_count], item)) {
        return NULL;
    }
    createMeshGlowsFrom(&copies[copy_count].lights, copies[copy_count].mesh, blink_start(item));
    return &copies[copy_count++];
}

static void find_waiting(const f32 *eye, f32 reach) {
    int cell;
    u16 node;

    for (cell = 0; cell < gLevelDat.width * gLevelDat.depth; cell++) {
        for (node = gLevelDat.cellHeads[cell]; node != NO_NODE; node = gDoublyLinkedNodePool12[node].next) {
            const struct LevelItem *item = RS64_P32(gDoublyLinkedNodePool12[node].payload);
            struct Copy *copy;
            f32 dx;
            f32 dz;

            if (gDoublyLinkedNodePool12[node].kind != LEVEL_ITEM || !(stands_still(item) || waits_as_a_vehicle(item) || waits_as_a_person(item))) {
                continue;
            }
            dx = item->pos[0] - eye[0];
            dz = item->pos[2] - eye[2];
            if (dx * dx + dz * dz > reach * reach || !isDatItemConditionMet((u8 *)item)) {
                continue;
            }
            copy = copy_of(item);
            if (copy != NULL) {
                copy->waiting = 1;
                copy->distance = dx * dx + dz * dz;
            }
        }
    }
}

static void drop_the_rest(void) {
    int kept = 0;
    int i;

    for (i = 0; i < copy_count; i++) {
        if (copies[i].waiting) {
            copies[kept] = copies[i];
            copies[kept++].waiting = 0;
        } else {
            free_copy(&copies[i]);
        }
    }
    copy_count = kept;
}

static void sort_by_distance(void) {
    int i;
    int at;

    for (i = 1; i < copy_count; i++) {
        struct Copy copy = copies[i];

        for (at = i; at > 0 && copies[at - 1].distance > copy.distance; at--) {
            copies[at] = copies[at - 1];
        }
        copies[at] = copy;
    }
}

static int choose_nearest(void *view) {
    int nodes = 0;
    int meshes = 0;
    int count = 0;
    int i;

    for (i = 0; i < copy_count; i++) {
        const struct object_entry *entry = copies[i].mesh->object_entry;
        f32 depth;

        if (!isSphereInViewFrustum(view, NULL, copies[i].frame, entry->afloat_list[2] * copies[i].size, &depth)) {
            continue;
        }
        nodes += entry->meshdef0_prelude_offset->meshdef0_count;
        meshes += entry->meshdef0_prelude_offset->meshdef1_count;
        if (nodes > MAX_PARTS || meshes > MAX_PARTS) {
            break;
        }
        chosen[count++] = i;
    }
    return count;
}

void rs64_far_props(void *view, const float *eye) {
    int count;

    turn_count = 0;
    turns_swapped = 0;
    shown = 0;
    if (!rs64_long_view() || gLevelDat.cellHeads == NULL) {
        rs64_far_props_end();
        return;
    }
    find_waiting(eye, ((struct SceneViewCamera *)view)->farPlane * WIDEST_CORNER + WIDEST_MODEL);
    drop_the_rest();
    sort_by_distance();
    count = choose_nearest(view);
    shown = count;
    while (count-- > 0) {
        struct Copy *copy = &copies[chosen[count]];

        if (copy->item->type == DAT_TYPE_0_PROBE_DROID) {
            selectMeshLodAndSubmitForRender(view, copy->mesh, copy->frame, copy->size, PROBE_DROID_GROWTH);
            continue;
        }
        selectMeshLodAndSubmitForRender(view, copy->mesh, copy->frame, copy->size, 0.0f);
        __builtin_memcpy(copy->mesh->meshdef0[0].mtx, copy->root, sizeof(copy->root));
    }
}

void rs64_far_lights(void *draw, float dt) {
    u8 cached = gGlowMatrixFreeCount;
    int i;

    for (i = 0; i < copy_count; i++) {
        if (copies[i].lights.glowType != 0xFF) {
            advanceMeshGlowBlink(&copies[i].lights, copies[i].mesh, dt);
        }
    }
    gGlowMatrixFreeCount = 0;
    for (i = 0; i < shown; i++) {
        struct Copy *copy = &copies[chosen[i]];

        if (copy->lights.glowType != 0xFF) {
            queueMeshGlowsForDraw(&copy->lights, (struct UnkDatAttachOwner *)copy->mesh, draw);
        }
    }
    gGlowMatrixFreeCount = cached;
}

static f32 room_around(const struct LevelItem *me) {
    f32 least = MOST_ROOM;
    int cell;
    u16 node;

    for (cell = 0; cell < gLevelDat.width * gLevelDat.depth; cell++) {
        for (node = gLevelDat.cellHeads[cell]; node != NO_NODE; node = gDoublyLinkedNodePool12[node].next) {
            const struct LevelItem *item = RS64_P32(gDoublyLinkedNodePool12[node].payload);
            f32 dx;
            f32 dz;

            if (gDoublyLinkedNodePool12[node].kind != LEVEL_ITEM || item == me || !stands_still(item)) {
                continue;
            }
            dx = item->pos[0] - me->pos[0];
            dz = item->pos[2] - me->pos[2];
            least = dx * dx + dz * dz < least ? dx * dx + dz * dz : least;
        }
    }
    return least;
}

static int is_wreck_name(const char *name) {
    int i;

    for (i = 0; i < 4; i++) {
        if (__builtin_strcmp(wreck_names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int leaves_wreck(const struct LevelItem *item) {
    const f32 *size = item->wreck_scale;

    return item->type == DAT_TYPE_0_GENERIC_BUILDING && item->wreck >= 1 && item->wreck <= 4 &&
           (size[0] == 0.0f || size[0] > LEAST_WRECK) && (size[1] == 0.0f || size[1] > LEAST_WRECK) &&
           (size[2] == 0.0f || size[2] > LEAST_WRECK);
}

int rs64_far_props_place(const char *name, float place[4][3]) {
    struct LevelItem *best = NULL;
    int wreck = is_wreck_name(name);
    f32 most = -1.0f;
    int cell;
    u16 node;

    for (cell = 0; gLevelDat.cellHeads != NULL && cell < gLevelDat.width * gLevelDat.depth; cell++) {
        for (node = gLevelDat.cellHeads[cell]; node != NO_NODE; node = gDoublyLinkedNodePool12[node].next) {
            struct LevelItem *item = RS64_P32(gDoublyLinkedNodePool12[node].payload);
            const char *model;
            f32 room;

            if (gDoublyLinkedNodePool12[node].kind != LEVEL_ITEM || !stands_still(item) || is_dead(item) || !isDatItemConditionMet((u8 *)item)) {
                continue;
            }
            model = !wreck ? model_name(item, 0) : leaves_wreck(item) ? wreck_name(item) : NULL;
            if (model == NULL || __builtin_strcmp(model, name) != 0) {
                continue;
            }
            room = room_around(item);
            if (room > most) {
                most = room;
                best = item;
            }
        }
    }
    if (best == NULL) {
        return 0;
    }
    if (wreck) {
        best->health[gMissionDifficulty] = 0;
    }
    buildRotationMatrixY(place, best->rot[1]);
    __builtin_memcpy(place[3], best->pos, sizeof(best->pos));
    return 1;
}

int rs64_far_props_shown(void) {
    return shown;
}

void rs64_far_props_end(void) {
    turn_count = 0;
    turns_swapped = 0;
    shown = 0;
    while (copy_count > 0) {
        free_copy(&copies[--copy_count]);
    }
}

void rs64_far_pose(void *mesh, unsigned int slot) {
    struct MeshInstance *model = mesh;
    int parts = model->object_entry->meshdef0_prelude_offset->meshdef0_count;
    Mat4x3 kept[MAX_POSED];
    Mat4x3 untouched;
    int i;

    if (parts > MAX_POSED || parts > MAX_TURNS - turn_count) {
        return;
    }
    __builtin_memset(untouched, NOT_POSED, sizeof(untouched));
    for (i = 0; i < parts; i++) {
        __builtin_memcpy(kept[i], model->meshdef0[i].mtx, sizeof(kept[i]));
        __builtin_memcpy(model->meshdef0[i].mtx, untouched, sizeof(untouched));
    }
    applyModelAnimSlotToNodes(slot);
    for (i = 0; i < parts; i++) {
        f32 (*part)[3] = model->meshdef0[i].mtx;

        if (__builtin_memcmp(part, untouched, sizeof(untouched)) != 0) {
            turns[turn_count].part = part;
            __builtin_memcpy(turns[turn_count].other, part, sizeof(untouched));
            turn_count++;
        }
        __builtin_memcpy(part, kept[i], sizeof(kept[i]));
    }
}

static struct Turn *posed(f32 (*part)[3]) {
    int i;

    for (i = turn_count - 1; i >= 0; i--) {
        if (turns[i].part == part) {
            return &turns[i];
        }
    }
    return NULL;
}

void rs64_far_turn(void *mesh, void *part, const float *pivot, float pitch, float yaw, int yaw_at_pivot) {
    static const f32 origin[3];
    struct MeshInstance *model = mesh;
    struct meshdef0_inner *node = part;
    struct Turn *pose = posed(node->mtx);
    struct Turn *turn = pose != NULL ? pose : &turns[turn_count];
    Mat4x3 rot;

    if (pose == NULL && turn_count == MAX_TURNS) {
        return;
    }
    if (pivot == NULL) {
        pivot = origin;
    }
    if (pose == NULL) {
        turn_count++;
        turn->part = node->mtx;
        __builtin_memcpy(turn->other, model->object_entry->meshdef0_prelude_offset->ents[node - model->meshdef0].meshdef0_offset->inner.mtx,
                         sizeof(turn->other));
    }
    translateMat34(turn->other, -pivot[0], -pivot[1], -pivot[2]);
    rotateMat34X(turn->other, pitch);
    if (yaw_at_pivot) {
        rotateMat34Y(turn->other, yaw);
    }
    translateMat34(turn->other, pivot[0], pivot[1], pivot[2]);
    if (!yaw_at_pivot) {
        buildRotationMatrixY(rot, yaw);
        mat3x4Multiply(turn->other, rot, turn->other);
    }
}

void rs64_swap_far_turns(void) {
    int i;

    for (i = 0; i < turn_count; i++) {
        struct Turn *turn = &turns[turns_swapped ? turn_count - 1 - i : i];
        Mat4x3 was;

        __builtin_memcpy(was, turn->part, sizeof(was));
        __builtin_memcpy(turn->part, turn->other, sizeof(was));
        __builtin_memcpy(turn->other, was, sizeof(was));
    }
    turns_swapped = !turns_swapped;
}
