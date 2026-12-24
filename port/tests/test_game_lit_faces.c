#include "main/display_list_builder.c"

#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/lit_faces.h"

struct FaceBuckets gMaterialBuckets;
struct FaceBucketNode *gDepthBucketHeads[0x400];
u8 gDepthBucketStamps[0x400];

#include "rs64_test.h"

struct HighScene {
    struct LitMesh mesh;
    struct FaceGroup group;
    u32 face[8];
    f32 verts[2][3];
};

TEST(faces_above_4gb_sort_by_depth) {
    struct HighScene *s = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    f32 m[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 10.0f };
    Mat4x3 lm = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
    struct LitFace *face;
    u8 opaque = 0xEE;
    u8 depth = 0xEE;

    check(s != MAP_FAILED && (uintptr_t)s > 0xFFFFFFFFu, "faces_above_4gb_sort_by_depth: high page");
    if (s == MAP_FAILED) {
        return;
    }
    face = (struct LitFace *)s->face;
    face->flags = 2;
    face->offset = (8 << 8) | 0x0C;
    ((u16 *)s->face)[6] = 1;
    s->verts[1][2] = 0.0f;
    s->mesh.flags = 1;
    s->mesh.lights = NULL;
    s->mesh.groups = &s->group;
    s->mesh.verts = s->verts;
    s->group.next = NULL;
    s->group.faces = face;
    s->group.count = 1;
    gBucketClearsPerFrame = 0;
    sortLitMeshFaces(&s->mesh, m, lm, &opaque, &depth);
    check(depth == 1 && opaque == 0, "faces_above_4gb_sort_by_depth: one depth face");
    check(gDepthBucketHeads[40] != NULL && gDepthBucketHeads[40]->face == (struct SortFace *)face,
          "faces_above_4gb_sort_by_depth: bucket 40 holds the face");
}


TEST(light_layout_matches_the_lighting_code) {
    check(offsetof(struct SceneLight, type) == offsetof(struct Rs64Light, type), "light layout: type");
    check(offsetof(struct SceneLight, pos) == offsetof(struct Rs64Light, pos), "light layout: pos");
    check(offsetof(struct SceneLight, dir) == offsetof(struct Rs64Light, dir), "light layout: dir");
    check(offsetof(struct SceneLight, range) == offsetof(struct Rs64Light, range), "light layout: range");
    check(offsetof(struct SceneLight, viewPos) == offsetof(struct Rs64Light, viewPos), "light layout: viewPos");
    check(offsetof(struct SceneLight, viewDir) == offsetof(struct Rs64Light, viewDir), "light layout: viewDir");
    check(offsetof(struct SceneLight, viewRange) == offsetof(struct Rs64Light, viewRange), "light layout: viewRange");
    check(offsetof(struct SceneRenderCtx, lights) == offsetof(struct Rs64LitRenderCtx, lights), "light layout: ctx");
    check(offsetof(struct MaterialParams, alwaysa) == offsetof(struct Rs64LitMaterial, shininess),
          "light layout: material");
}


TEST(lit_face_reads_a_render_ctx_above_4gb) {
    u8 *page = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    struct SceneRenderCtx *rctx;
    struct Rs64Light *light;
    struct meshdef1 *mesh;
    struct TexFace *face;
    u32 out[4] = { 0 };
    u8 *o = (u8 *)out;

    check(page != MAP_FAILED && (uintptr_t)page > 0xFFFFFFFFu, "lit_face_reads_a_render_ctx_above_4gb: high page");
    if (page == MAP_FAILED) {
        return;
    }
    rctx = (struct SceneRenderCtx *)page;
    light = (struct Rs64Light *)(page + 0x100);
    mesh = (struct meshdef1 *)(page + 0x200);
    face = (struct TexFace *)(page + 0x400);
    light->type = 0;
    light->color[0] = light->color[1] = light->color[2] = 0.5f;
    rctx->lights = (struct SceneLight *)light;
    mesh->flags = 0x20;
    face->flags = 0x40;
    face->offs = (0x10 << 16) | (0x18 << 10) | (0x20 << 4);
    page[0x400 + 0x18] = 200;
    page[0x400 + 0x19] = 100;
    page[0x400 + 0x1A] = 51;
    page[0x400 + 0x1B] = 77;
    gMaterialParamsTable = NULL;
    memset(gLightCacheValidMask, 0, sizeof(gLightCacheValidMask));
    emitTexturedFaceGeometry(face, out, NULL, NULL, NULL, (intptr_t)rctx, (struct FaceMeshCtx *)mesh, 0, 0);
    check(o[0] == 100 && o[1] == 50 && o[2] == 26 && o[3] == 77, "lit_face_reads_a_render_ctx_above_4gb: colour");
}


static u8 *test_arena;

u8 *rs64_rdram_base(void) {
    return test_arena;
}

TEST(dl_patches_point_at_the_recorded_commands) {
    struct DisplayListBuffer *refs, *dlA, *dlB;
    struct meshdef1 mesh;
    struct MeshdefDL *m = (struct MeshdefDL *)&mesh;
    Gfx *cmdA, *cmdB;

    test_arena = mmap(NULL, 0x2000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    check(test_arena != MAP_FAILED, "dl_patches_point_at_the_recorded_commands: arena");
    if (test_arena == MAP_FAILED) {
        return;
    }
    refs = (struct DisplayListBuffer *)(test_arena + 0x1000);
    dlA = (struct DisplayListBuffer *)(test_arena + 0x2000);
    dlB = (struct DisplayListBuffer *)(test_arena + 0x3000);
    cmdA = (Gfx *)(test_arena + 0x1800008);
    cmdB = (Gfx *)(test_arena + 0x0400010);
    gDLPatchBlock = (u32 *)refs->displayList;
    gDLPatchCount[0] = 0;
    recordDLPatch(cmdA, 0x40000000, 0);
    recordDLPatch(cmdB, 0x40000000, 1);
    memset(&mesh, 0, sizeof(mesh));
    m->flags = 0x30;
    m->flags2 = 0;
    m->b[1] = dlA;
    m->c[1] = dlB;
    m->e = refs;
    applyMeshDLPatches(m);
    check(cmdA->words.w1 == (u32)(uintptr_t)dlA->displayList, "dl_patches_point_at_the_recorded_commands: first");
    check(cmdB->words.w1 == (u32)(uintptr_t)dlB->displayList, "dl_patches_point_at_the_recorded_commands: second");
}


TEST(bucket_pool_holds_as_many_nodes_as_on_the_n64) {
    check(sizeof(gVideoThreadStack) / sizeof(struct FaceBucketNode) >= 0x2000 / 8, "bucket pool: face nodes");
    check(sizeof(gVideoThreadStack) / sizeof(struct GlyphBucketNode) >= 0x2000 / 8, "bucket pool: glyph nodes");
}


static u32 emitted_mode(u32 flags) {
    Gfx dl[32];
    u8 alpha = 0;
    u8 mode = 0;
    Gfx *end = appendRdpStateDl(dl, flags, &alpha, &mode);
    Gfx *p;

    for (p = dl; p < end; p++) {
        if (p->words.w0 == 0xBE000000) {
            return p->words.w1;
        }
    }
    return 0xFFFFFFFF;
}

TEST(material_presets_emit_the_n64_mode_bits) {
    static const u32 render[8] = { 0, 0xC0, 0, 0x40, 0x80, 0x30, 0, 0x10 };
    static const u32 secondary[8] = { 0, 0x30, 0, 0x10, 0x20, 0x10000, 0, 1 };
    u32 base;
    u32 i;

    gRenderPresetModeBits = 0;
    gSecondaryPresetModeBits = 0;
    base = emitted_mode(0);
    for (i = 1; i < 8; i++) {
        u32 r = emitted_mode(i << 22);
        u32 s = emitted_mode(i << 25);

        checkf(r == (base | render[i]), "render preset %u: mode %08x, want %08x", i, r, base | render[i]);
        checkf(s == (base | secondary[i]), "secondary preset %u: mode %08x, want %08x", i, s, base | secondary[i]);
    }
}
