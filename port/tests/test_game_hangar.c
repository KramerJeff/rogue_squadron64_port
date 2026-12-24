#include "menu_overlay/hangar_scene.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>

#include "main/scene_slot_types.h"

#include "rs64_test.h"

RS64_ZERO_STUB(isSphereInViewFrustum);
RS64_ZERO_STUB(resetMeshFrameStamp);
RS64_ZERO_STUB(rotateMat34X);
RS64_ZERO_STUB(rotateMat34Y);
RS64_ZERO_STUB(rotateMat34Z);
RS64_ZERO_STUB(translateMat34);

static char *high_string(const char *s) {
    char *p = mmap((void *)0x7e0000000000ULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        return NULL;
    }
    __builtin_strcpy(p, s);
    return p;
}

u16 gCraftShadowTextureIds[14];

void zmemcpy(void *d, void *s, u32 n) {
    __builtin_memcpy(d, s, n);
}

static f32 *bounds_min;
static f32 *bounds_max;

u8 projectModelBoundsToScreen(struct BoundsView *view, void *mtx, f32 *min, f32 *max, u8 mode, s32 unused) {
    bounds_min = min;
    bounds_max = max;
    return 0;
}

static f32 scale_x;
static f32 scale_z;

void buildScaleMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    scale_x = x;
    scale_z = z;
}

void setMat34Identity(Mat4x3 m) {
    __builtin_memset(m, 0, sizeof(Mat4x3));
    m[0][0] = m[1][1] = m[2][2] = 1.0f;
}

TEST(wing_fold_poses_the_node_matrices) {
    static struct meshdef0_inner nodes[2];
    static struct meshdef0 defs[2];
    struct meshdef1 *canary = (struct meshdef1 *)&defs[0];

    check(offsetof(struct HmtNodeTransform, flags) == offsetof(struct meshdef0, flags), "wing transform flags");
    check(offsetof(struct HmtNodeTransform, pos) == offsetof(struct meshdef0, somevector2), "wing transform position");
    nodes[0].meshdef1_pointer = canary;
    nodes[1].meshdef1_pointer = canary;
    composeInterpolatedNodeMatrices((u8 *)&nodes[0], (u8 *)&nodes[1], (s32)(intptr_t)&defs[0], (s32)(intptr_t)&defs[1], 0.0f);
    check(nodes[0].mtx[0][0] == 1.0f && nodes[1].mtx[2][2] == 1.0f, "wing fold writes each node matrix");
    check(nodes[0].meshdef1_pointer == canary && nodes[1].meshdef1_pointer == canary, "wing fold leaves the node links alone");
}

TEST(wing_meshes_follow_the_node_and_source_mesh) {
    check(offsetof(struct HangarMaterial, link) == offsetof(struct meshdef0_inner, meshdef1_pointer), "material link is the node's meshdef1 pointer");
    check(offsetof(struct HangarMaterialLink, meshdef1) == offsetof(struct meshdef1, sourceMesh), "link meshdef1 is the mesh's source mesh");
}

TEST(sound_blocks_hold_the_native_sound_structs) {
    size_t audio = offsetof(struct HangarBayDescriptor, audio);

    check(sizeof(struct SndListener) >= 2 * sizeof(void *) + 0x80, "listener: room for the native SndListener");
    check(_Alignof(struct SndListener) >= _Alignof(void *), "listener: pointer aligned");
    check(audio % _Alignof(struct SndEmitter) == 0, "bay emitter: aligned");
    check(offsetof(struct HangarBayDescriptor, soundId) - audio >= sizeof(struct SndEmitter), "bay emitter: room for the native SndEmitter");
    check(offsetof(struct HangarBayDescriptor, hasEmitter) - audio == offsetof(struct SndEmitter, flags), "bay emitter: hasEmitter is the emitter flags");
}

TEST(bay_flag_halfword_is_the_high_half_of_the_word) {
    struct HangarBayDescriptor bay;

    __builtin_memset(&bay, 0, sizeof(bay));
    bay.flags.h = 0x0804;
    check(bay.flags.w == 0x08040000, "bay flags: the halfword is the word's high half, as on the N64");
}

TEST(ground_shadow_size_comes_from_the_object_bounds) {
    static struct HangarBayDescriptor bays[9];
    static struct object_entry entry;
    static union {
        struct MeshInstance inst;
        u8 bytes[0x200];
    } model;
    static const f32 bounds[6] = {1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 11.0f};

    __builtin_memset(bays, 0, sizeof(bays));
    __builtin_memcpy(entry.bfloat_list, bounds, sizeof(bounds));
    ((struct HangarModel *)&model)->objectEntry = (void *)&entry;
    bays[0].model = (struct HangarModel *)&model;
    bays[0].flags.h = 0x40;
    gHangarBayDescriptorArrayPtr = bays;
    gHangarBayCount = 1;
    scale_x = scale_z = 0.0f;
    updateHangarShadows();
    check(scale_x == 4.0f, "ground shadow: width from the bounds");
    check(scale_z == 8.0f, "ground shadow: depth from the bounds");
    check(bounds_min == &entry.bfloat_list[0] && bounds_max == &entry.bfloat_list[3], "ground shadow: bounds test");
}

TEST(bay_bounds_come_from_the_object_entry) {
    static struct HangarBayDescriptor bays[1];
    static struct object_entry entry;
    static union {
        struct MeshInstance inst;
        u8 bytes[0x200];
    } model;

    __builtin_memset(bays, 0, sizeof(bays));
    ((struct HangarModel *)&model)->objectEntry = (void *)&entry;
    bays[0].model = (struct HangarModel *)&model;
    gHangarBayDescriptorArrayPtr = bays;
    bounds_min = bounds_max = NULL;
    addHangarBayToDrawList(0);
    check(bounds_min == &entry.bfloat_list[0], "bay bounds: the minimum is bfloat_list[0..2]");
    check(bounds_max == &entry.bfloat_list[3], "bay bounds: the maximum is bfloat_list[3..5]");
}

TEST(bay_names_keep_pointers_above_4gb) {
    static struct HangarBayDescriptor bays[2];
    char *name = high_string("-redbox#1");

    check(name != NULL, "mmap a high page");
    gHangarBayDescriptorArrayPtr = bays;
    gHangarBayAddCursor = 0;
    check(hangarAddBay(2, name) == 1, "hangarAddBay returns the next index");
    check((char *)gHangarBayDescriptorArrayPtr[0].name == name, "bay name pointer survives");
    check(gHangarBayDescriptorArrayPtr[0].flags.h == 2, "bay flags");
}

TEST(bay_shadow_overlays_the_shadow_hob) {
    size_t node = offsetof(struct HangarBayDescriptor, node);

    check(offsetof(struct HangarBayDescriptor, entries) - node == offsetof(struct ShadowHob, facegroupNext),
          "bay entries sit on the shadow facegroup");
    check(offsetof(struct UnkByteList, entries) == offsetof(struct ShadowHob, faceList) - offsetof(struct ShadowHob, facegroupNext),
          "entry list pointer sits on faceList");
    check(offsetof(struct UnkByteList, count) == offsetof(struct ShadowHob, faceCount) - offsetof(struct ShadowHob, facegroupNext),
          "entry count sits on faceCount");
    check(offsetof(struct HangarBayDescriptor, modelInstance) - node >= sizeof(struct ShadowHob),
          "shadow hob fits before modelInstance");
}

TEST(hangar_view_reads_as_a_scene_camera) {
    check(offsetof(struct HangarView, lights) == offsetof(struct SceneViewCamera, lights), "hangar view lights");
    check(offsetof(struct HangarView, late) == offsetof(struct SceneViewCamera, lateList), "hangar view late");
    check(offsetof(struct HangarView, early) == offsetof(struct SceneViewCamera, earlyList), "hangar view early");
    check(offsetof(struct HangarView, width) == offsetof(struct SceneViewCamera, width), "hangar view width");
    check(offsetof(struct HangarView, nearPlane) == offsetof(struct SceneViewCamera, nearPlane), "hangar view near");
    check(offsetof(struct HangarView, mtx) == offsetof(struct SceneViewCamera, mtx), "hangar view matrix");
}

static void shadow_corners(u16 texture, u32 middle, u32 right, const char *name) {
    static struct ShadowHob hob;
    u8 color[4] = { 0, 0, 0, 0xFF };
    int k;
    int i;

    hangarInitializeShipShadowHob(&hob, texture, color);
    for (k = 0; k < 4; k++) {
        struct ShadowFace *f = &hob.faces[k];
        u32 st[4];

        __builtin_memcpy(st, (u8 *)f + (f->stuffedData & 0x3F) * 4, sizeof(st));
        for (i = 0; i < 4; i++) {
            u32 column = f->vtx[i] % 3;
            u32 want = (column == 0 ? 0 : column == 1 ? middle : right) << 16 | (u32)(f->vtx[i] / 3) * 0x800;
            checkf(st[i] == want, "%s shadow, face %d corner %d: texture word %08x, want %08x", name, k, i,
                   (unsigned)st[i], (unsigned)want);
        }
    }
}

TEST(shadow_pictures_run_across_the_ship) {
    gCraftShadowTextureIds[5] = 0x55;
    gCraftShadowTextureIds[12] = 0x56;
    shadow_corners(7, 0x1000, 0, "mirrored");
    shadow_corners(0x55, 0x800, 0x1000, "whole");
}

TEST(shadow_faces_read_in_native_order) {
    static const u16 expected[4][4] = { { 0, 3, 4, 1 }, { 1, 4, 5, 2 }, { 3, 6, 7, 4 }, { 4, 7, 8, 5 } };
    static struct ShadowHob hob;
    u8 color[4] = { 1, 2, 3, 0x6E };
    int k;
    int i;

    gCraftShadowTextureIds[5] = 0x55;
    gCraftShadowTextureIds[12] = 0x56;
    hangarInitializeShipShadowHob(&hob, 7, color);
    for (k = 0; k < 4; k++) {
        struct ShadowFace *f = &hob.faces[k];
        u16 *idx = (u16 *)((u8 *)f + (((u32)f->stuffedData >> 16) & 0xFC));
        u8 *col = (u8 *)f + (((u32)f->stuffedData >> 10) & 0xFC);
        check(f->flags == 0x8E, "shadow face flags");
        check(f->materialWord == 7 << 16, "shadow face material");
        for (i = 0; i < 4; i++) {
            check(idx[i] == expected[k][i], "shadow face vertex index");
        }
        check(col == f->col, "shadow face colour offset");
        check(col[3] == 0x6E, "shadow face alpha");
    }
}

TEST(ship_lod_distances_end_like_the_n64) {
    check(sizeof(gHangarCraftLodDistances) == 2 * sizeof(f32), "hangar lod distances: a second entry");
    check(((volatile f32 *)gHangarCraftLodDistances)[1] == 0.0f, "hangar lod distances: the second entry is 0");
}
