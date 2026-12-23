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
    return shore ? blend : gWaterTiles[0].tiles[tile].heights;
}
