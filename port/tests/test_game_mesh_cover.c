#include "main/display_list_builder.c"

#include <stdio.h>
#include <string.h>

#include "../src/debug/static_models.h"
#include "../src/gfx/static_model.h"
#include "../src/lit_faces.h"
#include "../src/mesh_cover.h"
#include "../src/new_buildings.h"

#include "rs64_test.h"

#define BUCKETS 16
#define CHUNKS 512
#define FACE_WORDS 24
#define FACES 3

struct FaceBuckets gMaterialBuckets;
struct FaceBucketNode *gDepthBucketHeads[0x400];
u8 gDepthBucketStamps[0x400];

static struct FaceBucketNode *heads[BUCKETS];
static u8 stamps[BUCKETS];
static struct DisplayListBuffer pool[CHUNKS];
static struct gMaterialSlots slots[4];

static struct {
    struct meshdef1 mesh;
    struct FaceGroup group;
    u32 face[FACES][FACE_WORDS];
    s16 places[8][4];
    s16 normals[8][4];
} thing;

static struct SceneLight ctx_lights[RS64_MODEL_LIGHTS + 2];
static struct SceneRenderCtx ctx;

typedef struct {
    u32 commands, marks, zero_marks, triangles, light_words;
    u32 mark;
    u32 culled_at_mark;
    Rs64ModelLighting lighting;
} Seen;

static struct TexFace *face(int i) {
    return (struct TexFace *)thing.face[i];
}

static void rgba(void *at, u32 value) {
    memcpy(at, &value, 4);
}

static void make_face(int i, u32 flags) {
    u32 *w = thing.face[i];
    u16 *place = (u16 *)&w[3];
    u16 *normal = (u16 *)&w[9];
    int k;

    memset(w, 0, sizeof(thing.face[i]));
    w[0] = flags;
    w[1] = (u32)FACE_WORDS << 24 | (3 * 4) << 16 | (5 * 4) << 10 | (9 * 4) << 4 | 11;
    for (k = 0; k < 4; k++) {
        place[k] = (u16)(i + k);
        normal[k] = (u16)k;
        rgba(&w[5 + k], 0xFF000000u | (u32)(0x202020 * (k + 1)));
        w[11 + k] = (u32)(u16)(k * 32) << 16 | (u16)(k * -16);
    }
}

static void fresh(void) {
    int i;

    rs64_mesh_forget(&thing, sizeof(thing));
    memset(&gFrameRenderState, 0, sizeof(gFrameRenderState));
    memset(&thing, 0, sizeof(thing));
    memset(ctx_lights, 0, sizeof(ctx_lights));
    memset(&ctx, 0, sizeof(ctx));
    memset(pool, 0, sizeof(pool));
    memset(stamps, 0, sizeof(stamps));
    gMaterialBuckets.heads = heads;
    gMaterialBuckets.stamps = stamps;
    gMaterialSlots = slots;
    gMaterialParamsTable = NULL;
    gFrameRenderState.bucketCount = BUCKETS;
    gBucketClearsPerFrame = 0;
    gDLChunkFreeList = NULL;
    memset(gFrameDLChunkHeads, 0, sizeof(gFrameDLChunkHeads));
    memset(gFrameVtxChunks, 0, sizeof(gFrameVtxChunks));
    memset(gFrameColChunks, 0, sizeof(gFrameColChunks));
    memset(gFramePatchChunks, 0, sizeof(gFramePatchChunks));
    memset(gFrameFaceRefChunks, 0, sizeof(gFrameFaceRefChunks));
    for (i = 0; i < CHUNKS; i++) {
        pool[i].next = i + 1 < CHUNKS ? &pool[i + 1] : NULL;
        pool[i].prev = i > 0 ? &pool[i - 1] : NULL;
    }
    heapFreeListInsert(pool);
    gVtxCacheStamp = 1;
    selectFrameDLLists();
    for (i = 0; i < 8; i++) {
        thing.places[i][0] = (s16)(i * 100);
        thing.places[i][1] = (s16)(i * i * 10);
        thing.places[i][2] = (s16)(i * -30);
        thing.normals[i][1] = 256;
    }
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x1C);
    }
    thing.group.faces = (struct LitFace *)thing.face[0];
    thing.group.count = FACES;
    thing.mesh.facegroup_pointer = (struct facegroup *)&thing.group;
    thing.mesh.vertex_pointers[0] = (struct vertex *)thing.places;
    thing.mesh.vertex_pointers[1] = (struct vertex *)thing.normals;
    ctx.lights = ctx_lights;
}

static Seen walk(void) {
    struct SceneMeshNode *node = (struct SceneMeshNode *)&thing.mesh;
    struct DisplayListBuffer *chunk = (struct DisplayListBuffer *)((u8 *)node->dlA - offsetof(struct DisplayListBuffer, displayList));
    u32 words[RS64_MODEL_LIGHT_WORDS] = {0};
    const Gfx *p = node->dlA;
    u32 culled = 0;
    Seen s = {0};

    for (;;) {
        u32 w0 = p->words.w0;
        u32 op = w0 >> 24;

        s.commands++;
        if (op == 0xB5) {
            chunk = chunk->next;
            p = chunk->displayList;
            continue;
        }
        if (op == 0xB8) {
            break;
        }
        if (op == 0xB7 && (p->words.w1 & G_CULL_BACK)) {
            culled = 1;
        }
        if (op == 0xB6 && (p->words.w1 & G_CULL_BACK)) {
            culled = 0;
        }
        if (w0 == RS64_MODEL_MARK) {
            s.marks += p->words.w1 != 0;
            s.zero_marks += p->words.w1 == 0;
            s.mark = p->words.w1 != 0 ? p->words.w1 : s.mark;
            s.culled_at_mark = culled;
        } else if ((w0 & ~0x7Fu) == RS64_MODEL_LIGHT_MARK && (w0 & 0x7F) < RS64_MODEL_LIGHT_WORDS) {
            words[w0 & 0x7F] = p->words.w1;
            s.light_words++;
        }
        if (op == 0xB4 || op == 0xBF) {
            s.triangles += op == 0xB4 ? 2 : 1;
            p += (w0 & 2) ? 4 : 2;
        } else {
            p++;
        }
    }
    memcpy(&s.lighting, words, sizeof(s.lighting));
    return s;
}

static Seen drawn(void) {
    static f32 place[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 10}};

    submitSceneNodeRender(place, place, (struct SceneMeshNode *)&thing.mesh, &ctx, 0);
    return walk();
}

static void begin(void) {
    fresh();
    rs64_models_set(1);
    rs64_mesh_cover_source(rs64_static_model_build);
}

Gfx *emitMaterialRenderModeDL(Gfx *p, s32 mesh_flags, s32 flags) {
    (void)mesh_flags;
    (void)flags;
    return p;
}

Gfx *emitMaterialRenderModeDLAlt(Gfx *p, s32 mesh_flags, s32 flags) {
    (void)mesh_flags;
    (void)flags;
    return p;
}

u8 *rs64_rdram_base(void) {
    return NULL;
}

static int gone(u32 mark) {
    Rs64ModelGroup group;
    u32 model;

    return !rs64_model_find(mark, &model, &group);
}

void rotateVec3ByMat3x3(f32 (*m)[3], f32 *v, f32 *out) {
    (void)m;
    memcpy(out, v, 12);
}

void transformVec3ByMat34(f32 (*m)[3], f32 *v, f32 *out) {
    (void)m;
    memcpy(out, v, 12);
}

f32 vec3Length(f32 *v) {
    return v[0];
}

TEST(nothing_is_written_while_the_path_is_off) {
    Seen off;
    Seen on;

    fresh();
    rs64_models_set(0);
    rs64_mesh_cover_source(rs64_static_model_build);
    off = drawn();
    CHECK(off.marks == 0 && off.zero_marks == 0 && off.light_words == 0 && off.triangles == 6);
    begin();
    rs64_mesh_cover_source(NULL);
    on = drawn();
    CHECK(on.marks == 0 && on.zero_marks == 0 && on.commands == off.commands);
}

TEST(a_plain_mesh_is_covered_and_keeps_its_faces) {
    Rs64ModelGroup group = {0, 0};
    const Rs64ModelShape *shape;
    u32 model = 0;
    Seen s;

    begin();
    s = drawn();
    CHECK(s.marks == 1 && s.zero_marks == 0 && s.triangles == 6 && s.light_words == 0 && s.culled_at_mark);
    CHECK(rs64_model_find(s.mark, &model, &group) && group.index_count == 18);
    shape = rs64_model_lock(model);
    CHECK(shape != NULL);
    if (shape != NULL) {
        const Rs64ModelVertex *v = &shape->vertices[shape->indices[0]];
        const Rs64ModelVertex *w = &shape->vertices[shape->indices[5]];
        CHECK(v->x == 200.0f && v->y == 40.0f && v->z == -60.0f && v->r == 0x20 && v->a == 0xFF);
        CHECK(v->s == 0.0f);
        CHECK(w->x == 500.0f && w->r == 0x80 && w->s == 96.0f && w->t == -48.0f);
        rs64_model_unlock();
    }
    CHECK(drawn().mark == s.mark);
}

TEST(a_float_mesh_gives_the_same_shape) {
    static f32 places[8][3];
    static f32 normals[8][3];
    const Rs64ModelShape *shape;
    Rs64ModelGroup group;
    u32 model = 0;
    Seen s;
    int i;

    begin();
    for (i = 0; i < 24; i++) {
        places[i / 3][i % 3] = (f32)thing.places[i / 3][i % 3] / 256.0f;
        normals[i / 3][i % 3] = i % 3 == 1 ? 1.0f : 0.0f;
    }
    thing.mesh.flags = 3;
    thing.mesh.vertex_pointers[0] = (struct vertex *)places;
    thing.mesh.vertex_pointers[1] = (struct vertex *)normals;
    for (i = 0; i < FACES; i++) {
        f32 *uv = (f32 *)&thing.face[i][11];
        thing.face[i][2] |= 1;
        uv[4] = 0.5f;
        uv[5] = -0.25f;
    }
    s = drawn();
    CHECK(s.marks == 1 && rs64_model_find(s.mark, &model, &group));
    shape = rs64_model_lock(model);
    CHECK(shape != NULL);
    if (shape != NULL) {
        const Rs64ModelVertex *v = &shape->vertices[shape->indices[2]];
        CHECK(v->x == 400.0f && v->y == 160.0f && v->z == -120.0f);
        CHECK(v->s == 2048.0f && v->t == -1024.0f);
        rs64_model_unlock();
    }
}

TEST(a_face_without_light_has_no_normals_to_read) {
    const Rs64ModelShape *shape;
    Rs64ModelGroup group;
    u32 model = 0;
    Seen s;

    begin();
    memset(&thing.face[0][9], 0x7F, 8);
    s = drawn();
    CHECK(s.marks == 1 && rs64_model_find(s.mark, &model, &group));
    shape = rs64_model_lock(model);
    CHECK(shape != NULL);
    if (shape != NULL) {
        u32 i;

        for (i = 0; i < shape->vertex_count; i++) {
            CHECK(shape->vertices[i].nx == 0.0f && shape->vertices[i].ny == 0.0f && shape->vertices[i].nz == 0.0f);
        }
        rs64_model_unlock();
    }
}

TEST(a_lit_mesh_carries_its_lights) {
    Seen s;
    int i;

    begin();
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x78);
    }
    ctx_lights[0].next = &ctx_lights[1];
    ((struct Rs64Light *)&ctx_lights[0])->color[1] = 0.25f;
    ctx_lights[1].type = 1;
    ctx_lights[1].dir[1] = 1.0f;
    ((struct Rs64Light *)&ctx_lights[1])->color[2] = 0.75f;
    s = drawn();
    CHECK(s.marks == 1 && s.lighting.lit == 2 && s.lighting.ambient[1] == 0.25f);
    CHECK(s.light_words == 16 && s.lighting.diffuse_part == 1.0f && s.lighting.light[0].colour[2] == 0.75f);
    CHECK(s.lighting.light[0].point == 0.0f);
    {
        Rs64ModelGroup group;
        u32 model = 0;
        const Rs64ModelShape *shape = rs64_model_find(s.mark, &model, &group) ? rs64_model_lock(model) : NULL;

        CHECK(shape != NULL);
        if (shape != NULL) {
            CHECK(shape->vertices[1].ny == 1.0f);
            rs64_model_unlock();
        }
    }
    thing.mesh.flags |= 0x100000;
    CHECK(drawn().light_words == 0);
}

TEST(too_many_lights_leave_the_faces) {
    Seen s;
    int i;

    begin();
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x78);
    }
    for (i = 0; i <= RS64_MODEL_LIGHTS; i++) {
        ctx_lights[i].type = 1;
        ctx_lights[i].next = i < RS64_MODEL_LIGHTS ? &ctx_lights[i + 1] : NULL;
    }
    s = drawn();
    CHECK(s.marks == 0 && s.zero_marks == 1 && s.triangles == 6);
}

TEST(meshes_that_change_are_left_alone) {
    static const u32 flags[4] = {0x20, 0x40, 0x80, 0x100};
    int i;

    for (i = 0; i < 4; i++) {
        begin();
        thing.mesh.flags = flags[i];
        checkf(drawn().marks == 0, "mesh flag %x", flags[i]);
    }
    begin();
    make_face(1, 0x98);
    CHECK(drawn().marks == 0);
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x98);
    }
    begin();
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x98);
    }
    {
        Seen s = drawn();
        CHECK(s.marks == 1 && !s.culled_at_mark);
    }
}

TEST(see_through_faces_have_no_mark) {
    struct SceneMeshNode *node = (struct SceneMeshNode *)&thing.mesh;
    const Gfx *p;
    int i;

    begin();
    for (i = 0; i < FACES; i++) {
        make_face(i, 0x1A);
    }
    submitSceneNodeRender((f32[4][3]){{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 10}}, NULL, node, &ctx, 0);
    CHECK(node->dlA == NULL && node->dlB != NULL);
    for (p = node->dlB, i = 0; i < 20 && p->words.w0 >> 24 != 0xB8; i++, p++) {
        CHECK(p->words.w0 != RS64_MODEL_MARK);
    }
}

TEST(a_change_of_colour_removes_the_model) {
    Seen first;
    Seen later;

    begin();
    first = drawn();
    CHECK(first.marks == 1);
    rgba(&thing.face[1][5], 0xFF0000FFu);
    later = drawn();
    CHECK(later.marks == 0 && later.zero_marks == 1 && later.triangles == 6 && gone(first.mark));
    CHECK(drawn().marks == 0);
    rgba(&thing.face[1][5], 0xFF202020u);
    CHECK(drawn().marks == 0);
}

TEST(rewriting_a_kept_list_removes_the_model) {
    struct SceneMeshNode *node = (struct SceneMeshNode *)&thing.mesh;
    Seen s;

    begin();
    thing.mesh.flags = 8;
    s = drawn();
    CHECK(s.marks == 1 && !gone(s.mark) && (node->flags & 0x10));
    node->flags |= 0x20;
    renderLitTexturedMeshFaces(NULL, NULL, node, (intptr_t)&ctx);
    CHECK(gone(s.mark));
}

TEST(a_building_outlives_its_display_list) {
    static struct {
        struct meshdef1 mesh;
        u32 rest[16];
    } house;
    static struct meshdef1_prelude prelude;
    static struct object_entry object = {.object_name = "b_me1_hi"};
    u32 words[RS64_BUILDING_WORDS];

    prelude.meshdef0_count = 1;
    prelude.meshdef1_offsets_mostly[0] = &house.mesh;
    object.offs.hdr.meshdef1_prelude_offsets[0] = &prelude;
    rs64_buildings_loaded(&object, 1);
    rs64_buildings_set(1);
    rs64_buildings_latch();
    CHECK(rs64_building_words(&house.mesh, 0, words));
    rs64_mesh_forget(&house.mesh, sizeof(house.mesh));
    CHECK(rs64_building_words(&house.mesh, 0, words));
    rs64_mesh_forget(&house, sizeof(house));
    CHECK(!rs64_building_words(&house.mesh, 0, words));
    rs64_buildings_set(0);
    rs64_buildings_latch();
}

TEST(a_new_object_file_forgets_the_old_one) {
    Seen first;
    Seen second;

    begin();
    first = drawn();
    rs64_mesh_forget((u8 *)&thing + sizeof(thing), 64);
    CHECK(!gone(first.mark));
    rs64_mesh_forget(&thing, sizeof(thing));
    CHECK(gone(first.mark));
    rgba(&thing.face[1][5], 0xFF0000FFu);
    second = drawn();
    CHECK(second.marks == 1 && second.mark != first.mark);
    rs64_mesh_forget(&thing, sizeof(thing));
}

TEST(a_released_mesh_forgets_its_model) {
    Seen first;
    Seen second;

    begin();
    thing.mesh.flags = 8;
    first = drawn();
    enqueueMeshForDeferredRelease(&thing.mesh);
    gMeshReleaseQueueCount = 0;
    CHECK(gone(first.mark));
    rgba(&thing.face[1][5], 0xFF0000FFu);
    thing.mesh.flags = 8;
    second = drawn();
    CHECK(second.marks == 1 && second.mark != first.mark);
}

TEST(two_meshes_keep_their_own_models) {
    struct meshdef1 other;
    Seen first;
    Rs64CoverCounts counts;

    begin();
    first = drawn();
    other = thing.mesh;
    submitSceneNodeRender((f32[4][3]){{1}}, NULL, (struct SceneMeshNode *)&other, &ctx, 0);
    rs64_mesh_cover_counts(&counts);
    CHECK(counts.records == 2);
    rs64_mesh_uncover(&other);
    CHECK(!gone(first.mark));
    rs64_mesh_forget(&other, sizeof(other));
    rs64_mesh_forget(&thing, sizeof(thing));
    rs64_mesh_cover_counts(&counts);
    CHECK(counts.records == 0);
}
