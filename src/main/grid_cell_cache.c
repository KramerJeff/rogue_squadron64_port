// The pool of terrain grid cells and the streamed terrain texture cache.
// gGridCells (struct GridCellNode, the same 0xB8 record as GridCell in grid_cell_mesh.c) is kept in LRU lists;
// getGridCellValueAt / clampGridCellLookup hand out the cell for a map position (clones for positions past the
// edge), and touchGridCell marks a cell used and makes sure its texture is in the cache. The cache
// (gTerrainTexCache, "ltex_cache_%d" textures) is filled from "level/tex" by terrainTextureLoaderWorker, a service
// worker fed with gTerrainTexLoadRequests. Set up by allocAndInitGridCellArray and loadLevelTextureCache.
#include "PR/ultratypes.h"
#include "PR/os.h"
#include "main/asset_dma_manifest.h"
#include "common.h"
#include "PR/ultratypes.h"
#include "PR/os_thread.h"
#include "common_types.h"

struct TerrainTexCacheEntry {
    u16 prev;       /* 0x00 */
    u16 next;       /* 0x02 */
    u16 materialId; /* 0x04 */
    u16 tlutId;     /* 0x06 */
    u16 texMapSlot; /* 0x08: the texture map word (index * 2) it holds, 0xFFFF for none */
    u8 isLoaded;    /* 0x0A */
    u8 pad0B;
}; // size = 0xC

/* TerrainTexCacheEntry as the loader worker sees it */
struct TerrainTexCacheRef {
    u8 unk00[4];
    u16 materialId;     /* 0x04 */
    u16 tlutId;         /* 0x06 */
    u8 unk08[2];
    u8 isLoaded;        /* 0x0A */
};

struct TerrainTexLoadRequest {
    u8 unk00[offsetof(struct ServiceMessage, senderId)];
    struct TerrainTexCacheRef *texture; /* 0x14 */
    s32 index;                     /* 0x18: texture index in level/tex (0x820 bytes each) */
    u8 busySlot;                   /* 0x1C */
}; // size = 0x20

struct GridCellNode;

s32 gGridCellCount;
struct TerrainTexCacheEntry *gTerrainTexCache;
u8 D_main_bss_80137618[8];
struct TerrainTexLoadRequest gTerrainTexLoadRequests[0x20];
u8 gTerrainTexLoadBusy[0x20];
OSId gTerrainTexLoaderWorker;
s32 gTerrainTexCacheSize;
void *gLevelTexAsset;
u16 *gGridNormalBlockStack;
u8 (*gGridLitColorBufsFrame)[100];
void *gGridCellNormals;
u16 gGridNormalBlockStackCount;
struct GridCellNode *gGridCells;
s32 gGridLitColorBufCount;
void *gGridLitColorBufs[2];
s32 gGridNormalBlockCount;
s32 gGridLitColorBufsLeft;



#include "main/main_heap.h"
#include "main/grid_cell_cache.h"
#include "main/service_workers.h"
#include "PR/os.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/texture_loader.h"
#include "main/terrain_grid_raster.h"
#include "hmp.h"

s32 gTerrainTexLoadCount = 0;
u32 D_main_8009DED4[3] = { 0x03E00008, 0x00000000, 0x27BDFFF8 };

/* Doubly linked cell lists: entry 2 heads the list that is moved onto entry 4 (the free list). */
struct GridCellNode {
    u16 prev;       /* 0x00 */
    u16 next;       /* 0x02 */
    u16 clonePrev;   /* 0x04: chain of the clones of a cell, for positions past the map edge */
    u16 cloneNext;   /* 0x06 */
    u16 cloneSource; /* 0x08: for a clone (flag 0x20), the cell it copies */
    union {
        u16 normalBlocks[6]; /* 0x0A: normalBlocks[0..4] (gGridCellNormals blocks); [5] is s.flags */
        struct {
            u16 pad[5];
            u16 flags;  /* 0x14 */
        } s;
    } u;
    u16 index;      /* 0x16 */
    s16 col;        /* 0x18 */
    s16 row;        /* 0x1A */
    u16 texMapEntry; /* 0x1C: texture map entry of the tile, 0xFFFF for none */
    u16 linkNode;    /* 0x1E: gDoublyLinkedNodePool12 node, 0xFFFF for none */
    void *faceLinks[2];
    s16 facePos[3];
    s16 facePad;
    u8 unk30[5];    /* 0x30: [0] is the level of detail (GridCell.lod) */
    u8 unk35;       /* 0x35 */
    u16 unk36[5];   /* 0x36 */
    s16 unk40;      /* 0x40 */
    s16 unk42;      /* 0x42 */
    s8 *heights;     /* 0x44: the tile's height_values */
    void *colors;    /* 0x48: the vertex colours drawn */
    u16 materialId;  /* 0x4C: the cache texture of the tile */
    u16 unk4E;      /* 0x4E */
    f32 centerHeight; /* 0x50: middle of the tile's height range, world units */
    struct {
        u8 r;
        u8 g;
        u8 b;
        u8 a;
    } litColors[25]; /* 0x54 */
}; // size = 0xB8

/* Scratch block loadLevelTextureCache builds its placeholder textures in. */
struct LevelTexCache {
    struct texture_entry tex;  /* 0x0000 */
    struct material_entry mat; /* 0x0034 */
    u8 pixels[0x1000];         /* 0x0058 */
    u8 palette[0x314];         /* 0x1058 */
}; // size = 0x136C


void allocAndInitGridCellArray(s32 count) {
    s32 i;
    s32 j;
    struct GridCellNode *cell;
    struct GridCellNode *head;
    void *buf;

    /* The loops write through the globals rather than through locals: gcc hoists the global loads
       out of the loops and then reuses the stored value, which is what gives the target's registers. */
    gGridCells = rs_malloc(count * sizeof(struct GridCellNode), 0);
    gGridCellCount = count;
    for (i = 0; i < count; i++) {
        gGridCells[i].index = i;
    }
    for (i = 5; i < count; i++) {
        cell = &gGridCells[i];
        cell->prev = i - 1;
        cell->next = i + 1;
        cell->linkNode = 0xFFFF;
        cell->clonePrev = 0xFFFF;
        cell->cloneNext = 0xFFFF;
        cell->cloneSource = 0xFFFF;
        cell->colors = &cell->litColors[0];
        cell->unk35 = 0;
        cell->unk4E = 0;
        cell->unk40 = 5;
        cell->unk42 = 0x80;
        for (j = 24; j >= 0; j--) {
            cell->litColors[j].a = 0xFF;
        }
        cell->u.normalBlocks[4] = 0;
        cell->u.normalBlocks[3] = 0;
        cell->u.normalBlocks[2] = 0;
        cell->u.normalBlocks[1] = 0;
        cell->u.normalBlocks[0] = 0;
    }
    head = gGridCells;
    head[5].prev = 3;
    head[count - 1].next = 4;
    for (i = 0; i < 3; i++) {
        head[i].next = 0xFFFF;
        head[i].prev = 0xFFFF;
        head[i].clonePrev = 0xFFFF;
        head[i].cloneNext = 0xFFFF;
        head[i].cloneSource = 0xFFFF;
    }
    cell = &gGridCells[3];
    gGridNormalBlockCount = count * 2;
    cell->next = 5;
    gGridCells[3].prev = 0xFFFF;
    cell->clonePrev = 0xFFFF;
    cell->cloneNext = 0xFFFF;
    cell->cloneSource = 0xFFFF;
    cell = &gGridCells[4];
    gGridCells[4].prev = count - 1;
    cell->next = 0xFFFF;
    cell->clonePrev = 0xFFFF;
    cell->cloneNext = 0xFFFF;
    cell->cloneSource = 0xFFFF;
    gGridCellNormals = rs_malloc((count * 8 + count * 2 + 1) * 12, 0);
    gGridNormalBlockStack = rs_malloc(gGridNormalBlockCount * 2, 0);
    for (i = 0; i < gGridNormalBlockCount; i++) {
        gGridNormalBlockStack[i] = i * 5 + 1;
    }
    gGridNormalBlockStackCount = (u16)gGridNormalBlockCount;
    gGridLitColorBufCount = count / 10;
    buf = rs_malloc(gGridLitColorBufCount * 200, 0);
    gGridLitColorBufs[0] = buf;
    gGridLitColorBufs[1] = (u8 *)buf + gGridLitColorBufCount * 100;
}

int sprintf(char *, const char *, ...);
void rs_free(void *);
void terrainTextureLoaderWorker(OSId *workerId);

void loadLevelTextureCache(s32 reservedBytes) {
    struct LevelTexCache *cache;
    s32 i;
    struct TerrainTexCacheEntry *node;
    struct TerrainTexCacheEntry *entries;
    struct TerrainTexCacheEntry *tail;

    gTerrainTexCacheSize = (u32)(getTextureArenaFreeBytes() - reservedBytes) / 0x840 + 4;
    gTerrainTexCache = rs_malloc(gTerrainTexCacheSize * sizeof(struct TerrainTexCacheEntry), 0);
    for (i = 5; i < gTerrainTexCacheSize; i++) {
        entries = gTerrainTexCache;
        entries[i].prev = i - 1;
        entries[i].next = i + 1;
    }
    gTerrainTexCache[5].prev = 3;
    gTerrainTexCache[gTerrainTexCacheSize - 1].next = 4;
    node = gTerrainTexCache;
    for (i = 0; i < 3; i++) {
        node->next = 0xFFFF;
        node->prev = 0xFFFF;
        node++;
    }
    tail = gTerrainTexCache;
    tail[3].prev = 0xFFFF;
    tail[3].next = 5;
    tail[4].prev = (u16)gTerrainTexCacheSize - 1;
    tail[4].next = 0xFFFF;
    cache = rs_malloc(sizeof(struct LevelTexCache), 0);
    /* Counts up: loop.c reverses this loop and must then strength-reduce the address (the target
       counts down with the pointer in v0); a count-down loop leaves the address giv "not worth while". */
    for (i = 0; i < 0x1000; i++) {
        cache->pixels[i] = i;
    }
    for (i = 0; i < 0x100; i++) {
        cache->palette[i * 3] = cache->palette[i * 3 + 1] = cache->palette[i * 3 + 2] = i << 4;
    }
    cache->mat.material_type = 1;
    cache->mat.alwaysa = 1;
    cache->tex.one = 1;
    cache->tex.pixel_offsets[0] = cache->pixels;
    cache->tex.height = 0x40;
    cache->tex.width = 0x40;
    cache->tex.flags_type = 0x20;
    cache->tex.plte_offset = cache->palette;
    cache->mat.zero = 0;
    cache->tex.texture_name_offset = cache->mat.material_name;
    cache->mat.misc_float = 0.2f;
    cache->mat.one = 1.0f;
    for (i = 5; i < gTerrainTexCacheSize; i++) {
        sprintf(cache->mat.material_name, "ltex_cache_%d", (int)i);
        gTerrainTexCache[i].materialId = registerHmtTextureInTable(&cache->mat, &cache->tex, 0);
        gTerrainTexCache[i].tlutId = getMaterialTlutSlot(gTerrainTexCache[i].materialId);
        gTerrainTexCache[i].texMapSlot = 0xFFFF;
    }
    rs_free(cache);
    gLevelTexAsset = (void *)findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, "level/tex", 0);
    for (i = 0; i < 0x20; i++) {
        gTerrainTexLoadBusy[i] = 0;
        gTerrainTexLoadRequests[i].busySlot = i;
    }
    gTerrainTexLoaderWorker = registerServiceWorker(0x42, 0x800, 10, terrainTextureLoaderWorker);
    startServiceWorker(gTerrainTexLoaderWorker);
    getTextureArenaFreeBytes();
}

/* Entries 3 and 4 are list heads, 5.. are chained. */
void resetTerrainTextureCacheLists(void) {
    s32 i;
    struct TerrainTexCacheEntry *node;
    struct TerrainTexCacheEntry *entries;
    struct TerrainTexCacheEntry *tail;

    for (i = 5; i < gTerrainTexCacheSize; i++) {
        entries = gTerrainTexCache;
        entries[i].prev = i - 1;
        entries[i].next = i + 1;
    }
    gTerrainTexCache[5].prev = 3;
    gTerrainTexCache[gTerrainTexCacheSize - 1].next = 4;
    node = gTerrainTexCache;
    for (i = 0; i < 3; i++) {
        node->next = 0xFFFF;
        node->prev = 0xFFFF;
        node++;
    }
    tail = gTerrainTexCache;
    tail[3].prev = 0xFFFF;
    tail[3].next = 5;
    tail[4].prev = (u16)gTerrainTexCacheSize - 1;
    tail[4].next = 0xFFFF;
}

extern struct hmp_related_linked_list *gDoublyLinkedNodePool12;
extern u16 gDoublyLinkedNodePool12FreeHead;
struct GridCellNode *clampGridCellLookup(s32, s32);

/* Returns a cell for an in-range (col, row); out of range goes to clampGridCellLookup. With mode set, the
   cell already registered for that map entry is returned. Otherwise a cell is taken from the list headed by
   entry 3, released from what it held before, and set up for the new position. The `& 0x1FFF) == 0xFFFF`
   test can never be true; it is in the original. */
struct GridCellNode *getGridCellValueAt(s32 col, s32 row, s32 mode) {
    s32 idx;
    s32 entryIdx;
    s32 link;
    u16 i;
    struct GridCellNode *cells;
    struct GridCellNode *cell;
    struct hmp_tile *tile;

    if (col < 0 || col >= gLevelTerrain.width || row < 0 || row >= gLevelTerrain.height) {
        return clampGridCellLookup(col, row);
    }
    idx = col + row * gLevelTerrain.width;
    i = gLevelTerrain.cellListHeads[idx];
    entryIdx = i;
    if (entryIdx != 0xFFFF && (i & 0x8000) && mode) {
        return (struct GridCellNode *)gDoublyLinkedNodePool12[entryIdx & 0x7FFF].payload;
    }
    if ((u16)(gLevelTerrain.tile_indices[idx] & 0x1FFF) == 0xFFFF) {
        return NULL;
    }
    cells = gGridCells;
    cell = &cells[cells[3].next];
    while (cell->cloneNext != 0xFFFF && cell->cloneSource == 0xFFFF) {
        cell = &gGridCells[cell->next];
    }
    if (cell->index == 4 || gDoublyLinkedNodePool12FreeHead == 0xFFFF) {
        return NULL;
    }
    if (cell->linkNode != 0xFFFF) {
        if (cell->u.s.flags & 0x20) {
            link = cell->clonePrev;
            if (link != 0xFFFF) {
                gGridCells[link].cloneNext = cell->cloneNext;
            }
            link = cell->cloneNext;
            if (link != 0xFFFF) {
                gGridCells[link].clonePrev = cell->clonePrev;
            }
            for (i = 0; i < 5; i++) {
                cell->u.normalBlocks[i] = 0;
            }
        } else {
            i = cell->linkNode;
            if (gDoublyLinkedNodePool12[i].prev != 0xFFFF) {
                gDoublyLinkedNodePool12[gDoublyLinkedNodePool12[i].prev].next = gDoublyLinkedNodePool12[i].next;
            } else {
                gLevelTerrain.cellListHeads[cell->col + cell->row * gLevelTerrain.width] = gDoublyLinkedNodePool12[i].next;
            }
            if (gDoublyLinkedNodePool12[i].next != 0xFFFF) {
                gDoublyLinkedNodePool12[gDoublyLinkedNodePool12[i].next].prev = gDoublyLinkedNodePool12[i].prev;
            }
            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = i;
            gDoublyLinkedNodePool12[i].next = gDoublyLinkedNodePool12FreeHead;
            gDoublyLinkedNodePool12FreeHead = i;
            if (!(cell->u.s.flags & 0x40)) {
                i = 0;
                if (cell->u.normalBlocks[0] != 0) {
                    /* needed to match: the block-scoped local keeps gcc from rotating this loop (exit test
                       stays at the top), and the second exit is a goto to done so that the back jump is
                       not inverted */
                    for (;;) {
                        u16 slot;

                        if (i >= 5) {
                            break;
                        }
                        slot = gGridNormalBlockStackCount++;
                        gGridNormalBlockStack[slot] = cell->u.normalBlocks[i];
                        cell->u.normalBlocks[i] = 0;
                        i++;
                        /* at i == 5 this reads the flags word, as the original does */
                        if (cell->u.normalBlocks[i] == 0) {
                            goto done;
                        }
                    }
                }
            } else {
                for (i = 0; i < 5; i++) {
                    cell->u.normalBlocks[i] = 0;
                }
            }
        }
done:
        cell->linkNode = 0xFFFF;
    }
    cell->col = col;
    cell->row = row;
    tile = &gLevelTerrain.tiles[gLevelTerrain.tile_indices[idx] & 0x1FFF];
    cell->centerHeight = (tile->min_height + (tile->max_height - tile->min_height) * 0.5f) * gLevelTerrain.heightScale *
                  0.00390625f * 0.5f;
    cell->u.s.flags = 3;
    return cell;
}

/* Clamps (col, row) into the height map and returns the cell for it, creating it when missing. As in the
   original, an in-range col with row >= 0 always clamps y to the last row. gLevelTerrain.height is
   gLevelTerrain.height; the asm names it separately. */
struct GridCellNode *clampGridCellLookup(s32 col, s32 row) {
    s32 x;
    s32 y;
    s32 lim;
    s32 entryIdx;
    s32 inRange;
    s32 cur;
    u16 entry;
    struct GridCellNode *head;
    struct GridCellNode *cell UB_INIT(0);

    if (col < 0) {
        /* needed to match: the do-while (0) makes flow weight the references inside it as loop
           references, which gives row a higher allocation priority than col (row s3, col s4) */
        do {
            x = 0;
            if (row >= 0) {
                lim = gLevelTerrain.height;
                y = row;
                goto clampY;
            }
        } while (0);
        y = 0;
        goto done;
    }
    inRange = col < gLevelTerrain.width;
    if (!inRange) {
        x = gLevelTerrain.width - 1;
        if (row >= 0) {
            lim = gLevelTerrain.height;
            y = row;
clampY:
            if (row >= lim) {
                y = lim - 1;
            }
        } else {
            y = 0;
        }
    } else if (row < 0) {
        x = 0;
        if (col >= 0) {
            x = col;
            if (!inRange) {
                x = gLevelTerrain.width - 1;
            }
        }
        y = 0;
    } else {
        x = 0;
        if (col >= 0) {
            x = col;
            if (!inRange) {
                x = gLevelTerrain.width - 1;
            }
        }
        y = gLevelTerrain.height - 1;
    }
done:
    entry = gLevelTerrain.cellListHeads[x + y * gLevelTerrain.width];
    entryIdx = entry;
    if (entryIdx != 0xFFFF && (entry & 0x8000)) {
        head = (struct GridCellNode *)gDoublyLinkedNodePool12[entryIdx & 0x7FFF].payload;
        cur = head->cloneNext;
        while (cur != 0xFFFF) {
            cell = &gGridCells[(u16)cur];
            if (cell->col == col && cell->row == row) {
                break;
            }
            cur = cell->cloneNext;
        }
        if (cur != 0xFFFF) {
            return cell;
        }
        touchGridCell(head, 1.0f);
        cell = getGridCellValueAt(x, y, 0);
        if (cell == NULL) {
            return NULL;
        }
        cell->col = col;
        cell->row = row;
        cell->u.s.flags |= 0x20;
        cell->cloneNext = head->cloneNext;
        if (cell->cloneNext != 0xFFFF) {
            gGridCells[head->cloneNext].clonePrev = cell->index;
        }
        /* needed to match: the do-while (0) keeps the scheduler from moving the return value copy
           (move v0,a1) above these stores */
        do {
            cell->cloneSource = head->index;
            cell->clonePrev = cell->cloneSource;
            head->cloneNext = cell->index;
        } while (0);
        return cell;
    }
    head = getGridCellValueAt(x, y, 1);
    if (head == NULL) {
        return NULL;
    }
    touchGridCell(head, 1.0f);
    return clampGridCellLookup(col, row);
}


void touchGridCell(struct GridCellNode *cell, f32 dist) {
    u32 i;
    u16 slot;
    u16 entry;
    u16 tileIdx;
    s32 e;
    s32 nx;
    s32 pv;
    s32 ent;
    struct GridCellNode *cells;
    struct GridCellNode *pool;
    struct GridCellNode *link;
    struct TerrainTexCacheEntry *cacheEntry;
    struct hmp_tile *tile;
    u16 *map;
    u16 *tex;
    struct hmp_context *ctx;
    s32 ofs;

    if (dist < 0.8f) {
        if (cell->prev == 3) {
            return;
        }
        if (dist < 0.5f) {
            return;
        }
    }
    if (cell->linkNode != 0xFFFF) {
        if (cell->next != 0xFFFF) {
            gGridCells[cell->next].prev = cell->prev;
        }
        cells = gGridCells;
        cells[cell->prev].next = cell->next;
        cell->next = cells[0].next;
        if (cell->next != 0xFFFF) {
            cells[cell->next].prev = cell->index;
        }
        cell->prev = 0;
        gGridCells[0].next = cell->index;
        if (cell->u.s.flags & 0x20) {
            touchGridCell(&gGridCells[cell->cloneSource], 1.0f);
        }
    } else {
        i = cell->col + cell->row * gLevelTerrain.width;
        pool = gGridCells;
        slot = gDoublyLinkedNodePool12FreeHead;
        pool[cell->next].prev = cell->prev;
        pool[cell->prev].next = cell->next;
        cell->next = pool[0].next;
        if (cell->next != 0xFFFF) {
            pool[cell->next].prev = cell->index;
        }
        cell->prev = 0;
        gGridCells[0].next = cell->index;
        if (cell->u.s.flags & 0x20) {
            link = &gGridCells[cell->cloneSource];
            i = link->col + link->row * gLevelTerrain.width;
            cell->linkNode = link->linkNode;
            touchGridCell(link, 1.0f);
        } else {
            cell->cloneSource = 0xFFFF;
            cell->cloneNext = 0xFFFF;
            cell->clonePrev = 0xFFFF;
            nx = gDoublyLinkedNodePool12[slot].next;
            if (nx != 0xFFFF) {
                gDoublyLinkedNodePool12[nx].prev = gDoublyLinkedNodePool12[slot].prev;
            }
            pv = gDoublyLinkedNodePool12[slot].prev;
            if (pv != 0xFFFF) {
                gDoublyLinkedNodePool12[pv].next = gDoublyLinkedNodePool12[slot].next;
            } else {
                gDoublyLinkedNodePool12FreeHead = gDoublyLinkedNodePool12[slot].next;
            }
            gDoublyLinkedNodePool12[slot].next = gLevelTerrain.cellListHeads[i];
            if (gDoublyLinkedNodePool12[slot].next != 0xFFFF) {
                gDoublyLinkedNodePool12[gLevelTerrain.cellListHeads[i]].prev = slot;
            }
            gDoublyLinkedNodePool12[slot].prev = 0xFFFF;
            gDoublyLinkedNodePool12[slot].kind = 0;
            do {
                gDoublyLinkedNodePool12[slot].cellIndex = i;
            } while (0);
            gLevelTerrain.cellListHeads[i] = slot | 0x8000;
            gDoublyLinkedNodePool12[slot].payload = (u32)cell;
            cell->linkNode = slot;
        }
        do {
            /* integer address arithmetic: ofs holds the tile offset here and the tex entry address below; sharing
               one variable gives the later address the a2 preference this one has */
            ofs = i * 2;
            tileIdx = *(u16 *)(ofs + (s32)gLevelTerrain.tile_indices);
        } while (0);
        tile = &gLevelTerrain.tiles[tileIdx & 0x1FFF];
        if (tileIdx & 0x8000) {
            cell->u.s.flags |= 4;
        }
        if (*(u16 *)(ofs + (s32)gLevelTerrain.tile_indices) & 0x4000) {
            cell->u.s.flags |= 8;
        }
        if (tile->flags & 8) {
            cell->u.s.flags |= 0x40;
        }
        if (tile->flags & 0x10) {
            cell->u.s.flags |= 0x80;
        }
        cell->heights = tile->height_values;
        cell->unk30[4] = 0;
        cell->unk30[3] = 0;
        cell->unk30[2] = 0;
        cell->unk30[1] = 0;
        cell->unk30[0] = 0;
        cell->unk36[4] = 0;
        cell->unk36[3] = 0;
        cell->unk36[2] = 0;
        cell->unk36[1] = 0;
        cell->unk36[0] = 0;
        cell->litColors[0].a = 1;
        cell->materialId = 0;
        cell->texMapEntry = tile->texmap_idx;
    }
    /* the shift is done before the return check and copied after it (target: a1, then move t1,a1); holding it in tex shares tex's pseudo */
    tex = (u16 *)(cell->texMapEntry << 1);
    if (cell->texMapEntry == 0xFFFF) {
        return;
    }
    slot = (s32)tex;
    ctx = &gLevelTerrain;
    // TODO(revisit): owner-approved dead-code trick (2026-12-03): a dead store behind a NULL check on tex.
    // flow deletes the store (nx is reassigned below) and jump2 the empty branch, but the test keeps the shift
    // in tex live past ctx's birth, which keeps ctx out of a1 so that it takes t2.
    if (tex == NULL) {
        nx = 0;
    }
    ofs = slot * 2 + (s32)ctx->tex_pointer;
    nx = *(u16 *)ofs;
    if (nx & 0x8000) {
        *(u16 *)ofs = nx | 0x4000;
        tex = (u16 *)ctx->tex_pointer;
        slot = (tex[slot] & 0x3FFF) << 1;
        ent = tex[slot | 1];
        /* compiled-out macro: the do-while doubles the weight of the 0xFFFF constant's refs, so it is allocated
           before ctx and takes t0 */
        do {
            if (ent != 0xFFFF) {
                cacheEntry = &gTerrainTexCache[ent & 0x3FFF];
                if (cacheEntry->isLoaded) {
                    tex[(cell->texMapEntry << 1) | 1] = cacheEntry->materialId;
                }
            }
        } while (0);
    }
    map = (u16 *)gLevelTerrain.tex_pointer;
    entry = map[(u16)(slot | 1)];
    e = entry;
    if (e != 0xFFFF) {
        cacheEntry = &gTerrainTexCache[e & 0x3FFF];
        if (!cacheEntry->isLoaded) {
            return;
        }
        if (cacheEntry->next != 0xFFFF) {
            gTerrainTexCache[cacheEntry->next].prev = cacheEntry->prev;
        }
        gTerrainTexCache[cacheEntry->prev].next = cacheEntry->next;
        cacheEntry->next = gTerrainTexCache[0].next;
        if (cacheEntry->next != 0xFFFF) {
            gTerrainTexCache[cacheEntry->next].prev = entry;
        }
        cacheEntry->prev = 0;
        gTerrainTexCache[0].next = entry;
        cell->materialId = cacheEntry->materialId;
        return;
    }
    for (i = 0; i < 0x20; i++) {
        if (gTerrainTexLoadBusy[i] == 0) {
            break;
        }
    }
    entry = gTerrainTexCache[3].next;
    if (entry == 4 || i >= 0x20) {
        return;
    }
    cacheEntry = &gTerrainTexCache[entry];
    ((u16 *)gLevelTerrain.tex_pointer)[(u16)(slot | 1)] = entry;
    if (cacheEntry->texMapSlot != 0xFFFF) {
        ((u16 *)gLevelTerrain.tex_pointer)[cacheEntry->texMapSlot | 1] = 0xFFFF;
    }
    gTerrainTexCache[cacheEntry->next].prev = cacheEntry->prev;
    gTerrainTexCache[cacheEntry->prev].next = cacheEntry->next;
    cacheEntry->next = gTerrainTexCache[0].next;
    if (cacheEntry->next != 0xFFFF) {
        gTerrainTexCache[cacheEntry->next].prev = entry;
    }
    cacheEntry->prev = 0;
    gTerrainTexCache[0].next = entry;
    cacheEntry->texMapSlot = slot;
    cacheEntry->isLoaded = 0;
    gTerrainTexLoadBusy[i] = 1;
    gTerrainTexLoadRequests[i].texture = (struct TerrainTexCacheRef *)cacheEntry;
    gTerrainTexLoadRequests[i].index = ((u16 *)gLevelTerrain.tex_pointer)[cacheEntry->texMapSlot];
    sendServiceMessage(gMainLoopWorkerId, gTerrainTexLoaderWorker, (struct ServiceMessage *)&gTerrainTexLoadRequests[i], 0);
    gTerrainTexLoadCount++;
}

void recycleGridCellToFreeList(void) {
    s32 i;
    s32 j;
    s32 idx;
    s32 entryIdx;
    u16 cur;
    u16 curEntry;
    struct GridCellNode *node;
    struct GridCellNode *cells;
    struct TerrainTexCacheEntry *entry;
    struct TerrainTexCacheEntry *entries;

    cur = gGridCells[2].next;
    idx = cur;
    if (idx != 0xFFFF) {
        node = (struct GridCellNode *)(idx * sizeof(struct GridCellNode) + (s32)gGridCells);
        node->prev = gGridCells[4].prev;
        gGridCells[gGridCells[4].prev].next = cur;
        if (node->next != 0xFFFF) {
            do {
                cur = gGridCells[idx].next;
                idx = cur;
            } while (gGridCells[idx].next != 0xFFFF);
        }
        gGridCells[cur].next = 4;
        gGridCells[4].prev = cur;
    }
    cells = gGridCells;
    for (i = 2; i > 0; i--) {
        if ((cells[i].next = cells[i - 1].next) != 0xFFFF) {
            cells[cells[i].next].prev = i;
        }
    }
    gGridCells[0].next = 0xFFFF;

    curEntry = gTerrainTexCache[2].next;
    entryIdx = curEntry;
    if (entryIdx != 0xFFFF) {
        entry = (struct TerrainTexCacheEntry *)(entryIdx * sizeof(struct TerrainTexCacheEntry) + (s32)gTerrainTexCache);
        entry->prev = gTerrainTexCache[4].prev;
        gTerrainTexCache[gTerrainTexCache[4].prev].next = curEntry;
        if (entry->next != 0xFFFF) {
            do {
                curEntry = gTerrainTexCache[entryIdx].next;
                entryIdx = curEntry;
            } while (gTerrainTexCache[entryIdx].next != 0xFFFF);
        }
        gTerrainTexCache[curEntry].next = 4;
        gTerrainTexCache[4].prev = curEntry;
    }
    entries = gTerrainTexCache;
    for (j = 2; j > 0; j--) {
        if ((entries[j].next = entries[j - 1].next) != 0xFFFF) {
            entries[entries[j].next].prev = j;
        }
    }
    gTerrainTexCache[0].next = 0xFFFF;
}

void rs_free(void *);

void freeGridCellBuffers(void) {
    rs_free(gGridCells);
    rs_free(gGridCellNormals);
    rs_free(gGridNormalBlockStack);
    rs_free(gGridLitColorBufs[0]);
}


void freeTerrainTextureCache(void) {
    rs_free(gTerrainTexCache);
    // original game bug, kept to match: unregisters the HUD texture worker without waiting for an in-flight
    // setupAssetDma reply; safe only because its queue drains during the last frame's wait (ISSUES.md P2a)
    unregisterServiceWorker(gTerrainTexLoaderWorker);
    teardownAssetDma(gMainLoopWorkerId, gLevelTexAsset);
}


void terrainTextureLoaderWorker(OSId *workerId) {
    struct TerrainTexLoadRequest *request;
    u8 *data;
    u32 *tlut;
    s32 i;
    u32 size;

    while (1) {
        size = 0x820;
        request = recvServiceMessage(*workerId);
        data = getTextureDataByMaterialId(request->texture->materialId);
        tlut = (u32 *)getTextureTlutEntry(request->texture->tlutId);
        setupAssetDma(*workerId, NULL, gLevelTexAsset, request->index * 0x820, size, data);
        for (i = 0; i < 8; i++) {
            tlut[i] = ((u32 *)(data + 0x800))[i];
        }
        returnOne_80023334(request->texture->materialId, data);
        returnOne_8002335C(request->texture->tlutId, tlut);
        rs64_gfx_name_level_tile((u32)(uintptr_t)data, request->index);
        request->texture->isLoaded = 1;
        gTerrainTexLoadBusy[request->busySlot] = 0;
    }
}

INCLUDE_ASM("asm/nonmatchings/main/grid_cell_cache", fake_func_800496F4);

/* Rodata padding: three words that follow 0.5f (D_main_8003A810, which the C now emits) in the original, emitted
 * so the next file's rodata starts at the same offset. Not referenced. */
const u32 rodata_padding_grid_cell_cache[] = { 0xAFB005A8, 0xAFA70564, 0xAFA00010 };
