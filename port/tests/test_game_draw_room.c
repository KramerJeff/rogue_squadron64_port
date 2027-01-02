#include "main/display_list_builder.c"

#include "game_config.h"

#include <stdio.h>
#include <string.h>

#include "rs64_test.h"

#define MATRICES 24
#define GUARD 16
#define CAMERAS 8
#define TABLE 0x200
#define COMMITS 0x206

RS64_ZERO_STUB(rs64_people_object);
RS64_ZERO_STUB(rs64_people_drawn);

static struct game_config boot;
struct game_config *gBootConfigPtr = &boot;
struct SceneMeshNode *gMeshCommitQueue[COMMITS];
u16 gMeshCommitCount;

static union {
    Gfx words[(MATRICES + GUARD) * 8];
    unsigned char bytes[(MATRICES + GUARD) * 64];
} matrices;
static struct DisplayListBuffer pool[8];
static unsigned char heap[0x100000] __attribute__((aligned(16)));
static u32 heap_used;
static u32 heap_size;
static struct DisplayListBuffer *evicted;

void *rs_malloc(u32 size, u16 flags UNUSED) {
    unsigned char *p = heap + heap_used;

    if (size > heap_size - heap_used) {
        return NULL;
    }
    heap_used += size;
    return p;
}

struct DisplayListBuffer *evictOldestMaterialNode(void) {
    struct DisplayListBuffer *chunk = evicted;

    evicted = NULL;
    return chunk;
}

void mat3x4Multiply(f32 (*a)[3], f32 (*b)[3], f32 (*out)[3]) {
    (void)a;
    memcpy(out, b, 12 * sizeof(f32));
}

RS64_ZERO_STUB(mat3x3InverseInto);

void convertMat3x4ToN64Mtx(Gfx *out, f32 (*in)[3]) {
    (void)in;
    memset(out, 1, 64);
}

static void fresh(u32 heap_bytes, int chunks) {
    int i;

    boot.memoryConfig.matrixBufferUnits = MATRICES;
    memset(&matrices, 0xEE, sizeof(matrices));
    memset(pool, 0, sizeof(pool));
    gFrameRenderState.frameIndex = 0;
    gFrameRenderState.renderFrame = 7;
    gFrameMtxBuffers[0] = matrices.words;
    gMtxBufferHead = matrices.words;
    gOrderedDrawCount = 0;
    gDepthDrawEntryCount = 0;
    gMeshCommitCount = 0;
    gRenderPassCount = 0;
    gDLChunkFreeList = NULL;
    for (i = 0; i < chunks; i++) {
        pool[i].next = NULL;
        heapFreeListInsert(&pool[i]);
    }
    evicted = NULL;
    heap_used = 0;
    heap_size = heap_bytes;
}

static void static_mesh(struct SceneMeshNode *mesh) {
    memset(mesh, 0, sizeof(*mesh));
    mesh->flags = 0x18;
    mesh->dlA = pool[0].displayList;
    mesh->dlB = pool[1].displayList;
}

static void draw(int nodes, struct SceneMeshNode *mesh) {
    static struct SceneGraphNode chain[2 * COMMITS];
    struct SceneRenderCtx ctx;
    f32 top[4][3] = {{0}};
    int i;

    memset(&ctx, 0, sizeof(ctx));
    memset(chain, 0, sizeof(chain));
    for (i = 0; i < nodes; i++) {
        chain[i].meshes = mesh;
        chain[i].next = i + 1 < nodes ? &chain[i + 1] : NULL;
    }
    traverseSceneGraphRecursive(chain, top, NULL, &ctx);
}

TEST(matrices_stop_before_the_end_of_the_buffer) {
    struct SceneMeshNode mesh;
    unsigned int i;

    fresh(sizeof(heap), 8);
    static_mesh(&mesh);
    draw(MATRICES + GUARD / 2, &mesh);
    checkf(gMtxBufferHead == matrices.words + (MATRICES - CAMERAS) * 8, "%d matrices are used, want %d",
           (int)(gMtxBufferHead - matrices.words) / 8, MATRICES - CAMERAS);
    checkf(gOrderedDrawCount == MATRICES - CAMERAS, "%d meshes are drawn", gOrderedDrawCount);
    for (i = MATRICES * 64; i < sizeof(matrices); i++) {
        checkf(matrices.bytes[i] == 0xEE, "byte %u past the buffer is written", i - MATRICES * 64);
    }
}

TEST(draw_tables_stop_before_their_end) {
    static struct DepthDrawEntry last;
    struct SceneMeshNode mesh;

    fresh(sizeof(heap), 8);
    static_mesh(&mesh);
    gOrderedDrawCount = TABLE - CAMERAS - 2;
    draw(4, &mesh);
    checkf(gOrderedDrawCount == TABLE - CAMERAS, "ordered draws stop at %d", gOrderedDrawCount);
    fresh(sizeof(heap), 8);
    gDepthDrawEntryCount = TABLE - 2;
    last = gDepthDrawEntries[TABLE - 1];
    draw(4, &mesh);
    checkf(gDepthDrawEntryCount == TABLE, "depth draws stop at %d", gDepthDrawEntryCount);
    check(memcmp(&last, &gDepthDrawEntries[TABLE - 1], sizeof(last)) != 0, "the last depth entry is still used");
}

TEST(the_commit_queue_stops_at_its_end) {
    struct SceneMeshNode mesh;
    struct SceneMeshNode copy;

    fresh(sizeof(heap), 8);
    static_mesh(&mesh);
    memset(&copy, 0, sizeof(copy));
    copy.flags = 4;
    copy.lod = &mesh;
    gMeshCommitCount = COMMITS - 2;
    draw(4, &copy);
    checkf(gMeshCommitCount == COMMITS, "commits stop at %d", gMeshCommitCount);
}

TEST(the_list_pool_grows_when_nothing_can_be_freed) {
    struct DisplayListBuffer *chunk;
    int i;

    fresh(sizeof(heap), 1);
    evicted = &pool[5];
    check(reclaimDisplayListChunk() == &pool[0], "the free list comes first");
    check(reclaimDisplayListChunk() == &pool[5] && heap_used == 0, "then the oldest material");
    for (i = 0; i < 200; i++) {
        chunk = reclaimDisplayListChunk();
        checkf(chunk != NULL && (unsigned char *)chunk >= heap && (unsigned char *)(chunk + 1) <= heap + heap_used,
               "chunk %d comes from the heap", i);
        memset(chunk, 0xAA, sizeof(*chunk));
    }
}

static struct UnlitMat *ground(int cells) {
    static struct UnlitMat list[4096];
    int i;

    for (i = 0; i < cells; i++) {
        list[i].next = i + 1 < cells ? &list[i + 1] : NULL;
    }
    return list;
}

TEST(a_mesh_is_drawn_only_when_its_lists_fit) {
    struct SceneMeshNode mesh;

    fresh(0, 8);
    static_mesh(&mesh);
    draw(1, &mesh);
    check(gOrderedDrawCount == 0, "no lists and no heap: a hole");
    fresh(sizeof(heap), 8);
    draw(1, &mesh);
    check(gOrderedDrawCount == 1 && heap_used > 0, "with heap room the pool grows and the mesh is drawn");
    check(rs64_mesh_room(NULL) && rs64_mesh_room(ground(2000)), "and has room for ground");
    checkf(countFreeDLChunkBytes() / (int)sizeof(struct DisplayListBuffer) >= 2000 / 3, "%d free bytes for 2000 cells",
           countFreeDLChunkBytes());
}
