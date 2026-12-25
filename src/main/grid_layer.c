// Animated water surface and animated terrain textures.
// initWaterFromLevelData reads the water level, wave amplitude and wave speeds from the level .dat's
// "player_StartPosition" item and marks the terrain tiles that reach the water. updateWaterWaves rebuilds the
// double-buffered sine-wave heights of a 4x4 template grid (gWaterTerrain, gWaterCells) every frame;
// applyWaterTileHeights and getWaterCellColors give terrain cells under water those heights and colours.
// initTerrainTextureAnims / updateTerrainTextureAnims run the frame animations of the level's terrain textures.
#include "common.h"
#include "PR/ultratypes.h"
#include "hmp.h"

/* view of an hmp_tile: the 25 height samples at 0x05 */
typedef struct {
    u8 pad0[5];
    u8 heights[0x19];
} GridTileEnt;

/* the four water tiles of one buffer of gWaterTiles */
typedef struct {
    GridTileEnt tiles[4];
} GridTileSet;

/* one per-texture entry of gLevelTerrain.tex_pointer */
typedef struct {
    u16 texIndex;   /* 0x8000: animated, low bits the current frame; 0x4000: in use by a cell */
    u16 cacheEntry; /* gTerrainTexCache entry, 0xFFFF for none */
} TexMapEntry;

/* a grid cell (GridCell in main/grid_cell_mesh.c) as applyWaterTileHeights sees it */
typedef struct SelCell {
    u8 pad0[0xA];
    u16 normalBlock0;
    u16 normalBlock1;
    u16 normalBlock2;
    u16 normalBlock3;
    u16 normalBlock4;
    u16 flags;
    u8 pad16[2];
    s16 x;
    s16 z;
    u8 pad1C[4];
    void *faceLinks[2];
    u8 pad28[0x44 - 0x28];
    u8 *heights;
} SelCell;

typedef struct {
    u8 rgba[4];
} GridColor;

/* the four template grid cells at gWaterCells (same layout as GridCell in main/grid_cell_mesh.c) */
typedef struct {
    u8 pad0[0xA];
    u16 normalBlock0;
    u16 normalBlock1;
    u16 normalBlock2;
    u16 normalBlock3;
    u16 normalBlock4;
    u16 flags;
    u8 pad16[2];
    s16 x;
    s16 z;
    u8 pad1C[2];
    u16 linkNode;
    void *faceLinks[2];
    s16 facePos[3];
    s16 facePad;
    u8 lod;
    u8 pad31[0x44 - 0x31];
    u8 *heights;
    void *colorsPtr;
    u8 pad4C[0x54 - 0x4C];
    GridColor colors[25];
} GridVariantSrc;

/* "player_StartPosition" item of the level .dat */
typedef struct {
    u8 pad0[0x60];
    s32 waterHeight;   /* 0x60: gWaterLevel = 0x7F - this; 0 = no water */
    s32 waveAmplitude; /* 0x64 */
    f32 waveSpeedX;    /* 0x68 */
    f32 waveSpeedZ;    /* 0x6C */
} GridStartPosItem;

/* a grid cell as getWaterCellColors sees it */
typedef struct LblCell {
    u8 pad0[0x14];
    u16 flags;
    u8 pad16[2];
    s16 x;
    s16 z;
    u8 pad1C[4];
    void *faceLinks[2];
    s16 facePos[3];
    s16 facePad;
    u8 pad30[0x44 - 0x30];
    void *heights;
    void *colorsPtr;
    u8 pad4C[0x54 - 0x4C];
    GridColor colors[25];
} LblCell;

/* one animated terrain texture */
typedef struct {
    u16 *record;    /* its record in the list after the texture map */
    u16 firstFrame; /* texture map index of its first frame */
    u16 frameCount;
    u16 texId;      /* the texture map entry it animates */
    f32 frame;
    f32 speed;      /* frames per second, 2 by default, at most 8 */
} TerrainTexAnim;

f32 gWaterWaveSinX[8];
TerrainTexAnim gTerrainTexAnims[16];
u8 gTerrainTexAnimOrder[0x10];
s32 gTerrainTexAnimCount;
u8 *gWaterBlendBufs[2];
u8 gWaterEnabled;
u8 gWaterBufferIndex;
f32 gWaterWavePhaseX;
f32 gWaterWavePhaseZ;
f32 gWaterWaveSpeedX;
f32 gWaterWaveSpeedZ;
f32 gWaterWaveAmplitude;
s32 gWaterBlendCount;
GridVariantSrc gWaterCells[4];
struct hmp_context gWaterTerrain;
u8 D_main_bss_801374A8[8];
u16 gWaterTileIndices[16];
GridTileSet gWaterTiles[2];
s32 gWaterLevel;

#include "main/grid_layer.h"
#include "main/grid_cell_mesh.h"
#include "main/main_heap.h"
#include "main/192E0.h"
#include "main/dat_file_loading.h"
#include "common_types.h"
#include "main/player_struct_init.h"
#include "main/grid_cell_cache.h"
#include "PR/os.h"
#include "main/terrain_grid_raster.h"

s32 gWaterBlendCountMax = 0;
u32 D_main_8009DEC4[3] = { 0x00000000, 0x03C0E821, 0x8FBE0020 };

extern f32 gWaterWaveAmplitudeWorld;
extern u16 gMaxVisibleTerrainCells;

s32 isCraftAvailableByIdx(s32);
f32 sinf(f32);

void initWaterFromLevelData(struct hmp_context *terrain, s32 tileCount) {
    GridStartPosItem *item;
    s32 i;
    s32 n;
    struct hmp_tile *tile;
    struct hmp_tile *tiles;
    u16 *entry;

    gWaterEnabled = 0;
    rs64_water_reset();
    item = getLevelDatItemByName("player_StartPosition");
    if (item == 0) {
        return;
    }
    n = item->waterHeight;
    if (n == 0) {
        return;
    }
    gWaterLevel = 0x7F - n;
    tiles = terrain->tiles;
    gWaterWaveAmplitude = (f32)item->waveAmplitude;
    gWaterWaveSpeedX = item->waveSpeedX;
    gWaterWaveSpeedZ = item->waveSpeedZ;
    gWaterWaveAmplitudeWorld = gWaterWaveAmplitude * terrain->heightScale * 0.00390625f;
    tile = tiles;
    for (i = 0; i < tileCount; i++, tile++) {
        if (!(tile->min_height < gWaterLevel)) {
            tile->flags |= 8;
            tile->min_height = (f32)gWaterLevel - gWaterWaveAmplitude;
        } else {
            if (tile->max_height < gWaterLevel) {
                continue;
            }
            tile->flags |= 0x10;
        }
        tile->max_height = (f32)gWaterLevel + gWaterWaveAmplitude;
        gWaterEnabled = 1;
    }
    i = 0;
    tiles = terrain->tiles;
    n = 0;
    if (terrain->width * terrain->height > 0) {
        do {
            entry = (u16 *)(i * 2 + (s32)terrain->tile_indices); /* integer address arithmetic, needed to match */
            if (tiles[*entry & 0x1FFF].flags & 0x18) {
                *entry |= 0x2000;
                terrain->tile_indices[i] &= 0x3FFF;
                if (tiles[terrain->tile_indices[i] & 0x1FFF].flags & 0x10) {
                    n++;
                }
            }
            i++;
        } while (i < terrain->width * terrain->height);
    }
    if (n > 0) {
        gWaterBlendBufs[0] = rs_malloc(gMaxVisibleTerrainCells * 25, 0);
        gWaterBlendBufs[1] = rs_malloc(gMaxVisibleTerrainCells * 25, 0);
    }
    zmemcpy(&gWaterTerrain, terrain, sizeof(struct hmp_context));
    gWaterTerrain.tile_indices = gWaterTileIndices;
    gWaterTerrain.height = 4;
    gWaterTerrain.width = 4;
    gWaterTerrain.tiles = (struct hmp_tile *)gWaterTiles;
    gWaterTerrain.cellListHeads = 0;
    for (n = 0; n < 4; n++) {
        gWaterCells[n].x = n % 2 + 1;
        gWaterCells[n].z = n / 2 + 1;
        gWaterCells[n].lod = 0;
        gWaterCells[n].normalBlock4 = 0;
        gWaterCells[n].normalBlock3 = 0;
        gWaterCells[n].normalBlock2 = 0;
        gWaterCells[n].normalBlock1 = 0;
        gWaterCells[n].normalBlock0 = 0;
        gWaterCells[n].flags = 0;
        gWaterCells[n].linkNode = 0xFFFF;
    }
    for (n = 0; n < 4; n++) {
        for (i = 0; i < 4; i++) {
            gWaterTileIndices[n * 4 + i] = (n + 1) % 2 * 2 + (i + 1) % 2;
        }
    }
    gWaterBufferIndex = 0;
    gWaterBlendCount = 0;
    {
        f32 z = 0.0f; /* one shared 0.0f; two literal stores do not match */
        gWaterWavePhaseZ = z;
        gWaterWavePhaseX = z;
    }
}

/* height of wave sample k in this row: sine table value times the row amplitude, around gWaterLevel */
#define WAVE_HEIGHT(k, s) (s32)(gWaterWaveSinX[k] * (s) + (f32)gWaterLevel)

void updateWaterWaves(f32 dt) {
    f32 phase;
    f32 rowAmplitude;
    s32 i;
    s32 j;
    u8 *row0;  /* this row of the left tile's heights */
    u8 *row1;  /* this row of the right tile's heights */
    u8 *h1;    /* right tile's heights + 3 */
    u8 *h0;    /* left tile's heights + 4 */
    u8 *top1;  /* tile 1 */
    u8 *bot0;  /* tile 2 */
    u8 *bot1;  /* tile 3 */

    rs64_sky_tick(dt);
    if (gWaterEnabled == 0) {
        return;
    }
    gWaterBlendCount = 0;
    gWaterBufferIndex = gWaterBufferIndex == 0;
    gWaterWavePhaseX += gWaterWaveSpeedX * 3.1415927f * dt;
    gWaterWavePhaseZ += gWaterWaveSpeedZ * 3.1415927f * dt;
    phase = gWaterWavePhaseX;
    for (i = 0; i < 8; i++) {
        gWaterWaveSinX[i] = sinf(phase);
        phase += 0.7853982f;
    }

    /* top pair of tiles (0 and 1) of the buffer being built */
    row0 = (gWaterBufferIndex * 0x78) + gWaterTiles[0].tiles[0].heights;
    top1 = (gWaterBufferIndex * 0x78) + (gWaterTiles[0].tiles[0].heights + 0x19);
    row1 = top1 + 5;
    h1 = top1 + 8;
    h0 = row0 + 4;
    phase = gWaterWavePhaseZ;
    for (j = 0; j < 5; j++, row0 += 5, row1 += 5) {
        rowAmplitude = sinf(phase) * gWaterWaveAmplitude;
        row0[0] = h1[j * 5 + 1] = WAVE_HEIGHT(0, rowAmplitude);
        h0[j * 5 - 3] = WAVE_HEIGHT(1, rowAmplitude);
        h0[j * 5 - 2] = WAVE_HEIGHT(2, rowAmplitude);
        h0[j * 5 - 1] = WAVE_HEIGHT(3, rowAmplitude);
        h0[j * 5] = row1[0] = WAVE_HEIGHT(4, rowAmplitude);
        h1[j * 5 - 2] = WAVE_HEIGHT(5, rowAmplitude);
        h1[j * 5 - 1] = WAVE_HEIGHT(6, rowAmplitude);
        h1[j * 5] = WAVE_HEIGHT(7, rowAmplitude);
        phase += 0.7853982f;
    }
    /* the bottom pair's first row repeats the top pair's last row */
    phase -= 0.7853982f;

    /* bottom pair of tiles (2 and 3) */
    bot0 = (gWaterBufferIndex * 0x78) + gWaterTiles[0].tiles[2].pad0;
    row0 = bot0 + 5;
    bot1 = (gWaterBufferIndex * 0x78) + (gWaterTiles[0].tiles[2].pad0 + 0x1E);
    row1 = bot1 + 5;
    h1 = bot1 + 8;
    h0 = bot0 + 9;
    for (j = 0; j < 5; j++, row0 += 5, row1 += 5) {
        rowAmplitude = sinf(phase) * gWaterWaveAmplitude;
        row0[0] = h1[j * 5 + 1] = WAVE_HEIGHT(0, rowAmplitude);
        h0[j * 5 - 3] = WAVE_HEIGHT(1, rowAmplitude);
        h0[j * 5 - 2] = WAVE_HEIGHT(2, rowAmplitude);
        h0[j * 5 - 1] = WAVE_HEIGHT(3, rowAmplitude);
        h0[j * 5] = row1[0] = WAVE_HEIGHT(4, rowAmplitude);
        h1[j * 5 - 2] = WAVE_HEIGHT(5, rowAmplitude);
        h1[j * 5 - 1] = WAVE_HEIGHT(6, rowAmplitude);
        h1[j * 5] = WAVE_HEIGHT(7, rowAmplitude);
        phase += 0.7853982f;
    }

    gWaterTerrain.tiles = (struct hmp_tile *)&gWaterTiles[gWaterBufferIndex];
    for (j = 0; j < 4; j++) {
        gWaterCells[j].heights = gWaterTiles[gWaterBufferIndex].tiles[j].heights;
        computeGridCellCornerNormals((struct GridCell *)&gWaterCells[j], &gWaterTerrain);
        computeGridCellHalfNormals((struct GridCell *)&gWaterCells[j], &gWaterTerrain);
        computeGridCellQuarterNormals((struct GridCell *)&gWaterCells[j], &gWaterTerrain);
        lightGridCellVertices((struct GridCell *)&gWaterCells[j]);
        gWaterCells[j].colors[0].rgba[3] = 1;
    }
    if (rs64_water_waves(gWaterBufferIndex, gWaterTiles[gWaterBufferIndex].tiles[0].heights, gWaterLevel, gWaterWaveAmplitude,
                         gWaterWavePhaseX, gWaterWavePhaseZ, dt)) {
        for (j = 0; j < 4; j++) {
            rs64_water_normals(j, &gWaterCells[j].normalBlock0, (f32(*)[3])gGridCellNormals, gWaterTerrain.heightScale);
            lightGridCellVertices((struct GridCell *)&gWaterCells[j]);
            gWaterCells[j].colors[0].rgba[3] = 1;
        }
    }
}

/* Cells fully under water (flag 0x40) take the water tile and its normals; cells partly under water (0x80) get a
   blended copy of their heights in this frame's gWaterBlendBufs: terrain below gWaterLevel, wave height elsewhere. */
void applyWaterTileHeights(SelCell *cell, void *face UNUSED, s32 level UNUSED, s32 flags UNUSED) {
    s32 i = 0;
    s32 parity;
    u8 *dst;
    s8 *terrainHeights;
    u8 height;
    u8 *waterHeights;

    if (cell->flags & 0x40) {
        parity = ((cell->z & 1) * 2) + (cell->x & 1);
        cell->heights = gWaterTiles[gWaterBufferIndex].tiles[parity].heights;
        cell->normalBlock0 = gWaterCells[parity].normalBlock0;
        cell->normalBlock1 = gWaterCells[parity].normalBlock1;
        cell->normalBlock2 = gWaterCells[parity].normalBlock2;
        cell->normalBlock3 = gWaterCells[parity].normalBlock3;
        cell->normalBlock4 = gWaterCells[parity].normalBlock4;
        return;
    }
    dst = gWaterBlendBufs[gWaterBufferIndex] + (gWaterBlendCount * 0x19);
    terrainHeights = (s8 *)((GridTileEnt *)gLevelTerrain.tiles)[gLevelTerrain.tile_indices[rs64_shore_tile(cell->x, cell->z, gLevelTerrain.width, gLevelTerrain.height)] & 0x1FFF].heights;
    waterHeights = gWaterTiles[gWaterBufferIndex].tiles[((cell->z & 1) * 2) + (cell->x & 1)].heights;

    do {
        u8 *out = dst + i;
        if (terrainHeights[i] < gWaterLevel) {
            height = terrainHeights[i];
        } else {
            height = waterHeights[i];
        }
        *out = height;
        i++;
    } while (i < 0x19);
    rs64_water_shore(gWaterBlendCount, dst, terrainHeights, ((cell->z & 1) * 2) + (cell->x & 1));
    cell->heights = dst;
    gWaterBlendCount++;
    if (gWaterBlendCountMax < gWaterBlendCount) {
        gWaterBlendCountMax = gWaterBlendCount;
    }
}

u8 *getWaterCellColors(LblCell *cell) {
    GridColor *waterColors = gWaterCells[((cell->z & 1) * 2) + (cell->x & 1)].colors;
    s8 *heights;
    s32 i;

    if (cell->flags & 0x40) {
        return (u8 *)waterColors;
    }
    heights = (s8 *)((GridTileEnt *)gLevelTerrain.tiles)[gLevelTerrain.tile_indices[cell->x + (cell->z * gLevelTerrain.width)] & 0x1FFF].heights;
    for (i = 0; i < 0x19; i++) {
        if (heights[i] >= gWaterLevel) {
            cell->colors[i] = waterColors[i];
        }
    }
    cell->colors[0].rgba[3] = 1;
    return cell->colors[0].rgba;
}

/* The animation records follow the texture map: u16 texId, ?, frameCount, ?, speed, ?, then frameCount u16 pairs;
   a texId of 0xFFFF ends the list. */
void initTerrainTextureAnims(s32 textureCount) {
    f32 frame = 0.0f;
    u16 *rec;
    s32 i;
    s32 j;
    s16 firstFrame;
    TerrainTexAnim *anims;
    f32 speed;
    u8 *order;

    if (isCraftAvailableByIdx(7) != 0) {
        gTerrainTexAnimCount = 0;
        return;
    }
    i = 15;
    order = gTerrainTexAnimOrder + i;
    do {
        *order-- = i;
    } while (--i >= 0);
    i = 0;
    firstFrame = textureCount + 3;
    anims = gTerrainTexAnims;
    rec = (u16 *)(((u8 *)((TexMapEntry *)gLevelTerrain.tex_pointer)) + textureCount * 4);
    while (1) {
        if (rec[0] == 0xFFFF) break;
        anims[i].record = rec;
        anims[i].frame = frame;
        speed = 2.0f;
        if (rec[4] != 0) speed = (f32)rec[4];
        anims[i].speed = speed;
        if (8.0f < speed) anims[i].speed = 8.0f;
        anims[i].firstFrame = firstFrame;
        anims[i].frameCount = rec[2];
        anims[i].texId = rec[0];
        *(u16 *)(((u8 *)((TexMapEntry *)gLevelTerrain.tex_pointer)) + rec[0] * 4) = firstFrame | 0x8000;
        j = 0;
        if (rec[2] != 0) {
            do {
                /* matching artifact: this operand order (an OR of the +2) is what the target does */
                *(u16 *)((((j * 4) | 2) + (u8 *)rec + 0xC)) = 0xFFFF;
                j++;
            } while (j < rec[2]);
        }
        firstFrame = firstFrame + 3;
        firstFrame = firstFrame + j;
        rec = (u16 *)((u8 *)rec + (j * 4 + 0xC));
        i++;
        frame += 0.06666667f;
        if (i >= 16) break;
    }
    gTerrainTexAnimCount = i;
}

/* garbage words in the .rodata alignment padding */
const u32 rodata_padding_grid_layer[2] = { 0x1440000C, 0x00AA5006 };

/* Advances every animation; at most 4 texture map entries that are in use change per frame, and the anims that
   changed move to the end of gTerrainTexAnimOrder so the others go first next frame. */
void updateTerrainTextureAnims(f32 dt) {
    u8 changed[4];
    s32 changedCount = 0;
    s32 i = 0;
    s16 frameIndex;
    TerrainTexAnim *anim;
    u8 moved;
    s32 j;

    if (gTerrainTexAnimCount > 0) {
        do {
            anim = &gTerrainTexAnims[gTerrainTexAnimOrder[i]];
            anim->frame = anim->frame + anim->speed * dt;
            rs64_water_picture_list(gTerrainTexAnimOrder[i], &((TexMapEntry *)gLevelTerrain.tex_pointer)[anim->firstFrame].texIndex,
                                    anim->frameCount, anim->frame);
            frameIndex = (anim->firstFrame + ((s32)anim->frame % anim->frameCount)) | 0x8000;
            if (changedCount < 4) {
                if (((TexMapEntry *)gLevelTerrain.tex_pointer)[anim->texId].texIndex & 0x4000) {
                    if ((((TexMapEntry *)gLevelTerrain.tex_pointer)[anim->texId].texIndex & ~0x4000) != (u16)frameIndex) {
                        changed[changedCount++] = i;
                        ((TexMapEntry *)gLevelTerrain.tex_pointer)[anim->texId].texIndex = frameIndex;
                    }
                }
            }
            i++;
        } while (i < gTerrainTexAnimCount);
    }
    i = 0;
    if (changedCount > 0) {
        do {
            moved = gTerrainTexAnimOrder[changed[i]];
            j = changed[i];
            while (j < gTerrainTexAnimCount - 1) {
                gTerrainTexAnimOrder[j] = gTerrainTexAnimOrder[j + 1];
                j++;
            }
            gTerrainTexAnimOrder[j] = moved;
            i++;
        } while (i < changedCount);
    }
}

INCLUDE_ASM("asm/nonmatchings/main/grid_layer", fake_func_8004661C);
