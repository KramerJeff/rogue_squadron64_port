#include "main/grid_layer.c"

#include <stddef.h>

void rs64t_grid_layer_view(size_t *o) {
    o[0] = offsetof(GridVariantSrc, lod);
    o[1] = offsetof(GridVariantSrc, heights);
    o[2] = offsetof(GridVariantSrc, colors);
    o[3] = offsetof(GridVariantSrc, flags);
    o[4] = offsetof(LblCell, colors);
    o[5] = offsetof(LblCell, flags);
    o[6] = offsetof(LblCell, x);
    o[7] = offsetof(LblCell, heights);
    o[8] = offsetof(LblCell, colorsPtr);
    o[9] = offsetof(SelCell, normalBlock0);
    o[10] = offsetof(SelCell, normalBlock4);
    o[11] = offsetof(SelCell, flags);
    o[12] = offsetof(SelCell, x);
    o[13] = offsetof(SelCell, z);
    o[14] = offsetof(SelCell, heights);
}

const void *rs64t_water_heights(int tile, int shore) {
    static u16 mapTile;
    static u8 blend[25];
    static struct hmp_tile land;
    int i;

    gWaterBufferIndex = 0;
    gWaterBlendCount = 0;
    gWaterBlendBufs[0] = blend;
    gWaterLevel = 10;
    gLevelTerrain.width = 1;
    gLevelTerrain.height = 1;
    gLevelTerrain.tile_indices = &mapTile;
    gLevelTerrain.tiles = &land;
    for (i = 0; i < 25; i++) {
        land.height_values[i] = i;
        gWaterTiles[0].tiles[tile].heights[i] = 100 + i;
    }
    rs64_water_waves(0, gWaterTiles[0].tiles[0].heights, gWaterLevel, 6.0f, 0.3f, 0.7f, 0.0f);
    return shore ? blend : gWaterTiles[0].tiles[tile].heights;
}

#define SHORE_CELLS 40
#define SPARE 4096

static u8 heap[2 * (SHORE_CELLS * 25 + SPARE)];
static u32 heapUsed;
static u32 blockSize;
static GridStartPosItem start;
extern u16 gMaxVisibleTerrainCells;

void *rs_malloc(u32 size, u16 flags UNUSED) {
    u8 *p = heap + heapUsed;

    heapUsed += size + SPARE;
    blockSize = size;
    return heapUsed <= sizeof(heap) ? p : NULL;
}

void zmemcpy(void *dst, void *src, u32 size) {
    __builtin_memcpy(dst, src, size);
}

void *getLevelDatItemByName(char *name UNUSED) {
    return &start;
}

u32 rs64t_shore_room(int cells) {
    static u16 map[4];
    static struct hmp_tile land[2];
    int i;

    start.waterHeight = 0x7F - 10;
    land[0].min_height = -128;
    land[0].max_height = -100;
    land[1].min_height = 0;
    land[1].max_height = 20;
    for (i = 0; i < 4; i++) {
        map[i] = i == 3;
    }
    gLevelTerrain.width = 2;
    gLevelTerrain.height = 2;
    gLevelTerrain.tile_indices = map;
    gLevelTerrain.tiles = land;
    gMaxVisibleTerrainCells = cells;
    heapUsed = 0;
    initWaterFromLevelData(&gLevelTerrain, 2);
    return blockSize;
}

int rs64t_shore_land(int x, int z) {
    static u16 map[6 * 7];
    static struct hmp_tile land[6 * 7];
    static u8 blend[25];
    LblCell cell;
    int i;

    for (i = 0; i < 6 * 7; i++) {
        map[i] = i;
        land[i].height_values[0] = i;
    }
    gWaterBufferIndex = 0;
    gWaterBlendCount = 0;
    gWaterBlendBufs[0] = blend;
    gWaterLevel = 100;
    gLevelTerrain.width = 6;
    gLevelTerrain.height = 3;
    gLevelTerrain.tile_indices = map + 6 * 2;
    gLevelTerrain.tiles = land;
    __builtin_memset(&cell, 0, sizeof(cell));
    cell.flags = 0x80;
    cell.x = x;
    cell.z = z;
    applyWaterTileHeights((void *)&cell, NULL, 0, 0);
    return blend[0] - 6 * 2;
}
