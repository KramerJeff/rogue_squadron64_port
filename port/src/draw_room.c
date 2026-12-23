#include "rs64_game_prelude.h"
#include "common.h"
#include "game_config.h"
#include "main/display_list_builder.h"
#include "main/main_heap.h"
#include "main/video_types.h"
#include "draw_room.h"

#define TABLE 0x200
#define COMMITS 0x206
#define CAMERAS 8
#define MATRIX 8
#define MESH_CHUNKS 128
#define CELLS_PER_CHUNK 3
#define GROW_CHUNKS 64

extern s32 gOrderedDrawCount;
extern s32 gDepthDrawEntryCount;
extern u16 gMeshCommitCount;
extern Gfx *gMtxBufferHead;
extern Gfx *gFrameMtxBuffers[2];
extern struct DisplayListBuffer *gDLChunkFreeList;

static int grown;

struct DisplayListBuffer *rs64_grow_chunks(int count) {
    struct DisplayListBuffer *block;
    int i;

    if (count < GROW_CHUNKS) {
        count = GROW_CHUNKS;
    }
    block = rs_malloc(count * sizeof(*block), 0);
    if (block == NULL) {
        return NULL;
    }
    for (i = 0; i < count; i++) {
        block[i].prev = i > 0 ? &block[i - 1] : NULL;
        block[i].next = i + 1 < count ? &block[i + 1] : NULL;
    }
    grown += count;
    return block;
}

int rs64_chunks_grown(void) {
    return grown;
}

static int chunk_room(int count) {
    const struct DisplayListBuffer *chunk;
    struct DisplayListBuffer *more;

    for (chunk = gDLChunkFreeList; chunk != NULL && count > 0; chunk = chunk->next) {
        count--;
    }
    if (count == 0) {
        return 1;
    }
    more = rs64_grow_chunks(count);
    heapFreeListInsert(more);
    return more != NULL;
}

int rs64_mesh_room(const void *ground) {
    int cells = 0;

    for (; ground != NULL; ground = *(void *const *)ground) {
        cells++;
    }
    return gOrderedDrawCount < TABLE - CAMERAS && gDepthDrawEntryCount < TABLE && gMeshCommitCount < COMMITS &&
           chunk_room(MESH_CHUNKS + cells / CELLS_PER_CHUNK);
}

int rs64_matrix_room(void) {
    const Gfx *end = gFrameMtxBuffers[gFrameRenderState.frameIndex] + gBootConfigPtr->memoryConfig.matrixBufferUnits * MATRIX;

    return gMtxBufferHead + (CAMERAS + 1) * MATRIX <= end;
}
