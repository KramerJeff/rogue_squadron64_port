#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "game_config.h"
#include "levels.h"
#include "main/display_list_builder.h"
#include "main/main_heap.h"
#include "main/terrain_grid_raster.h"
#include "main/texture_loader.h"
#include "main/video_types.h"
#include "../far_props.h"
#include "../mission_hooks.h"
#include "draw_limits.h"

#define VIEW_CELLS 128
#define REFUSED 0x7E
#define FIRST_CELL 5
#define NONE 0xFFFF
#define MATRIX_WORDS 8
#define TILES 0x4000
#define DRAWS 0x200
#define SETTLE_FRAMES 60

struct CellView {
    unsigned short prev;
    unsigned short next;
    unsigned char pad04[0x14 - 4];
    unsigned short flags;
    unsigned char pad16[0x1C - 0x16];
    unsigned short texture;
    unsigned char pad1E[0x60 - 0x1E];
    unsigned short material;
    unsigned char pad62[0xD0 - 0x62];
};

struct TileView {
    unsigned short prev;
    unsigned short next;
    unsigned char pad04[8];
};

struct Limits {
    int cells_drawn, cells_busy, cells_refused, cells_wanted;
    int ordered, depth, commits, matrices;
    int chunks_used, chunks_frame, chunks_fixed, chunks_grown;
    int tiles_drawn, tiles_busy, tiles_missing;
    int shore;
    int heap_used;
    int stand_ins;
};

extern struct CellView *gGridCells;
extern s32 gGridCellCount;
extern struct TileView *gTerrainTexCache;
extern s32 gTerrainTexCacheSize;
extern s8 gTerrainViewMaxHeights[VIEW_CELLS][VIEW_CELLS];
extern s8 gTerrainViewMinHeights[VIEW_CELLS][VIEW_CELLS];
extern void *gTerrainViewCellNodes[VIEW_CELLS][VIEW_CELLS];
extern s32 gTerrainViewCellCountX;
extern s32 gTerrainViewCellCountZ;
extern struct DepthDrawEntry gDepthDrawEntries[DRAWS];
extern struct MaterialPoolEntry **gTextureMaterialLists;
extern u16 gTextureSlotCount;
extern u16 gMeshCommitCount;
extern Gfx *gMtxBufferHead;
extern Gfx *gFrameMtxBuffers[2];
extern struct DisplayListBuffer *gFrameDLChunkHeads[2];
extern struct DisplayListBuffer *gFrameVtxChunks[2];
extern struct DisplayListBuffer *gFrameColChunks[2];
extern struct DisplayListBuffer *gFramePatchChunks[2];
extern struct DisplayListBuffer *gFrameFaceRefChunks[2];
extern s32 gWaterBlendCountMax;

struct OrderedView {
    u32 dl, mtx;
    uintptr_t node;
};
extern struct OrderedView gOrderedDrawDl[DRAWS];

static struct Limits peak;
static void (*next_hook)(int frame);
static int started;

static int count_cells(int list) {
    int n = 0;
    int at;

    for (at = gGridCells[list].next; at != NONE; at = gGridCells[at].next) {
        n++;
    }
    return n;
}

static int count_tiles(int list) {
    int n = 0;
    int at;

    for (at = gTerrainTexCache[list].next; at != NONE; at = gTerrainTexCache[at].next) {
        n++;
    }
    return n;
}

static void read_ground(struct Limits *now) {
    static unsigned char seen[TILES];
    int row, col, at;

    for (row = 0; row < gTerrainViewCellCountZ; row++) {
        for (col = 0; col < gTerrainViewCellCountX; col++) {
            if (gTerrainViewCellNodes[row][col] != NULL) {
                now->cells_drawn++;
            } else if (gTerrainViewMaxHeights[row][col] == REFUSED && gTerrainViewMinHeights[row][col] == REFUSED) {
                now->cells_refused++;
            }
        }
    }
    now->cells_busy = count_cells(0) + count_cells(1) + count_cells(2);
    now->cells_wanted = now->cells_busy + now->cells_refused;
    __builtin_memset(seen, 0, sizeof(seen));
    for (at = gGridCells[0].next; at != NONE; at = gGridCells[at].next) {
        if (gGridCells[at].texture == NONE) {
            continue;
        }
        if (!seen[gGridCells[at].texture % TILES]) {
            seen[gGridCells[at].texture % TILES] = 1;
            now->tiles_drawn++;
        }
        now->tiles_missing += gGridCells[at].material == 0;
    }
    if (gTerrainTexCache != NULL && gTerrainTexCacheSize > FIRST_CELL) {
        now->tiles_busy = count_tiles(0) + count_tiles(1) + count_tiles(2);
    }
}

static int chain(const struct DisplayListBuffer *chunk) {
    int n = 0;

    for (; chunk != NULL; chunk = chunk->next) {
        n++;
    }
    return n;
}

static int ordered_draws(void) {
    int n = 0;

    for (; n < DRAWS && gOrderedDrawDl[n].dl != 0; n++) {
        gOrderedDrawDl[n].dl = 0;
    }
    return n;
}

static int depth_draws(void) {
    int n = 0;

    for (; n < DRAWS && gDepthDrawEntries[n].dl != NULL; n++) {
        gDepthDrawEntries[n].dl = NULL;
    }
    return n;
}

static int spare_material_chunks(void) {
    int n = 0;
    int slot;

    for (slot = 0; slot < gTextureSlotCount; slot++) {
        const struct MaterialPoolEntry *node = gTextureMaterialLists[slot];

        for (; node != NULL; node = node->next) {
            n += node->age != 0 ? chain(node->dl) : 0;
        }
    }
    return n;
}

static int pool_chunks(void) {
    return (int)(gBootConfigPtr->memoryConfig.dlPoolSize / sizeof(struct DisplayListBuffer));
}

static struct Limits read_limits(void) {
    struct Limits now;
    int i;

    __builtin_memset(&now, 0, sizeof(now));
    now.ordered = ordered_draws();
    now.depth = depth_draws();
    now.commits = gMeshCommitCount;
    now.stand_ins = rs64_far_props_shown();
    now.matrices = (int)(gMtxBufferHead - gFrameMtxBuffers[gFrameRenderState.frameIndex ^ 1]) / MATRIX_WORDS;
    now.shore = gWaterBlendCountMax;
    now.heap_used = (int)(rs64_rdram_end() - rs64_rdram_base() - getTotalFreeHeapSize());
    now.chunks_grown = rs64_chunks_grown();
    now.chunks_used = pool_chunks() + now.chunks_grown - countFreeDLChunkBytes() / (int)sizeof(struct DisplayListBuffer);
    now.chunks_fixed = now.chunks_used - spare_material_chunks();
    for (i = 0; i < 2; i++) {
        now.chunks_frame += chain(gFrameDLChunkHeads[i]) + chain(gFrameVtxChunks[i]) + chain(gFrameColChunks[i]) +
                            chain(gFramePatchChunks[i]) + chain(gFrameFaceRefChunks[i]);
    }
    if (gCurrentLevel != LEVEL_TALORAAN && gGridCells != NULL) {
        read_ground(&now);
    }
    return now;
}

static void raise_peak(struct Limits *most, const struct Limits *now) {
    int *a = (int *)most;
    const int *b = (const int *)now;
    size_t i;

    for (i = 0; i < sizeof(*most) / sizeof(int); i++) {
        a[i] = b[i] > a[i] ? b[i] : a[i];
    }
}

static void mission_step(int frame) {
    struct Limits now = read_limits();

    if (frame < SETTLE_FRAMES) {
        now.tiles_missing = 0;
    }
    if (started) {
        raise_peak(&peak, &now);
    }
    started = 1;
    if (next_hook != NULL) {
        next_hook(frame);
    }
}

static void report(void) {
    fprintf(stderr, "limits: cells drawn %d busy %d refused %d wanted %d of %d\n", peak.cells_drawn, peak.cells_busy,
            peak.cells_refused, peak.cells_wanted, (int)gGridCellCount - FIRST_CELL);
    fprintf(stderr, "limits: ordered %d depth %d commits %d matrices %d of %u\n", peak.ordered, peak.depth, peak.commits,
            peak.matrices, (unsigned)gBootConfigPtr->memoryConfig.matrixBufferUnits);
    fprintf(stderr, "limits: list chunks used %d cannot be freed %d by frames %d of %d and %d more\n", peak.chunks_used,
            peak.chunks_fixed, peak.chunks_frame, pool_chunks(), peak.chunks_grown);
    fprintf(stderr, "limits: ground tiles drawn %d busy %d missing %d of %d\n", peak.tiles_drawn, peak.tiles_busy,
            peak.tiles_missing, (int)gTerrainTexCacheSize - FIRST_CELL);
    fprintf(stderr, "limits: shore cells %d, heap %d KiB of %d\n", peak.shore, peak.heap_used / 1024,
            (int)(rs64_rdram_end() - rs64_rdram_base()) / 1024);
    fprintf(stderr, "limits: stand-ins %d\n", peak.stand_ins);
}

void rs64_draw_limits_install(void) {
    const char *v = getenv("RS64_DRAW_LIMITS");

    if (v == NULL || v[0] != '1' || v[1] != '\0') {
        return;
    }
    next_hook = rs64_mission_step_hook;
    rs64_mission_step_hook = mission_step;
    atexit(report);
}
