#include <setjmp.h>

#include "main/craft_npc_spawning.c"

#include <stdio.h>

#include "levels.h"
#include "main/object_collision.h"
#include "main/scene_slot_types.h"

#include "../src/draw_distance.h"
#include "../src/far_props.h"
#include "../src/settings.h"
#include "../src/sun.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

#define LOW_CAMERA_REACH 29.1f
#define N64_FAR 38.0f
#define DROID_GROWTH 0.02f
#define WALKER_PARTS 3

void rs64t_far_at_st_draw(struct UnkRenderCtx *camera, struct MeshInstance *mesh, f32 x, f32 z);
void rs64t_far_at_pt_draw(struct UnkRenderCtx *camera, struct MeshInstance *mesh, f32 x, f32 z);
void rs64t_far_at_at_draw(struct UnkRenderCtx *camera, struct MeshInstance *mesh, f32 x, f32 z);

struct SceneViewSlot gSceneViewSlots[1];
struct player_struct gPlayers[1];
u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
u8 gCinematicActive;
s32 gCutsceneFrame;
enum Level gCurrentLevel;
u32 gMissionFlags;
u32 gFrameCounter;
u32 gScreenWidth = 0x200;
u32 gScreenHeight = 0x154;
s32 gDisplayFullHeight = 0x180;
f32 gViewAspectScale = 5.0f / 3.0f;
u8 gVideoFlags[16];
u16 gMeshInstanceIdFreeTop;
u8 gMeshInstanceIdFreeList[0x80];
u8 D_main_bss_80139C90[0x800];

static struct CameraObject scene_camera;
static jmp_buf posing;
static int stop_at_ray;
static int hidden;
static int rays;
static int rands;
static int draw_step;

int rs64_settings_get(Rs64Setting s) {
    return s == RS64_SET_DRAW_DISTANCE ? draw_step : 0;
}

u8 gGlowMatrixFreeCount;
RS64_ZERO_STUB(createMeshGlowsFrom);
RS64_ZERO_STUB(releaseMeshGlows);
RS64_ZERO_STUB(advanceMeshGlowBlink);
RS64_ZERO_STUB(queueMeshGlowsForDraw);

u16 rand(void) {
    rands++;
    return 0;
}

s32 raycastTerrain(f32 *pos, f32 *dir, void *ignored, f32 *out) {
    (void)pos;
    (void)dir;
    (void)ignored;
    (void)out;
    rays++;
    if (stop_at_ray) {
        longjmp(posing, 1);
    }
    return hidden;
}

struct meshdef0 rs64t_far_parts[WALKER_PARTS];
int rs64t_far_slot;

static struct MeshInstance *stepping;
static f32 stride;

void applyModelAnimSlotToNodes(u32 slot) {
    int i;

    if (slot == 0 || stepping == NULL) {
        return;
    }
    for (i = 1; i < WALKER_PARTS; i++) {
        setMat34Identity(stepping->meshdef0[i].mtx);
        stepping->meshdef0[i].mtx[3][1] = stride * i;
    }
}

static struct meshdef0_prelude *walker_parts(void) {
    static struct {
        struct meshdef0_prelude list;
        struct meshdef0_prelude_entry more[WALKER_PARTS - 1];
    } parts;
    int i;
    int k;

    for (i = 0; i < WALKER_PARTS; i++) {
        rs64t_far_parts[i].flags = 1;
        for (k = 0; k < 3; k++) {
            rs64t_far_parts[i].somevector0[k] = 1.0f + 0.5f * i + 0.25f * k;
        }
        meshdef0_offset_convert(&rs64t_far_parts[i], 0, 0, 0, 0);
        parts.list.ents[i].meshdef0_offset = &rs64t_far_parts[i];
    }
    parts.list.meshdef0_count = WALKER_PARTS;
    parts.list.meshdef1_count = WALKER_PARTS;
    return &parts.list;
}

static struct SceneViewCamera *look(int step) {
    struct SceneViewCamera *cam = &gSceneViewSlots[0].cam;
    int i;

    __builtin_memset(cam, 0, sizeof(*cam));
    cam->width = 0x200;
    cam->height = 0x154;
    cam->fov = 45.0f;
    cam->nearPlane = 0.1171875f;
    for (i = 0; i < 3; i++) {
        ((f32 (*)[3])&cam->mtx)[i][i] = 1.0f;
    }
    gSceneViewSlots[0].camera = &scene_camera;
    gMeshInstanceIdFreeTop = 0xFFFF;
    draw_step = step;
    rs64_mission_cells(2048);
    rs64_draw_ratio(LOW_CAMERA_REACH);
    cam->farPlane = rs64_long_far(N64_FAR);
    return cam;
}

static int shadow_rands(int step, f32 z) {
    static struct CraftShadow shadow;
    struct CraftNode *list = NULL;

    __builtin_memset(&shadow, 0, sizeof(shadow));
    shadow.node.mtx[3][2] = z;
    gFrameCounter++;
    rands = 0;
    updateCraftShadow(&list, look(step), NULL, &shadow);
    return rands;
}

TEST(a_shadow_draws_random_numbers_only_in_the_n64_view) {
    int step;

    for (step = RS64_DIST_N64; step <= RS64_DIST_MAX; step++) {
        checkf(shadow_rands(step, 30.0f) == 1, "step %d: a near shadow draws one", step);
        checkf(shadow_rands(step, 45.0f) == 0, "step %d: a shadow past the n64's far plane draws none", step);
    }
}

static struct CraftShadow *flat_shadow(int mode, int player) {
    static struct CraftShadow shadow;
    static f32 ahead[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
    static const f32 light[3] = { 0, 1, 0 };
    u32 words[RS64_SUN_WORDS];
    struct CraftNode *list = NULL;

    __builtin_memset(&shadow, 0, sizeof(shadow));
    shadow.node.mtx[3][2] = 15.0f;
    shadow.fadeAlpha = 0xFF;
    gPlayers[0].inner.craftShadow = player ? &shadow : NULL;
    rs64_sun_set(mode);
    rs64_sun_latch();
    rs64_sun_words(1, ahead, light, words);
    updateCraftShadow(&list, look(RS64_DIST_N64), NULL, &shadow);
    gPlayers[0].inner.craftShadow = NULL;
    rs64_sun_set(RS64_SUN_OFF);
    rs64_sun_latch();
    return (struct CraftShadow *)list;
}

TEST(a_sun_shadow_takes_the_flat_ones_place) {
    check(flat_shadow(RS64_SUN_OFF, 1) != NULL && flat_shadow(RS64_SUN_OFF, 0) != NULL, "OFF draws every flat shadow");
    check(flat_shadow(RS64_SUN_CRAFT, 1) == NULL, "CRAFT drops the player's");
    check(flat_shadow(RS64_SUN_CRAFT, 0) != NULL, "CRAFT keeps another craft's");
    check(flat_shadow(RS64_SUN_ALL, 0) == NULL, "ALL drops them all");
}

static int walker_poses(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), int step, f32 z) {
    static struct {
        struct MeshInstance mesh;
        struct meshdef0_inner more[WALKER_PARTS];
    } model;
    static struct object_entry entry;

    __builtin_memset(&model, 0, sizeof(model));
    entry.meshdef0_prelude_offset = walker_parts();
    model.mesh.object_entry = &entry;
    rays = 0;
    stop_at_ray = 1;
    if (setjmp(posing) == 0) {
        draw((struct UnkRenderCtx *)look(step), &model.mesh, 0.0f, z);
    }
    stop_at_ray = 0;
    return rays;
}

static void walker(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), const char *name) {
    int step;

    for (step = RS64_DIST_N64; step <= RS64_DIST_MAX; step++) {
        checkf(walker_poses(draw, step, 30.0f) == 1, "step %d: a near %s is posed", step, name);
        checkf(walker_poses(draw, step, 45.0f) == 0, "step %d: an %s past the n64's far plane is not", step, name);
    }
}

TEST(walkers_are_posed_only_in_the_n64_view) {
    walker(rs64t_far_at_st_draw, "AT-ST");
    walker(rs64t_far_at_pt_draw, "AT-PT");
    walker(rs64t_far_at_at_draw, "AT-AT");
}

struct walker {
    struct MeshInstance mesh;
    struct meshdef0_inner more[WALKER_PARTS];
    struct meshdef1 meshes[WALKER_PARTS];
};

static struct walker walker_model;

static int walker_drawn(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), int step, f32 x, f32 z) {
    static struct meshdef1 source;
    static struct {
        struct meshdef1_prelude list;
        struct meshdef1 *ends[WALKER_PARTS];
    } detail;
    static struct object_entry entry;
    struct MeshInstance *mesh = &walker_model.mesh;
    struct walker before;
    void *cam = look(step);
    int i;

    __builtin_memset(&walker_model, 0, sizeof(walker_model));
    __builtin_memset(&detail, 0, sizeof(detail));
    __builtin_memset(&entry, 0, sizeof(entry));
    detail.list.meshdef0_count = WALKER_PARTS;
    detail.list.meshdef1_count = 1;
    detail.list.meshdef1_offsets_mostly[0] = &source;
    entry.meshdef0_prelude_offset = walker_parts();
    entry.offs.lod_scan[0] = &detail.list;
    entry.offs.lod_scan[1] = &detail.list;
    mesh->object_entry = &entry;
    for (i = 1; i < WALKER_PARTS; i++) {
        __builtin_memset(mesh->meshdef0[i].mtx, 0x3E + i, sizeof(mesh->meshdef0[i].mtx));
    }
    before = walker_model;
    rays = 0;
    rands = 0;
    gFrameCounter++;
    draw(cam, mesh, x, z);
    checkf(rays == 0 && rands == 0, "step %d: a walker at %.0f, %.0f is not posed", step, x, z);
    for (i = 1; i < WALKER_PARTS; i++) {
        checkf(__builtin_memcmp(mesh->meshdef0[i].mtx, before.mesh.meshdef0[i].mtx, sizeof(mesh->meshdef0[i].mtx)) == 0,
               "step %d: part %d of a walker at %.0f, %.0f keeps its place", step, i, x, z);
    }
    checkf(mesh->meshdef0[0].mtx[3][0] == x && mesh->meshdef0[0].mtx[3][2] == z, "step %d: a walker at %.0f, %.0f is placed", step, x, z);
    if (*(void **)cam == NULL) {
        checkf(step != RS64_DIST_N64 || (mesh->flags == 0 && mesh->currentLod == 0), "step %d: a walker at %.0f, %.0f is left alone as on the N64", step, x, z);
        return 0;
    }
    checkf(*(void **)cam == &mesh->meshdef0[0] && mesh->meshdef0[0].next_meshdef0_pointer == NULL, "step %d: a walker is drawn once", step);
    checkf(mesh->currentLod == 1, "step %d: a walker at %.0f, %.0f has step %d of detail", step, x, z, mesh->currentLod);
    return 1;
}

static void far_walker(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), const char *name) {
    f32 side = 25.0f * 0.41421356f * 2.05f;

    checkf(!walker_drawn(draw, RS64_DIST_N64, 0.0f, 45.0f), "n64: an %s past the far plane is not drawn", name);
    checkf(walker_drawn(draw, RS64_DIST_FAR, 0.0f, 45.0f), "far: an %s at 45 is drawn", name);
    checkf(!walker_drawn(draw, RS64_DIST_FAR, 0.0f, 70.0f), "far: an %s at 70 is not", name);
    checkf(walker_drawn(draw, RS64_DIST_MAX, 0.0f, 70.0f), "max: an %s at 70 is drawn", name);
    checkf(!walker_drawn(draw, RS64_DIST_MAX, 60.0f, 45.0f), "max: an %s out of the picture is not", name);
    checkf(!walker_drawn(draw, RS64_DIST_N64, side, 25.0f), "n64 at 4:3: an %s at the side is not drawn", name);
    rs64_widescreen_set_current(20.0f / 9.0f);
    checkf(walker_drawn(draw, RS64_DIST_N64, side, 25.0f), "n64 at fill: an %s at the side is drawn", name);
    checkf(walker_drawn(draw, RS64_DIST_FAR, side, 25.0f), "far at fill: an %s at the side is drawn", name);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(walkers_outside_the_n64_view_are_drawn_without_being_posed) {
    far_walker(rs64t_far_at_st_draw, "AT-ST");
    far_walker(rs64t_far_at_pt_draw, "AT-PT");
    far_walker(rs64t_far_at_at_draw, "AT-AT");
}

static void hidden_walker(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), const char *name) {
    static struct object_entry entry;
    struct meshdef0_inner *part = &walker_model.mesh.meshdef0[1];
    f32 once[4][3];
    f32 stored[4][3];
    int i;

    rs64_far_props_end();
    __builtin_memset(&walker_model, 0, sizeof(walker_model));
    entry.meshdef0_prelude_offset = walker_parts();
    walker_model.mesh.object_entry = &entry;
    __builtin_memcpy(part->mtx, rs64t_far_parts[1].inner.mtx, sizeof(part->mtx));
    hidden = 1;
    for (i = 0; i < 5; i++) {
        gFrameCounter++;
        draw((struct UnkRenderCtx *)look(RS64_DIST_FAR), &walker_model.mesh, 0.0f, 30.0f);
        if (i == 0) {
            __builtin_memcpy(once, part->mtx, sizeof(once));
        }
    }
    hidden = 0;
    __builtin_memcpy(stored, part->mtx, sizeof(stored));
    checkf(__builtin_memcmp(once, stored, sizeof(once)) != 0, "an %s hidden by a hill turns further each frame, as on the N64", name);
    gFrameCounter++;
    draw((struct UnkRenderCtx *)look(RS64_DIST_FAR), &walker_model.mesh, 0.0f, 45.0f);
    checkf(__builtin_memcmp(part->mtx, stored, sizeof(stored)) == 0, "a far %s keeps the part the game reads", name);
    rs64_swap_far_turns();
    for (i = 0; i < 12; i++) {
        f32 off = part->mtx[i / 3][i % 3] - once[i / 3][i % 3];

        checkf(off < 0.0001f && off > -0.0001f, "a far %s is drawn with one turn, not five: %d is off by %f", name, i, off);
    }
    rs64_swap_far_turns();
    checkf(__builtin_memcmp(part->mtx, stored, sizeof(stored)) == 0, "the %s gets its own part back after the picture", name);
    rs64_far_props_end();
}

TEST(a_far_walker_is_not_drawn_with_a_twisted_head_or_gun) {
    hidden_walker(rs64t_far_at_st_draw, "AT-ST");
    hidden_walker(rs64t_far_at_pt_draw, "AT-PT");
    hidden_walker(rs64t_far_at_at_draw, "AT-AT");
}

static void striding_walker(void (*draw)(struct UnkRenderCtx *, struct MeshInstance *, f32, f32), const char *name) {
    static struct object_entry entry;
    struct meshdef0_inner *leg = &walker_model.mesh.meshdef0[2];
    struct walker before;
    int step;

    rs64_far_props_end();
    __builtin_memset(&walker_model, 0, sizeof(walker_model));
    entry.meshdef0_prelude_offset = walker_parts();
    walker_model.mesh.object_entry = &entry;
    leg->mtx[3][1] = 99.0f;
    stepping = &walker_model.mesh;
    rs64t_far_slot = 1;
    for (step = 1; step < 4; step++) {
        stride = step;
        gFrameCounter++;
        before = walker_model;
        draw((struct UnkRenderCtx *)look(RS64_DIST_FAR), &walker_model.mesh, 0.0f, 45.0f);
        checkf(__builtin_memcmp(&before.mesh.meshdef0[1], &walker_model.mesh.meshdef0[1], 2 * sizeof(*leg)) == 0,
               "a far %s keeps the pose the game reads", name);
        rs64_swap_far_turns();
        checkf(leg->mtx[3][1] == 2.0f * step, "a far %s is drawn with its leg at %f, want %f", name, leg->mtx[3][1], 2.0f * step);
        rs64_swap_far_turns();
        checkf(leg->mtx[3][1] == 99.0f, "the %s gets its own leg back after the picture", name);
        rs64_far_props_end();
    }
    rs64t_far_slot = 0;
    stepping = NULL;
}

TEST(a_far_walker_moves_its_legs) {
    striding_walker(rs64t_far_at_st_draw, "AT-ST");
    striding_walker(rs64t_far_at_pt_draw, "AT-PT");
    striding_walker(rs64t_far_at_at_draw, "AT-AT");
}

TEST(a_part_listed_twice_comes_back_as_it_was) {
    static struct object_entry entry;
    struct meshdef0_inner *part = &walker_model.mesh.meshdef0[1];
    f32 stored[4][3];
    int i;

    rs64_far_props_end();
    __builtin_memset(&walker_model, 0, sizeof(walker_model));
    entry.meshdef0_prelude_offset = walker_parts();
    walker_model.mesh.object_entry = &entry;
    part->mtx[0][0] = 7.0f;
    __builtin_memcpy(stored, part->mtx, sizeof(stored));
    for (i = 0; i < 2; i++) {
        rs64_far_turn(&walker_model.mesh, part, NULL, 10.0f + i, 20.0f, 0);
    }
    rs64_swap_far_turns();
    check(__builtin_memcmp(part->mtx, stored, sizeof(stored)) != 0, "turned for the picture");
    rs64_swap_far_turns();
    check(__builtin_memcmp(part->mtx, stored, sizeof(stored)) == 0, "and back");
    rs64_far_props_end();
}

struct droid {
    f32 mtx[4][3];
    f32 sphere[4];
    f32 aim[3];
    s32 hits;
    s32 drawn;
};

static struct droid draw_droid(int step, f32 x, f32 z) {
    static struct object_entry entry;
    static struct MeshInstance mesh;
    static struct MeshInstance *drawn_mesh = &mesh;
    struct Struct3f start;
    f32 dir[3] = {0.0f, 0.0f, 20.0f};
    f32 frame[4][3] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    struct droid droid;
    int i;

    __builtin_memset(&droid, 0, sizeof(droid));
    __builtin_memset(&entry, 0, sizeof(entry));
    __builtin_memset(&mesh, 0, sizeof(mesh));
    frame[0][0] = x;
    frame[0][2] = z;
    entry.afloat_list[2] = 10.0f;
    entry.afloat_list[3] = 100.0f;
    entry.afloat_list[4] = 1.0f;
    entry.afloat_list[5] = 2.0f;
    entry.afloat_list[6] = 3.0f;
    mesh.object_entry = &entry;
    droid.drawn = selectMeshLodAndSubmitForRender((struct UnkRenderCtx *)look(step), drawn_mesh, frame, 0.04f, DROID_GROWTH);
    __builtin_memcpy(droid.mtx, mesh.meshdef0[0].mtx, sizeof(droid.mtx));
    __builtin_memcpy(droid.sphere, transformObjectColliderCenter(&mesh, &entry.afloat_list[3]), sizeof(droid.sphere));
    transformMeshPartIntoWorld(&mesh, droid.aim);
    for (i = 0; i < 40; i++) {
        start.x = x + i * 0.02f;
        start.y = 0.0f;
        start.z = z - 10.0f;
        droid.hits += findSegmentObjectSphereHit(&mesh, &start, dir, NULL) != 0;
    }
    return droid;
}

static void same_droid(const struct droid *n64, const struct droid *got, const char *what, f32 x, f32 z) {
    checkf(__builtin_memcmp(n64->mtx, got->mtx, sizeof(n64->mtx)) == 0, "%s: the droid at %.0f, %.0f keeps its size", what, x, z);
    checkf(__builtin_memcmp(n64->sphere, got->sphere, sizeof(n64->sphere)) == 0, "%s: the droid at %.0f, %.0f keeps its hit sphere", what, x, z);
    checkf(__builtin_memcmp(n64->aim, got->aim, sizeof(n64->aim)) == 0, "%s: the droid at %.0f, %.0f keeps its aim point", what, x, z);
    checkf(n64->hits == got->hits, "%s: the droid at %.0f, %.0f takes %d hits, not %d", what, x, z, got->hits, n64->hits);
}

static f32 droid_size(const struct droid *droid) {
    return sqrtfAsm(droid->mtx[0][0] * droid->mtx[0][0] + droid->mtx[1][0] * droid->mtx[1][0] + droid->mtx[2][0] * droid->mtx[2][0]);
}

static void droid_has_size(const struct droid *droid, f32 want, const char *what, f32 x, f32 z) {
    f32 got = droid_size(droid);

    checkf(got > want - 0.0002f && got < want + 0.0002f, "%s: the droid at %.0f, %.0f is %f big, not %f", what, x, z, got, want);
    checkf(droid->hits > 0 && droid->hits < 40, "%s: %d of 40 shots hit the droid at %.0f, %.0f", what, droid->hits, x, z);
}

TEST(a_probe_droid_grows_to_the_n64_far_plane_and_stays_so) {
    s32 edge_hits = draw_droid(RS64_DIST_N64, 0.0f, N64_FAR - 1.0f).hits;
    f32 z;
    int step;

    for (z = 5.0f; z < 90.0f; z += 5.0f) {
        struct droid n64 = draw_droid(RS64_DIST_N64, 0.0f, z);

        checkf(n64.drawn == (z < N64_FAR), "n64: the droid at %.0f is drawn up to the far plane", z);
        checkf(!n64.drawn || (n64.hits > 0 && n64.hits < 40), "n64: %d of 40 shots hit", n64.hits);
        for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
            struct droid far = draw_droid(step, 0.0f, z);

            if (z < N64_FAR) {
                same_droid(&n64, &far, step == RS64_DIST_FAR ? "far" : "max", 0.0f, z);
            } else if (far.drawn) {
                droid_has_size(&far, 0.04f + DROID_GROWTH, step == RS64_DIST_FAR ? "far" : "max", 0.0f, z);
                checkf(far.hits >= edge_hits, "step %d: shots hit what is drawn at %.0f", step, z);
            }
            checkf(far.drawn == (z < gSceneViewSlots[0].cam.farPlane), "step %d: the droid at %.0f is drawn", step, z);
        }
    }
    check(draw_droid(RS64_DIST_N64, 0.0f, 30.0f).hits > draw_droid(RS64_DIST_N64, 0.0f, 5.0f).hits, "n64: a droid grows with its distance");
}

TEST(a_probe_droid_beside_the_n64_picture_grows_too) {
    f32 x = 20.0f * 0.41421356f * 2.05f;
    struct droid n64;
    struct droid wide;
    struct droid middle = draw_droid(RS64_DIST_N64, 0.0f, 20.0f);

    n64 = draw_droid(RS64_DIST_N64, x, 20.0f);
    rs64_widescreen_set_current(20.0f / 9.0f);
    wide = draw_droid(RS64_DIST_N64, x, 20.0f);
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(!n64.drawn && wide.drawn, "fill: the droid at the side is drawn");
    droid_has_size(&wide, droid_size(&middle), "fill", x, 20.0f);
    checkf(wide.hits == middle.hits, "fill: %d shots hit at the side and %d in the middle", wide.hits, middle.hits);
}
