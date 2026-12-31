// Level terrain: loading the HMP height map and picking the grid cells to draw each frame.
// loadLevelAssets / load_level_hmp load the level's HMP, _TEX, DAT and lights; teardownLevelTerrain frees them.
// Each frame terrainRenderNpcHandler calls buildVisibleTerrainGridAroundCamera, which bins the camera's view frustum
// into the grid (binPolygonIntoTerrainGrid, a scan converter into per-cell height ranges), streams the visible cells
// sorted by distance (struct GridNode) and gives each one a LOD (buildGridCellMeshForFace).
// updateTerrainViewDistance sets the draw distance from the camera height.
#include "common.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "hmp.h"

struct GridNode;
struct hmp_related_linked_list;

struct LevelLight {
    struct LevelLight *next; /* 0x00 */
    struct LevelLight *prev; /* 0x04 */
    u8 active;               /* 0x08 */
    u8 pad09[0xF];
    Vec3f direction;         /* 0x18: the HMP light location, normalized */
    Vec3f color;             /* 0x24: the light colour, normalized */
    u8 pad30[0x28];
}; // size 0x58

Vec3f gTerrainViewFrustum[5];
u16 gMaxVisibleTerrainCells;
f32 gTerrainViewDistanceScale;
f32 gTerrainViewDistUpper;
f32 gTerrainViewDistLower;
f32 gTerrainViewDistUpperY;
f32 gTerrainViewDistLowerY;
u32 D_main_bss_80130C64;
u8 D_main_bss_80130C68[8];
#define TERRAIN_VIEW_CELLS 128
s16 gTerrainSpanMinX[TERRAIN_VIEW_CELLS + 16];
s16 gTerrainSpanMaxX[TERRAIN_VIEW_CELLS + 16];
s8  gTerrainViewMaxHeights[TERRAIN_VIEW_CELLS][TERRAIN_VIEW_CELLS];
s8  gTerrainViewMinHeights[TERRAIN_VIEW_CELLS][TERRAIN_VIEW_CELLS];
s32 gTerrainViewMinCellX;
s32 gTerrainViewCellCountX;
s32 gTerrainViewMinCellZ;
s32 gTerrainViewCellCountZ;
struct GridNode *gTerrainViewCellNodes[TERRAIN_VIEW_CELLS][TERRAIN_VIEW_CELLS];
struct hmp_context gLevelTerrain;
struct rgba gLevelClearColor;
void *gTerrainGridNodePool;
struct LevelLight gLevelLights[4];
char gLevelDirPath[0x28];
f32 gWaterWaveAmplitudeWorld;
f32 D_main_bss_80136FAC;
Vec3f gWorldLightColor;
f32 gFogStartFraction;
u16 gDoublyLinkedNodePool12FreeHead;
struct hmp_header *hmpFile;
u16 D_main_bss_80136FC8;
struct hmp_related_linked_list *gDoublyLinkedNodePool12;

#include "main/main_heap.h"
#include "main/display_list_builder.h"

#include "hmp.h"
#include "levels.h"

#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/terrain_grid_raster.h"
#include "main/npc_slots.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "game_settings.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "main/player_struct_init.h"
#include "main/grid_cell_cache.h"
#include "main/scene_slots.h"
#include "main/grid_cell_mesh.h"
#include "main/grid_cell_cache.h"
#include "main/asset_dma_manifest.h"
#include "main/sky.h"
#include "main/string_utils.h"

u32 D_main_8009DE90 = 0;
f32 gTerrainLodDistSq[6] = { 256.0f, 49.0f, 30.25f, 16.0f, 6.25f, 0.0f };
f32 gTerrainViewDistance = 14.5f;
f32 gTerrainFrustumEdgeLength = 16.0f;
f32 gTerrainNearListDistSq = 0.0f;
u32 D_main_8009DEB8[2] = { 0x00000000, 0x00001021 };


void allocAndInitDoublyLinkedNodePool12(s32 count) {
    u16 endMarker;
    s32 i;

    gDoublyLinkedNodePool12 = rs_malloc(count * sizeof(struct hmp_related_linked_list), 0U);
    for (i = 0; i < count; i++) {
        gDoublyLinkedNodePool12[i].prev = i - 1;
        gDoublyLinkedNodePool12[i].next = i + 1;
        gDoublyLinkedNodePool12[i].payload = 0;
    }
    endMarker = 0xFFFF;
    D_main_bss_80136FC8 = endMarker;
    gDoublyLinkedNodePool12FreeHead = 0;
    gDoublyLinkedNodePool12[count - 1].next = endMarker;
    gDoublyLinkedNodePool12[0].prev = endMarker;
}

s32 rasterizeEdgeXSpansAscending(Vec3f from, Vec3f to, s32 row) {
    f32 slope;
    s32 z;
    s32 zEnd;
    f32 z0, z1;

    z1 = to[2];
    z0 = from[2];
    if (z1 > z0) {
        slope = (to[0] - from[0]) / (z1 - z0);
        z = z0;
        zEnd = z1;
        if (slope < 0.0f) {
            for (; z < zEnd; z++) {
                gTerrainSpanMinX[row++] = from[0] + ((z + 1) - from[2]) * slope;
            }
            gTerrainSpanMinX[row] = to[0];
        } else {
            if ((row == 0) || (from[0] < gTerrainSpanMinX[row])) {
                gTerrainSpanMinX[row] = from[0];
            }
            for (z++; z <= zEnd; z++) {
                gTerrainSpanMinX[++row] = from[0] + (z - from[2]) * slope;
            }
        }
    }
    return row;
}

s32 rasterizeEdgeXSpansDescending(Vec3f from, Vec3f to, s32 row) {
    f32 slope;
    s32 z;
    s32 zEnd;
    f32 z0, z1;

    z1 = to[2];
    z0 = from[2];
    if (z1 > z0) {
        slope = (to[0] - from[0]) / (z1 - z0);
        z = z0;
        zEnd = z1;
        if (slope < 0.0f) {
            if ((row == 0) || (from[0] > gTerrainSpanMaxX[row])) {
                gTerrainSpanMaxX[row] = from[0];
            }
            for (z++; z <= zEnd; z++) {
                gTerrainSpanMaxX[++row] = from[0] + (z - from[2]) * slope;
            }
        } else {
            for (; z < zEnd; z++) {
                gTerrainSpanMaxX[row++] = from[0] + ((z + 1) - from[2]) * slope;
            }
            gTerrainSpanMaxX[row] = to[0];
        }
    }
    return row;
}

void scanConvertTriangleToSpanTable(Vec3f v0, Vec3f v1, Vec3f v2, f32 heightScale) {
    Vec3f e1;
    Vec3f e2;
    Vec3f n;
    f32 *swap;
    f32 d;
    f32 height;
    f32 clamped;
    s32 rowCount;
    s32 y;
    s32 x;
    s32 end;
    s32 start;
    s32 lim;
    s32 span;

    while (v0[2] > v1[2] || v0[2] > v2[2]) {
        swap = v0;
        v0 = v1;
        v1 = v2;
        v2 = swap;
    }
    e1[0] = v1[0] - v0[0];
    e1[1] = v1[1] - v0[1];
    e1[2] = v1[2] - v0[2];
    e2[0] = v2[0] - v0[0];
    e2[1] = v2[1] - v0[1];
    e2[2] = v2[2] - v0[2];
    vec3Cross(n, e1, e2);
    normalize_vector(n);
    if (n[1] < 0.2 && n[1] > -0.2) {
        d = (e1[2] * e2[0]) - (e1[0] * e2[2]);
        if (d < 0.0f) {
            d = -d;
        }
        if (d < 10.0f && d > -10.0f) {
            return;
        }
    }
    d = (-v0[0] * n[0]) + (-v0[1] * n[1]) + (-v0[2] * n[2]);
    if (v1[2] > v2[2]) {
        if (((v1[0] - v0[0]) / (v1[2] - v0[2])) - ((v2[0] - v0[0]) / (v2[2] - v0[2])) < 0.0f) {
            rowCount = rasterizeEdgeXSpansAscending(v0, v1, 0);
            rasterizeEdgeXSpansDescending(v2, v1, rasterizeEdgeXSpansDescending(v0, v2, 0));
        } else {
            rowCount = rasterizeEdgeXSpansAscending(v2, v1, rasterizeEdgeXSpansAscending(v0, v2, 0));
            rasterizeEdgeXSpansDescending(v0, v1, 0);
        }
    } else if (((v2[0] - v0[0]) / (v2[2] - v0[2])) - ((v1[0] - v0[0]) / (v1[2] - v0[2])) < 0.0f) {
        rowCount = rasterizeEdgeXSpansAscending(v0, v2, 0);
        rasterizeEdgeXSpansDescending(v1, v2, rasterizeEdgeXSpansDescending(v0, v1, 0));
    } else {
        rowCount = rasterizeEdgeXSpansAscending(v1, v2, rasterizeEdgeXSpansAscending(v0, v1, 0));
        rasterizeEdgeXSpansDescending(v0, v2, 0);
    }
    start = v0[2];
    end = start + rowCount;
    if (n[1] > 0.0f) {
        for (y = start, span = 0; y <= end; y++, span++) {
            for (x = gTerrainSpanMinX[span], lim = gTerrainSpanMaxX[span]; x <= lim; x++) {
                height = -d / n[1];
                height -= n[0] > 0.0f ? (n[0] * (x + 1)) / n[1] : (n[0] * x) / n[1];
                height -= n[2] > 0.0f ? (n[2] * (y + 1)) / n[1] : (n[2] * y) / n[1];
                height = (s32) (height * heightScale);
                if (height > 127.0f) {
                    clamped = 127.0f;
                } else if (height < -128.0f) {
                    clamped = -128.0f;
                } else {
                    clamped = height;
                }
                gTerrainViewMinHeights[y][x] = clamped;
            }
        }
    } else {
        for (y = start, span = 0; y <= end; y++, span++) {
            for (x = gTerrainSpanMinX[span], lim = gTerrainSpanMaxX[span]; x <= lim; x++) {
                height = -d / n[1];
                height -= n[0] > 0.0f ? (n[0] * (x + 1)) / n[1] : (n[0] * x) / n[1];
                height -= n[2] > 0.0f ? (n[2] * (y + 1)) / n[1] : (n[2] * y) / n[1];
                height = (s32) (height * heightScale);
                if (height > 127.0f) {
                    clamped = 127.0f;
                } else if (height < -128.0f) {
                    clamped = -128.0f;
                } else {
                    clamped = height;
                }
                gTerrainViewMaxHeights[y][x] = clamped;
            }
        }
    }
}

void binPolygonIntoTerrainGrid(Vec3f *poly) {
    Vec3f pts[5];
    f32 *p;
    f32 scale;
    f32 minX, maxX, minZ, maxZ;
    s32 x0, z0, x1, z1;
    s32 i, j, k;
    s32 t;

    maxX = poly[0][0];
    maxZ = poly[0][2];
    p = poly[1];
    scale = 512.0f / gLevelTerrain.heightScale;
    minX = maxX;
    minZ = maxZ;
    do {
        if (p[0] < minX) {
            minX = p[0];
        } else if (maxX < p[0]) {
            maxX = p[0];
        }
        if (p[2] < minZ) {
            minZ = p[2];
        } else if (maxZ < p[2]) {
            maxZ = p[2];
        }
        p += 3;
    } while ((s32) p < (s32) (poly + 5));
    t = minX < 0.0f;
    x0 = (s32) minX - t;
    gTerrainViewMinCellX = x0;
    t = maxX >= 0.0f;
    x1 = (s32) maxX + t;
    gTerrainViewCellCountX = x1;
    t = minZ < 0.0f;
    z0 = (s32) minZ - t;
    gTerrainViewMinCellZ = z0;
    t = maxZ >= 0.0f;
    z1 = (s32) maxZ + t;
    gTerrainViewCellCountZ = z1;
    for (j = 0; j < 5; j++) {
        pts[j][0] = poly[j][0] - x0;
        pts[j][1] = poly[j][1];
        pts[j][2] = poly[j][2] - z0;
    }
    gTerrainViewCellCountX -= gTerrainViewMinCellX;
    gTerrainViewCellCountZ -= gTerrainViewMinCellZ;
    for (i = 0; i < gTerrainViewCellCountZ; i++) {
        for (k = 0; k < gTerrainViewCellCountX; k++) {
            gTerrainViewMaxHeights[i][k] = gTerrainViewMinHeights[i][k] = -0x80;
        }
    }
    scanConvertTriangleToSpanTable(pts[0], pts[1], pts[2], scale);
    scanConvertTriangleToSpanTable(pts[0], pts[2], pts[3], scale);
    scanConvertTriangleToSpanTable(pts[0], pts[3], pts[4], scale);
    scanConvertTriangleToSpanTable(pts[0], pts[4], pts[1], scale);
    scanConvertTriangleToSpanTable(pts[1], pts[4], pts[3], scale);
    scanConvertTriangleToSpanTable(pts[3], pts[2], pts[1], scale);
}

struct GridFace {
    struct GridFace *prev; /* 0x00 */
    struct GridFace *next; /* 0x04 */
    s16 posX;              /* 0x08 */
    s16 posY;              /* 0x0A */
    s16 posZ;              /* 0x0C */
    s16 pad0E;
    u8 lod[5];             /* 0x10 */
    u8 pad15;
    u16 blend[5];          /* 0x16 */
};

struct GridMesh {
    u8 pad00[0x14];
    u16 flags;             /* 0x14 */
    u8 pad16[0xA];
    struct GridFace face;  /* 0x20 */
    u8 pad40[4];
    s8 *heights;
    void *colors;
    u8 pad4C[8];
    u8 litColors[25][4];
};

struct GridNode {
    struct GridNode *next; /* 0x00 */
    struct GridNode *prev; /* 0x04 */
    f32 dist;              /* 0x08 */
    s32 col;               /* 0x0C */
    s32 row;               /* 0x10 */
    struct GridMesh *mesh; /* 0x14 */
}; // size 0x18



struct GridNode *streamTerrainGridCellsByDistance(Vec3f *frustum, Vec3f origin) {
    u16 *tileIndices;
    s32 gridWidth;
    struct GridNode *last;
    struct GridNode *first;
    struct GridNode *node;
    struct GridNode *neighbor;
    struct GridFace *face;
    struct hmp_tile *tileDef;
    u16 *tileIdx;
    s8 *maxH;
    s8 *minH;
    s32 count;
    s32 clip;
    s32 cols;
    s32 rows;
    s32 col;
    s32 row;
    s32 gridRow;
    s32 cellIdx;
    f32 dx;
    f32 dz;
    f32 dist;

    last = NULL;
    first = NULL;
    count = 0;
    clip = 0;
    cols = gTerrainViewCellCountX;
    rows = gTerrainViewCellCountZ;
    dz = ((f32) gTerrainViewMinCellZ - frustum[0][2]) + 0.5f;
    gridWidth = gLevelTerrain.width;
    tileIndices = gLevelTerrain.tile_indices;
    if (gTerrainViewMinCellX < 0) {
        tileIdx = tileIndices;
        clip = 1;
    } else if (gTerrainViewMinCellX >= gridWidth) {
        tileIdx = tileIndices;
        tileIdx += gridWidth - 1;
        clip = 1;
    } else {
        tileIdx = tileIndices;
        tileIdx += gTerrainViewMinCellX;
    }
    if (gTerrainViewMinCellZ >= gLevelTerrain.height) {
        clip = 1;
        tileIdx += gLevelTerrain.width * (gLevelTerrain.height - 1);
    } else if (gTerrainViewMinCellZ < 0) {
        clip = 1;
    } else {
        tileIdx += gLevelTerrain.width * gTerrainViewMinCellZ;
    }
    if (gTerrainViewMinCellX + gTerrainViewCellCountX >= gLevelTerrain.width) {
        clip = 1;
    }
    if (gTerrainViewMinCellZ + gTerrainViewCellCountZ >= gLevelTerrain.height) {
        clip = 1;
    }
    rs64_water_origin((origin[0] - gLevelTerrain.extentX[0]) * 0.5f, (origin[2] - gLevelTerrain.extentZ[0]) * 0.5f);
    for (row = 0; row < rows; row++) {
        dx = ((f32) gTerrainViewMinCellX - frustum[0][0]) + 0.5f;
        for (col = 0; col < cols; col++) {
            cellIdx = col + row * TERRAIN_VIEW_CELLS;
            maxH = &gTerrainViewMaxHeights[0][cellIdx];
            if (*maxH == -0x80 && gTerrainViewMinHeights[0][cellIdx] == *maxH) {
                goto empty;
            }
            tileDef = &gLevelTerrain.tiles[*tileIdx & 0x1FFF];
            if (*maxH < tileDef->min_height || tileDef->max_height < *(minH = &gTerrainViewMinHeights[0][cellIdx])) {
                gTerrainViewMinHeights[0][cellIdx] = 0x7F;
                *maxH = 0x7F;
                gTerrainViewCellNodes[row][col] = NULL;
                goto next;
            }
            node = &((struct GridNode *) gTerrainGridNodePool)[count];
            count++;
            if (count >= gMaxVisibleTerrainCells) {
                break;
            }
            if ((node->mesh = (struct GridMesh *) getGridCellValueAt(col + gTerrainViewMinCellX, row + gTerrainViewMinCellZ, 1)) != NULL) {
                node->col = col;
                node->row = row;
                node->dist = (dx * dx) + (dz * dz);
                touchGridCell((struct GridCellNode *) node->mesh, 1.0f);
            }
            if (node->mesh == NULL) {
                count--;
                *minH = 0x7E;
                *maxH = 0x7E;
                gTerrainViewCellNodes[row][col] = NULL;
                goto next;
            }
            gTerrainViewCellNodes[row][col] = node;
            face = &node->mesh->face;
            face->posX = (((f32) (col + gTerrainViewMinCellX) * 2.0f + gLevelTerrain.extentX[0]) - origin[0]) * 512.0f * 0.5f;
            face->posZ = (((f32) (row + gTerrainViewMinCellZ) * 2.0f + gLevelTerrain.extentZ[0]) - origin[2]) * 512.0f * 0.5f;
            face->posY = 0;
            face->lod[0] = 0;
            if (last == NULL) {
                first = node;
                first->prev = NULL;
                first->next = NULL;
            } else {
                dist = node->dist;
                if (last->dist < dist) {
                    while (last->next != NULL) {
                        if (dist <= last->next->dist) {
                            break;
                        }
                        last = last->next;
                    }
                    neighbor = last->next;
                    node->next = neighbor;
                    if (neighbor != NULL) {
                        neighbor->prev = node;
                    } else {
                        first = node;
                    }
                    node->prev = last;
                    last->next = node;
                } else {
                    while (last->prev != NULL) {
                        if (last->prev->dist <= dist) {
                            break;
                        }
                        last = last->prev;
                    }
                    neighbor = last->prev;
                    node->prev = neighbor;
                    if (neighbor != NULL) {
                        neighbor->next = node;
                    }
                    node->next = last;
                    last->prev = node;
                }
            }
            last = node;
            goto next;
        empty:
            gTerrainViewCellNodes[row][col] = NULL;
        next:
            if (!clip || ((col + gTerrainViewMinCellX) >= 0 && (col + gTerrainViewMinCellX) + 1 < gLevelTerrain.width)) {
                tileIdx++;
            }
            dx += 1.0f;
        }
        if (!clip) {
            tileIdx += gLevelTerrain.width - cols;
        } else {
            if (gTerrainViewMinCellX < 0) {
                tileIdx = gLevelTerrain.tile_indices;
            } else if (gTerrainViewMinCellX >= gLevelTerrain.width) {
                tileIdx = gLevelTerrain.tile_indices + (gLevelTerrain.width - 1);
            } else {
                tileIdx = gLevelTerrain.tile_indices + gTerrainViewMinCellX;
            }
            gridRow = gTerrainViewMinCellZ + row;
            if (gridRow + 1 >= gLevelTerrain.height) {
                tileIdx += gLevelTerrain.width * (gLevelTerrain.height - 1);
            } else if (gridRow >= 0) {
                tileIdx += gLevelTerrain.width * (gridRow + 1);
            }
        }
        dz += 1.0f;
    }
    return first;
}


s32 buildGridCellMeshForFace(struct GridNode *farthest, struct GridFace **nearListOut) {
    struct GridFace *nearList;
    struct GridNode *node;
    struct GridNode *stop;
    struct GridNode *neighbor;
    struct GridFace *face;
    struct GridFace *neighborFace;
    struct GridMesh *mesh;
    struct GridMesh *meshBytes;
    s32 lod;
    s32 cost;
    s32 flags;
    s8 level;
    f32 blend;
    f32 dist;
    s32 row;

    nearList = NULL;
    if (farthest == NULL) {
        return (s32) nearList;
    }
    lod = 0;
    stop = NULL;
    while (farthest->dist < gTerrainLodDistSq[lod + 1]) {
        lod++;
    }
    node = farthest;
    cost = 0;
    while (1) {
        mesh = node->mesh;
        dist = node->dist;
        flags = mesh->flags;
        face = &mesh->face;
        while (dist < gTerrainLodDistSq[lod + 1]) {
            lod++;
            if (lod == 3) {
                stop = node->next;
            }
        }
        switch (lod) {
            case 0:
                cost += 1;
                level = 2;
                blend = 0.0f;
                break;
            case 1:
                cost += 2;
                level = 1;
                blend = (node->dist - gTerrainLodDistSq[2]) / (gTerrainLodDistSq[1] - gTerrainLodDistSq[2]);
                break;
            case 2:
                cost += 2;
                level = 1;
                blend = 0.0f;
                break;
            case 3:
                cost += 3;
                level = 0;
                blend = (node->dist - gTerrainLodDistSq[4]) / (gTerrainLodDistSq[3] - gTerrainLodDistSq[4]);
                break;
            default:
                cost += 3;
                level = 0;
                blend = 0.0f;
                break;
        }
        if (flags & 8) {
            blend = 0.0f;
            level = 1;
            if (gGameSettings.unlockAndSettingsFlags[0] & 0x08000000) {
                meshBytes = node->mesh;
                meshBytes->litColors[24][2] = 0;
                meshBytes->litColors[24][1] = 0;
                meshBytes->litColors[20][2] = 0;
                meshBytes->litColors[20][0] = 0;
                meshBytes->litColors[4][2] = 0;
                meshBytes->litColors[4][0] = 0;
                meshBytes->litColors[0][2] = 0;
                meshBytes->litColors[0][1] = 0;
            }
        } else if (flags & 4) {
            level = 2;
            if (gGameSettings.unlockAndSettingsFlags[0] & 0x08000000) {
                meshBytes = node->mesh;
                meshBytes->litColors[0][2] = 0xFF;
                meshBytes->litColors[0][1] = 0xFF;
                meshBytes->litColors[0][0] = 0xFF;
                meshBytes = node->mesh;
                meshBytes->litColors[4][2] = 0;
                meshBytes->litColors[4][1] = 0;
                meshBytes->litColors[4][0] = 0;
                node->mesh->litColors[20][0] = 0xFF;
                node->mesh->litColors[20][1] = 0xFF;
                node->mesh->litColors[20][2] = 0;
                node->mesh->litColors[24][0] = 0xFF;
                node->mesh->litColors[24][1] = 0;
                node->mesh->litColors[24][2] = 0xFF;
            }
        }
        face->lod[4] = level;
        if (level == 2) {
            face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = level;
            face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = 0;
        } else {
            face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = level;
            face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = (u32) (blend * 65535.0f);
        }
        if (node->mesh->flags & 0xC0) {
            applyWaterTileHeights((struct SelCell *) node->mesh, face, level, flags);
        }
        updateGridCellColors((struct GridCell *) node->mesh);
        if (node->prev == NULL) {
            node->mesh->face.prev = NULL;
            break;
        }
        node->prev->mesh->face.next = &node->mesh->face;
        node->mesh->face.prev = &node->prev->mesh->face;
        if (nearList == NULL && node->dist < gTerrainNearListDistSq) {
            node->prev->mesh->face.next = NULL;
            node->mesh->face.prev = NULL;
            nearList = &node->prev->mesh->face;
            *nearListOut = nearList;
        }
        node = node->prev;
    }
    for (; node != stop; node = node->next) {
        face = &node->mesh->face;
        if (face->lod[0] == 0) {
            row = node->row;
            lod = node->col;
            if (row > 0 && (neighbor = gTerrainViewCellNodes[row - 1][lod]) != NULL && neighbor->mesh->face.lod[0] == 2) {
                face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = face->lod[4] = 1;
                face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = 0;
            } else if (row < gTerrainViewCellCountZ - 1 && (neighbor = gTerrainViewCellNodes[row + 1][lod]) != NULL && neighbor->mesh->face.lod[0] == 2) {
                face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = face->lod[4] = 1;
                face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = 0;
            } else if (lod > 0 && (neighbor = gTerrainViewCellNodes[row][lod - 1]) != NULL && neighbor->mesh->face.lod[0] == 2) {
                face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = face->lod[4] = 1;
                face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = 0;
            } else if (lod < gTerrainViewCellCountX - 1 && (neighbor = gTerrainViewCellNodes[row][lod + 1]) != NULL && neighbor->mesh->face.lod[0] == 2) {
                face->lod[0] = face->lod[1] = face->lod[2] = face->lod[3] = face->lod[4] = 1;
                face->blend[0] = face->blend[1] = face->blend[2] = face->blend[3] = face->blend[4] = 0;
            }
        }
    }
    for (node = farthest; node != NULL; node = node->prev) {
        lod = node->col;
        face = &node->mesh->face;
        row = node->row;
        if (row > 0 && (neighbor = gTerrainViewCellNodes[row - 1][lod]) != NULL) {
            neighborFace = &neighbor->mesh->face;
            if (neighborFace->lod[0] < face->lod[0]) {
                neighborFace->lod[4] = face->lod[3];
                neighborFace->blend[4] = face->blend[3];
            } else {
                face->lod[3] = neighborFace->lod[4];
                face->blend[3] = neighborFace->blend[4];
            }
        }
        if (lod > 0 && (neighbor = gTerrainViewCellNodes[row][lod - 1]) != NULL) {
            neighborFace = &neighbor->mesh->face;
            if (neighborFace->lod[0] < face->lod[0]) {
                neighborFace->lod[2] = face->lod[1];
                neighborFace->blend[2] = face->blend[1];
            } else {
                face->lod[1] = neighborFace->lod[2];
                face->blend[1] = neighborFace->blend[2];
            }
        }
    }
    farthest->mesh->face.next = NULL;
    return cost;
}

struct Mat4x3Box {
    Mat4x3 m;
};

f32 sinf(f32);
f32 cosf(f32);
void recycleGridCellToFreeList(void);
extern s32 gGridLitColorBufCount;
extern s32 gGridLitColorBufsLeft;

extern u8 gCinematicActive;

static void rs64FitTerrainTables(void) {
    f32 reach = 0.0f;
    f32 offset;
    s32 axis;
    s32 i;

    for (i = 1; i < 5; i++) {
        for (axis = 0; axis < 3; axis += 2) {
            offset = fabsf(gTerrainViewFrustum[i][axis] - gTerrainViewFrustum[0][axis]);
            reach = offset > reach ? offset : reach;
        }
    }
    if (reach <= RS64_GROUND_REACH_CELLS) {
        return;
    }
    for (i = 1; i < 5; i++) {
        for (axis = 0; axis < 3; axis++) {
            offset = gTerrainViewFrustum[i][axis] - gTerrainViewFrustum[0][axis];
            gTerrainViewFrustum[i][axis] = gTerrainViewFrustum[0][axis] + offset * RS64_GROUND_REACH_CELLS / reach;
        }
    }
}

s32 buildVisibleTerrainGridAroundCamera(Vec3f origin, s32 nearListOut, f32 fovDegrees) {
    struct Mat4x3Box camMtx;
    Vec3f ray;
    f32 fov;
    f32 halfWidth;
    f32 angle;
    f32 ratio;
    struct Mat4x3Box *camMtxPtr;
    u8 *camera;
    void *farthest;
    s32 colorBuf;

    camera = (u8 *) gSceneViewSlots[0].camera;
    recycleGridCellToFreeList();
    camMtxPtr = (struct Mat4x3Box *) (camera + 0x28);
    colorBuf = (s32) gGridLitColorBufs[gFrameCounter & 1];
    gTerrainViewFrustum[0][0] = (camMtxPtr->m[3][0] - gLevelTerrain.origin[0]) * 0.5f;
    gTerrainViewFrustum[0][1] = (camMtxPtr->m[3][1] - gLevelTerrain.origin[1]) * 0.5f;
    halfWidth = gTerrainViewDistanceScale * -4.0f;
    fov = (fovDegrees + 4.0f) * 0.5f;
    angle = (fov * 3.1415927f) / 180.0f;
    gGridLitColorBufsLeft = gGridLitColorBufCount;
    gTerrainViewFrustum[0][2] = (camMtxPtr->m[3][2] - gLevelTerrain.origin[2]) * 0.5f;
    gGridLitColorBufsFrame = (u8 (*)[100])colorBuf;
    ray[0] = halfWidth;
    ray[1] = -3.0f;
    angle = sinf(angle) / cosf(angle);
    ray[2] = 3.0f / angle;
    angle = sinf(((90.0f - fov) * 3.1415927f) / 180.0f);
    gTerrainFrustumEdgeLength = (gTerrainViewDistance * gTerrainViewDistanceScale) / angle;
    normalize_vector(ray);
    ray[0] *= gTerrainFrustumEdgeLength;
    ray[1] *= gTerrainFrustumEdgeLength;
    ray[2] *= gTerrainFrustumEdgeLength;
    ray[0] *= rs64_terrain_wide_scale(!gCinematicActive, gTerrainViewDistanceScale * 4.0f / 3.0f);
    ratio = rs64_draw_ratio(vec3Length(ray));
    ray[0] *= ratio;
    ray[1] *= ratio;
    ray[2] *= ratio;
    camMtx = *camMtxPtr;
    camMtx.m[3][0] = gTerrainViewFrustum[0][0];
    camMtx.m[3][1] = gTerrainViewFrustum[0][1];
    camMtx.m[3][2] = gTerrainViewFrustum[0][2];
    transformVec3ByMat34(camMtx.m, ray, gTerrainViewFrustum[1]);
    ray[0] = -ray[0];
    transformVec3ByMat34(camMtx.m, ray, gTerrainViewFrustum[2]);
    ray[1] = -ray[1];
    transformVec3ByMat34(camMtx.m, ray, gTerrainViewFrustum[3]);
    ray[0] = -ray[0];
    transformVec3ByMat34(camMtx.m, ray, gTerrainViewFrustum[4]);
    if (rs64_widescreen_wide_scale() > 1.0f) {
        rs64FitTerrainTables();
    }
    origin[0] = 2.0f * (s32) (gTerrainViewFrustum[0][0] + (gLevelTerrain.origin[0] * 0.5f));
    origin[2] = 2.0f * (s32) (gTerrainViewFrustum[0][2] + (gLevelTerrain.origin[2] * 0.5f));
    origin[1] = gLevelTerrain.origin[1];
    binPolygonIntoTerrainGrid(gTerrainViewFrustum);
    farthest = streamTerrainGridCellsByDistance(gTerrainViewFrustum, origin);
    if (farthest == NULL) {
        return 0;
    }
    buildGridCellMeshForFace(farthest, (struct GridFace **) (uintptr_t) (u32) nearListOut);
    return (s32) (uintptr_t) &((struct GridNode *) farthest)->mesh->face;
}

void markLowLodCellsInGrid(f32 minX, f32 maxX, f32 minZ, f32 maxZ) {
    s32 col;
    s32 row;
    s32 lastCol;
    s32 lastRow;
    s32 firstCol;

    firstCol = (s32) ((minX - gLevelTerrain.extentX[0]) * 0.5f);
    if (firstCol < 0) {
        firstCol = 0;
    }
    lastCol = (s32) ((maxX - gLevelTerrain.extentX[0]) * 0.5f);
    if (lastCol >= (s32) gLevelTerrain.width) {
        lastCol = gLevelTerrain.width - 1;
    }
    row = (s32) ((minZ - gLevelTerrain.extentZ[0]) * 0.5f);
    if (row < 0) {
        row = 0;
    }
    lastRow = (s32) ((maxZ - gLevelTerrain.extentZ[0]) * 0.5f);
    if (lastRow >= (s32) gLevelTerrain.height) {
        lastRow = gLevelTerrain.height - 1;
    }
    for (; row <= lastRow; row++) {
        for (col = firstCol; col <= lastCol; col++) {
            gLevelTerrain.tile_indices[col + (row * gLevelTerrain.width)] |= 0x8000;
            gLevelTerrain.tiles[gLevelTerrain.tile_indices[col + (row * gLevelTerrain.width)] & 0x1FFF].flags |= 1;
        }
    }
}

void markHighLodCellsInGrid(f32 minX, f32 maxX, f32 minZ, f32 maxZ) {
    s32 col;
    s32 row;
    s32 lastCol;
    s32 lastRow;
    s32 firstCol;

    firstCol = (s32) ((minX - gLevelTerrain.extentX[0]) * 0.5f);
    if (firstCol < 0) {
        firstCol = 0;
    }
    lastCol = (s32) ((maxX - gLevelTerrain.extentX[0]) * 0.5f);
    if (lastCol >= (s32) gLevelTerrain.width) {
        lastCol = gLevelTerrain.width - 1;
    }
    row = (s32) ((minZ - gLevelTerrain.extentZ[0]) * 0.5f);
    if (row < 0) {
        row = 0;
    }
    lastRow = (s32) ((maxZ - gLevelTerrain.extentZ[0]) * 0.5f);
    if (lastRow >= (s32) gLevelTerrain.height) {
        lastRow = gLevelTerrain.height - 1;
    }
    for (; row <= lastRow; row++) {
        for (col = firstCol; col <= lastCol; col++) {
            gLevelTerrain.tile_indices[col + (row * gLevelTerrain.width)] |= 0x4000;
            gLevelTerrain.tiles[gLevelTerrain.tile_indices[col + (row * gLevelTerrain.width)] & 0x1FFF].flags |= 2;
        }
    }
}

int sprintf(char *, const char *, ...);
s32 get_asset_size_extra(s32, char *);
s32 teardownAssetDma(OSId, void *);
s32 getLevelTimeLimit(void);
extern s32 gDataManifestSlot;
extern OSId gMainLoopWorkerId;

/* The lighting block as an array: the global light at 0x0C is light 0. */
struct LightingView {
    u32 count;                      /* 0x00 */
    struct rgba shadow;             /* 0x04 */
    struct rgba world;              /* 0x08 */
    struct light_object lights[1];  /* 0x0C */
};



#define LIGHTS (((struct LightingView *) hmpFile->light_data)->lights)

/*
 * skipLightList is `const`: that marks its stack home read-only, so sched2 may hoist the reload of skipLightList above the
 * last gWorldLightColor store (needed to match). Variables with several roles, as the target's
 * registers show: `size` is also the tile roughness sum, `i` also the asset handle, `n` also the row.
 * The header declares two parameters; loadLevelAssets passes a third, unused one.
 */
s32 load_level_hmp(const s32 skipLightList, char *levelDir) {
    char path[40];
    Vec3f color;
    s32 size;
    s32 i;
    s32 objectCount;
    s32 n;
    s32 pass;
    s32 col;
    s32 diff;
    s32 tileCount;
    f32 originX;
    f32 originZ;

    sprintf(path, "%s/hmp", levelDir);
    size = get_asset_size_extra(gDataManifestSlot, path);
    {
        u8 *rs64_raw = rs_malloc(size, 0);
        i = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, path, 0);
        setupAssetDma(gMainLoopWorkerId, NULL, (void *) i, 0, size, rs64_raw);
        teardownAssetDma(gMainLoopWorkerId, (void *) i);
        hmpFile = rs64_hmp_load(rs64_raw, size);
        rs_free(rs64_raw);
    }
    gLevelTerrain.tile_indices = hmpFile->tile_indices;
    gLevelTerrain.tiles = hmpFile->tiles;

    tileCount = hmpFile->tile_count;
    for (i = 0; i < tileCount; i++) {
        size = 0;
        for (n = 1; n < 4; n++) {
            for (col = 1; col < 4; col++) {
                diff = gLevelTerrain.tiles[i].height_values[n * 5 + col] - gLevelTerrain.tiles[i].height_values[(col - 1) + n * 5];
                if (diff >= 0) {
                    size += diff;
                } else {
                    size += gLevelTerrain.tiles[i].height_values[(col - 1) + n * 5] - gLevelTerrain.tiles[i].height_values[n * 5 + col];
                }
                diff = gLevelTerrain.tiles[i].height_values[n * 5 + col] - gLevelTerrain.tiles[i].height_values[(col + 1) + n * 5];
                if (diff >= 0) {
                    size += diff;
                } else {
                    size += gLevelTerrain.tiles[i].height_values[(col + 1) + n * 5] - gLevelTerrain.tiles[i].height_values[n * 5 + col];
                }
                diff = gLevelTerrain.tiles[i].height_values[n * 5 + col] - gLevelTerrain.tiles[i].height_values[col + (n - 1) * 5];
                if (diff >= 0) {
                    size += diff;
                } else {
                    size += gLevelTerrain.tiles[i].height_values[col + (n - 1) * 5] - gLevelTerrain.tiles[i].height_values[n * 5 + col];
                }
                diff = gLevelTerrain.tiles[i].height_values[n * 5 + col] - gLevelTerrain.tiles[i].height_values[col + (n + 1) * 5];
                if (diff >= 0) {
                    size += diff;
                } else {
                    size += gLevelTerrain.tiles[i].height_values[col + (n + 1) * 5] - gLevelTerrain.tiles[i].height_values[n * 5 + col];
                }
            }
        }
        if (size < 20) {
            gLevelTerrain.tiles[i].flags |= 1;
        }
    }

    originX = hmpFile->floats[0];
    gLevelTerrain.extentX[0] = originX;
    gLevelTerrain.extentX[1] = originX + hmpFile->width * 2.0f;
    originZ = hmpFile->floats[2];
    gLevelTerrain.extentZ[0] = originZ;
    gLevelTerrain.extentZ[1] = originZ + hmpFile->height * 2.0f;
    gLevelTerrain.extentX[2] = hmpFile->width * 2.0f;
    gLevelTerrain.extentZ[2] = hmpFile->height * 2.0f;
    gLevelTerrain.width = hmpFile->width;
    gLevelTerrain.height = hmpFile->height;
    gLevelTerrain.heightScale = hmpFile->scales[1] * 256.0f;
    gLevelTerrain.origin[0] = originX;
    gLevelTerrain.origin[1] = hmpFile->floats[1];
    gLevelTerrain.origin[2] = originZ;
    rs64_lamps_clear();
    rs64_land_load(gCurrentLevel, gLevelTerrain.tile_indices, gLevelTerrain.tiles, gLevelTerrain.width,
                   gLevelTerrain.height, gLevelTerrain.heightScale, gLevelTerrain.origin[1], originX, originZ);
    gLevelTerrain.cellListHeads = rs_malloc(gLevelTerrain.width * gLevelTerrain.height * 2, 0);
    for (i = 0; i < gLevelTerrain.width * gLevelTerrain.height; i++) {
        gLevelTerrain.cellListHeads[i] = 0xFFFF;
    }
    for (i = 0; i < gLevelTerrain.width * gLevelTerrain.height; i++) {
        if (gLevelTerrain.tiles[gLevelTerrain.tile_indices[i] & 0x1FFF].flags & 1) {
            gLevelTerrain.tile_indices[i] |= 0x8000;
        }
    }

    sprintf(path, "%s_TEX", levelDir);
    size = get_asset_size_extra(gDataManifestSlot, path);
    gLevelTerrain.tex_pointer = rs_malloc(size, 0);
    i = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, path, 0);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *) i, 0, size, gLevelTerrain.tex_pointer);
    teardownAssetDma(gMainLoopWorkerId, (void *) i);
    rs64_hmp_tex_swap(gLevelTerrain.tex_pointer, size);
    for (i = 0; i < hmpFile->texture_count; i++) {
        ((u16 *) gLevelTerrain.tex_pointer)[(i << 1) | 1] = 0xFFFF;
    }

    pass = 0;
    n = 0;
    objectCount = 0;
    initTerrainTextureAnims(hmpFile->texture_count);
    for (; pass < 2; pass++) {
        for (i = 0; i < (s32) hmpFile->light_data->light_object_count; i++) {
            if (LIGHTS[i].active == 0) {
                if (LIGHTS[i].expansionPakOnly != 0 && gGameSettings.expansionPakPresent == 0) {
                    continue;
                }
                if (n > 0 || pass != 0) {
                    continue;
                }
                normalize_vector(LIGHTS[i].location);
                if (LIGHTS[i].mode != 0) {
                    LIGHTS[i].rgb_intensity[0] = -LIGHTS[i].rgb_intensity[0];
                    LIGHTS[i].rgb_intensity[1] = -LIGHTS[i].rgb_intensity[1];
                    LIGHTS[i].rgb_intensity[2] = -LIGHTS[i].rgb_intensity[2];
                }
                if (skipLightList == 0) {
                    gLevelLights[n].next = NULL;
                    if (n == 0) {
                        gLevelLights[0].prev = NULL;
                    } else {
                        gLevelLights[n].prev = &gLevelLights[n - 1];
                        gLevelLights[n - 1].next = &gLevelLights[n];
                    }
                    gLevelLights[n].active = 1;
                    gLevelLights[n].direction[0] = LIGHTS[i].location[0];
                    gLevelLights[n].direction[1] = LIGHTS[i].location[1];
                    gLevelLights[n].direction[2] = LIGHTS[i].location[2];
                    color[0] = LIGHTS[i].rgb_intensity[0] / 255.0f;
                    color[1] = LIGHTS[i].rgb_intensity[1] / 255.0f;
                    color[2] = LIGHTS[i].rgb_intensity[2] / 255.0f;
                    normalize_vector(color);
                    gLevelLights[n].color[0] = color[0];
                    gLevelLights[n].color[1] = color[1];
                    gLevelLights[n].color[2] = color[2];
                }
                gLevelTerrain.lights[n++] = &LIGHTS[i];
            } else if (LIGHTS[i].active == 1) {
                if (LIGHTS[i].mode != 0 && pass == 1) {
                    LIGHTS[i].rgb_intensity[0] = -LIGHTS[i].rgb_intensity[0];
                    LIGHTS[i].rgb_intensity[1] = -LIGHTS[i].rgb_intensity[1];
                    LIGHTS[i].rgb_intensity[2] = -LIGHTS[i].rgb_intensity[2];
                }
                if (pass == 0) {
                    objectCount += linkLightToGridCells((struct DebrisData *)&LIGHTS[i], 0);
                } else {
                    linkLightToGridCells((struct DebrisData *)&LIGHTS[i], 1);
                    if (!LIGHTS[i].intesity_boost) {
                        rs64_lamp_lit(&LIGHTS[i], LIGHTS[i].location, LIGHTS[i].size_scale, LIGHTS[i].rgb_intensity, gLevelTerrain.origin);
                    }
                }
            }
        }
        if (pass == 0) {
            allocAndInitDoublyLinkedNodePool12(objectCount + gMaxVisibleTerrainCells + getLevelTimeLimit());
            if (objectCount == 0) {
                break;
            }
        }
    }
    if (n < 4) {
        gLevelTerrain.lights[n] = NULL;
    }
    gLevelTerrain.shadowColor[0] = hmpFile->light_data->terrain_shadow_color.r;
    gLevelTerrain.shadowColor[1] = hmpFile->light_data->terrain_shadow_color.g;
    gLevelTerrain.shadowColor[2] = hmpFile->light_data->terrain_shadow_color.b;
    gWorldLightColor[0] = hmpFile->light_data->world_light_color.r / 255.0f;
    gWorldLightColor[1] = hmpFile->light_data->world_light_color.g / 255.0f;
    gWorldLightColor[2] = hmpFile->light_data->world_light_color.b / 255.0f;
    if (skipLightList == 0) {
        if (n < 4) {
            gLevelLights[n].next = NULL;
            if (n == 0) {
                gLevelLights[0].prev = NULL;
            } else {
                gLevelLights[n].prev = &gLevelLights[n - 1];
                gLevelLights[n - 1].next = &gLevelLights[n];
            }
            gLevelLights[n].active = 0;
            gLevelLights[n].color[0] = 0.5f;
            gLevelLights[n].color[1] = 0.5f;
            gLevelLights[n].color[2] = 0.5f;
            n++;
        }
        if (n > 0) {
            gSceneViewSlots[0].cam.lights = gLevelLights;
        }
    }
    return 1;
}

struct TerrainRenderNode {
    struct TerrainRenderNode *next; /* 0x00 */
    struct TerrainRenderNode *prev; /* 0x04 */
    struct meshdef0 *unk08;     /* 0x08 */
    struct meshdef0 *unk0C;     /* 0x0C */
    void *unk10;                /* 0x10 */
    s32 unk14;                  /* 0x14 */
    s32 unk18;                  /* 0x18 */
    Mat4x3 mtx;                 /* 0x1C */
    void *unk4C;                /* 0x4C */
    struct meshdef1 *unk50;
    struct meshdef1 *unk54;
    s32 meshFlags;
    void *unk5C;
    s32 unk60;
    s32 unk64;
    s32 unk68;
    void *faceList;
    struct vertex *unk70;
    struct vertex *unk74;
    u32 pad78;
    s32 pad7C;
    void *pad80[10];
    void *unkA8; /* 0xA8 */
    void *unkAC;
    struct meshdef1 *unkB0;
    s32 nearMeshFlags;
    void *unkB8;
    s32 unkBC;
    s32 unkC0;
    s32 unkC4;
    void *nearFaceList;
    struct vertex *unkCC;
    struct vertex *unkD0;
    u32 padD4;
    s32 padD8;
    void *padDC[10];
    u16 childNpc;               /* 0x104: the spline walker NPC spawned with it */
    s32 frameCount;             /* 0x108 */
    Vec3f prevViewDir;          /* 0x10C: last frame's camera forward axis */
}; // size 0x118
_Static_assert(offsetof(struct TerrainRenderNode, unk10) == offsetof(struct meshdef0_inner, meshdef1_pointer), "TerrainRenderNode mesh");
_Static_assert(offsetof(struct TerrainRenderNode, mtx) == offsetof(struct meshdef0_inner, mtx), "TerrainRenderNode mtx");
_Static_assert(offsetof(struct TerrainRenderNode, unk4C) == sizeof(struct meshdef0_inner), "TerrainRenderNode far mesh");
_Static_assert(offsetof(struct TerrainRenderNode, faceList) - offsetof(struct TerrainRenderNode, unk4C) == offsetof(struct meshdef1, facegroup_pointer), "TerrainRenderNode far faces");
_Static_assert(offsetof(struct TerrainRenderNode, unkA8) == sizeof(struct meshdef0_inner) + sizeof(struct meshdef1), "TerrainRenderNode near mesh");
_Static_assert(offsetof(struct TerrainRenderNode, nearFaceList) - offsetof(struct TerrainRenderNode, unkA8) == offsetof(struct meshdef1, facegroup_pointer), "TerrainRenderNode near faces");

struct TerrainRenderArg {
    u8 *camera;
    s32 unk4;
    struct TerrainRenderNode **sceneListHead;
};

s32 getLevelMeshFlagsPrimary(void);
s32 getLevelMeshFlagsSecondary(void);
u8 isTowCableDetached(void);
s32 requestViFlagsSet(s32);
s32 requestViFlagsClear(s32);
extern u32 gMissionFlags;
extern u8 gDebugFreeCameraActive;
extern u8 gCinematicActive;
extern s32 gSceneViSetFlags;
extern s32 gSceneViClearFlags;

s32 terrainRenderNpcHandler(struct NpcContext *self, u16 msg, void *argp) {
    void **slot = (void **)self;
    struct TerrainRenderArg *drawArg;
    void *farthest;
    Vec3f origin;
    Vec3f viewDir;
    struct TerrainRenderNode *terrain;
    u8 checkView;
    f32 far;
    f32 near;
    struct TerrainRenderNode *head;
    f32 (*mtx)[3];

    terrain = slot[1];
    switch (msg) {
        case 2:
            break;
        case 1:
            terrain = rs_malloc(sizeof(struct TerrainRenderNode), 0);
            slot[1] = terrain;
            terrain->unk4C = &terrain->unkA8;
            terrain->unk54 = 0;
            terrain->unk50 = 0;
            terrain->meshFlags = getLevelMeshFlagsPrimary() | 0x80040000;
            terrain->unk5C = 0;
            terrain->unk64 = 0;
            terrain->unk60 = 0;
            terrain->faceList = 0;
            terrain->unk74 = 0;
            terrain->unk70 = 0;
            resetMeshFrameStamp((struct meshdef1 *)&terrain->unk4C);
            terrain->unkA8 = 0;
            terrain->unkAC = &terrain->unk4C;
            terrain->unkB0 = 0;
            terrain->nearMeshFlags = getLevelMeshFlagsSecondary() | 0x80050000;
            terrain->unkB8 = 0;
            terrain->unkC0 = 0;
            terrain->unkBC = 0;
            terrain->nearFaceList = 0;
            terrain->unkD0 = 0;
            terrain->unkCC = 0;
            resetMeshFrameStamp((struct meshdef1 *)&terrain->unkA8);
            terrain->unk0C = 0;
            terrain->unk08 = 0;
            terrain->prev = NULL;
            terrain->next = NULL;
            terrain->unk10 = &terrain->unk4C;
            terrain->unk14 = 0;
            setMat34Identity(terrain->mtx);
            applyScaleToMat3x4(terrain->mtx, 1.0f, gLevelTerrain.heightScale * 0.0625f, 1.0f);
            terrain->frameCount = 0;
            terrain->childNpc = spawnNpcOfType(skyNpcHandler, NULL, 4, 100);
            break;
        case 4:
            drawArg = argp;
            terrain->nearFaceList = 0;
            if (gCurrentLevel == 10) {
                farthest = NULL;
                gTerrainViewDistance = 22.0f;
                rs64_draw_ratio(0.0f);
            } else {
                farthest = (void *) (uintptr_t) (u32) buildVisibleTerrainGridAroundCamera(origin, (s32) (intptr_t) &terrain->nearFaceList, ((struct SceneViewCamera *) drawArg->camera)->fov);
            }
            updateTerrainViewDistance(drawArg->camera);
            far = ((struct SceneViewCamera *) drawArg->camera)->farPlane;
            near = (rs64_n64_far(far) + far) * 0.5f * gFogStartFraction;
            setFogParams(gLevelClearColor.r, gLevelClearColor.g, gLevelClearColor.b, near, 32.0f / (far - near));
            setFogEnabled(1);
            checkView = 0;
            if (gCinematicActive != 1) {
                if (++terrain->frameCount >= 5 && !(gGameSettings.unlockAndSettingsFlags[1] & 1) && !(gMissionFlags & 1)) {
                    checkView = gDebugFreeCameraActive == 0;
                }
            }
            if (checkView == 1) {
                viewDir[0] = gSceneViewSlots[0].camera->mtx.m[0][2];
                viewDir[1] = gSceneViewSlots[0].camera->mtx.m[1][2];
                viewDir[2] = gSceneViewSlots[0].camera->mtx.m[2][2];
                normalize_vector(viewDir);
                if (vec3Dot(viewDir, terrain->prevViewDir) >= 0.9999f) {
                    gSceneViSetFlags |= 0x11;
                    gSceneViClearFlags &= ~0x11;
                    terrain->meshFlags = (terrain->meshFlags & 0xCFFFFFFF) | 0x30000000;
                    terrain->nearMeshFlags = (terrain->meshFlags & 0xCFFFFFFF) | 0x30000000;
                } else {
                    gSceneViClearFlags |= 0x11;
                    gSceneViSetFlags &= ~0x11;
                    terrain->meshFlags &= 0xCFFFFFFF;
                    terrain->nearMeshFlags &= 0xCFFFFFFF;
                }
                if (gCinematicActive == 0 && !(gSceneViSetFlags & 1) && !isTowCableDetached()) {
                    gSceneViSetFlags |= 0x11;
                    gSceneViClearFlags &= ~0x11;
                }
            }
            terrain->prevViewDir[0] = gSceneViewSlots[0].camera->mtx.m[0][2];
            terrain->prevViewDir[1] = gSceneViewSlots[0].camera->mtx.m[1][2];
            terrain->prevViewDir[2] = gSceneViewSlots[0].camera->mtx.m[2][2];
            normalize_vector(terrain->prevViewDir);
            if (farthest != NULL) {
                terrain->faceList = farthest;
                mtx = terrain->mtx;
                buildScaleMat34(mtx, 1.0f, gLevelTerrain.heightScale * 0.0625f, 1.0f);
                translateMat34(mtx, origin[0], origin[1], origin[2]);
                head = *drawArg->sceneListHead;
                terrain->next = head;
                if (head != NULL) {
                    head->prev = terrain;
                }
                *drawArg->sceneListHead = terrain;
                terrain->prev = NULL;
            }
            if (gCinematicActive != 1 || gCurrentLevel != 0x13) {
                slotDispatcherIter(terrain->childNpc, 4, drawArg);
            }
            requestViFlagsSet(gSceneViSetFlags);
            requestViFlagsClear(gSceneViClearFlags);
            break;
    }
    return 1;
}

void rs_free(void *);

void computeGridTileEdgeAdjacencyMasks(void) {
    u8 *masks;
    u16 *cellTile;
    s32 x;
    s32 y;
    s32 i;
    s32 mask;
    u16 neighbor;
    u8 flags;
    struct hmp_tile *tile;
    s32 a;
    s32 d;
    s32 b;
    s32 c;

    masks = rs_malloc(hmpFile->tile_count, 0);
    rs_memset(masks, 0xFF, hmpFile->tile_count);
    cellTile = gLevelTerrain.tile_indices;
    for (y = 0; y < gLevelTerrain.height; y++) {
        for (x = 0; x < gLevelTerrain.width; x++, cellTile++) {
            mask = masks[*cellTile & 0x1FFF];
            if (x > 0) {
                neighbor = gLevelTerrain.tile_indices[y * gLevelTerrain.width + x - 1];
                if (!(neighbor & 0xC000)) {
                    mask &= ~0x10;
                }
                if (!(neighbor & 0x8000)) {
                    mask &= ~1;
                }
            }
            if (x < gLevelTerrain.width - 1) {
                neighbor = gLevelTerrain.tile_indices[y * gLevelTerrain.width + x + 1];
                if (!(neighbor & 0xC000)) {
                    mask &= ~0x20;
                }
                if (!(neighbor & 0x8000)) {
                    mask &= ~2;
                }
            }
            if (y > 0) {
                neighbor = gLevelTerrain.tile_indices[x + (y - 1) * gLevelTerrain.width];
                if (!(neighbor & 0xC000)) {
                    mask &= ~0x40;
                }
                if (!(neighbor & 0x8000)) {
                    mask &= ~4;
                }
            }
            if (y < gLevelTerrain.height - 1) {
                neighbor = gLevelTerrain.tile_indices[x + (y + 1) * gLevelTerrain.width];
                if (!(neighbor & 0xC000)) {
                    mask &= ~0x80;
                }
                if (!(neighbor & 0x8000)) {
                    mask &= ~0x80;
                }
            }
            masks[*cellTile & 0x1FFF] = mask;
        }
    }
    for (i = 0, tile = gLevelTerrain.tiles; i < hmpFile->tile_count; i++, tile++) {
        flags = tile->flags;
        mask = masks[i];
        if (flags & 0x18) {
            continue;
        }
        if (flags & 2) {
            if (mask & 0x40) {
                tile->height_values[1] = tile->height_values[0] + (tile->height_values[2] - tile->height_values[0]) / 2;
                tile->height_values[3] = tile->height_values[2] + (tile->height_values[4] - tile->height_values[2]) / 2;
            }
            if (mask & 0x10) {
                tile->height_values[5] = tile->height_values[0] + (tile->height_values[10] - tile->height_values[0]) / 2;
                tile->height_values[15] = tile->height_values[10] + (tile->height_values[20] - tile->height_values[10]) / 2;
            }
            if (mask & 0x20) {
                tile->height_values[9] = tile->height_values[4] + (tile->height_values[14] - tile->height_values[4]) / 2;
                tile->height_values[19] = tile->height_values[14] + (tile->height_values[24] - tile->height_values[14]) / 2;
            }
            if (mask & 0x80) {
                tile->height_values[21] = tile->height_values[20] + (tile->height_values[22] - tile->height_values[20]) / 2;
                tile->height_values[23] = tile->height_values[22] + (tile->height_values[24] - tile->height_values[22]) / 2;
            }
            tile->height_values[6] = tile->height_values[0] + (tile->height_values[12] - tile->height_values[0]) / 2;
            tile->height_values[7] = tile->height_values[2] + (tile->height_values[12] - tile->height_values[2]) / 2;
            tile->height_values[8] = tile->height_values[2] + (tile->height_values[14] - tile->height_values[2]) / 2;
            tile->height_values[11] = tile->height_values[10] + (tile->height_values[12] - tile->height_values[10]) / 2;
            tile->height_values[13] = tile->height_values[12] + (tile->height_values[14] - tile->height_values[12]) / 2;
            tile->height_values[16] = tile->height_values[10] + (tile->height_values[22] - tile->height_values[10]) / 2;
            tile->height_values[17] = tile->height_values[12] + (tile->height_values[22] - tile->height_values[12]) / 2;
            tile->height_values[18] = tile->height_values[12] + (tile->height_values[24] - tile->height_values[12]) / 2;
        } else if (flags & 1) {
            if (mask & 4) {
                a = tile->height_values[0];
                d = tile->height_values[4] - a;
                tile->height_values[1] = a + d / 4;
                tile->height_values[2] = a + d / 2;
                tile->height_values[3] = a + (d * 3) / 4;
            }
            if (mask & 2) {
                a = tile->height_values[4];
                d = tile->height_values[24] - a;
                tile->height_values[9] = a + d / 4;
                tile->height_values[14] = a + d / 2;
                tile->height_values[19] = a + (d * 3) / 4;
            }
            if (mask & 1) {
                a = tile->height_values[0];
                d = tile->height_values[20] - a;
                tile->height_values[5] = a + d / 4;
                tile->height_values[10] = a + d / 2;
                tile->height_values[15] = a + (d * 3) / 4;
            }
            if (mask & 8) {
                a = tile->height_values[20];
                d = tile->height_values[24] - a;
                tile->height_values[21] = a + d / 4;
                tile->height_values[22] = a + d / 2;
                tile->height_values[23] = a + (d * 3) / 4;
            }
            a = tile->height_values[0];
            d = tile->height_values[24] - a;
            tile->height_values[6] = a + d / 4;
            tile->height_values[12] = a + d / 2;
            tile->height_values[18] = a + (d * 3) / 4;
            b = (tile->height_values[24] - tile->height_values[4]) / 4 + tile->height_values[4];
            a = tile->height_values[6];
            d = b - a;
            tile->height_values[7] = a + d / 3;
            tile->height_values[8] = a + (d * 2) / 3;
            tile->height_values[13] = tile->height_values[12] + (((tile->height_values[24] - tile->height_values[4]) / 2 + tile->height_values[4]) - tile->height_values[12]) / 2;
            c = tile->height_values[18];
            a = ((tile->height_values[20] - tile->height_values[0]) * 3) / 4 + tile->height_values[0];
            d = c - a;
            tile->height_values[16] = a + d / 3;
            tile->height_values[17] = a + (d * 2) / 3;
            a = (tile->height_values[20] - tile->height_values[0]) / 2 + tile->height_values[0];
            tile->height_values[11] = a + (tile->height_values[12] - a) / 2;
        }
    }
    rs_free(masks);
}

void allocAndInitGridCellArray(s32);
void copyLevelClearColor(u8 *);
u16 load_full_header_image(char *);
int sprintf(char *, const char *, ...);
extern u8 gCinematicActive;
extern s32 gSceneViSetFlags;
extern s32 gSceneViClearFlags;

void loadLevelAssets(s32 maxCells) {
    char path[0x28];
    f32 upperY;
    f32 lowerY;

    gMaxVisibleTerrainCells = maxCells;
    sprintf(gLevelDirPath, "level/lv_%c", ((s32) gCurrentLevel < 10) ? gCurrentLevel + '0' : gCurrentLevel + 'W');
    hmpFile = NULL;
    if (gCurrentLevel != 10) {
        allocAndInitGridCellArray(maxCells);
        gTerrainGridNodePool = rs_malloc(maxCells * sizeof(struct GridNode), 0);
    }
    ((s32 (*)(s32, char *, char *)) load_level_hmp)(0, gLevelDirPath, gLevelDirPath);
    loadDatFile(gLevelDirPath);
    sprintf(path, "%s/ref_TM", gLevelDirPath);
    load_full_header_image(path);
    initWaterFromLevelData(&gLevelTerrain, hmpFile->tile_count);
    gFogStartFraction = 0.9f;
    if (gCurrentLevel == 2) {
        gFogStartFraction = 0.3f;
    }
    D_main_bss_80136FAC = 5.0f;
    copyLevelClearColor((u8 *)&gLevelClearColor);
    setClearColor(gLevelClearColor.r, gLevelClearColor.g, gLevelClearColor.b);
    setFogEnabled(1);
    upperY = 2.0f;
    gTerrainViewDistUpper = 16.0f;
    gTerrainViewDistLower = 24.0f;
    gTerrainViewDistance = 16.0f;
    if (gCurrentLevel == 12) {
        upperY = -2.0f;
    }
    lowerY = -8.0f;
    gTerrainViewDistUpperY = upperY;
    if (gCurrentLevel == 12) {
        lowerY = -20.0f;
    }
    gTerrainViewDistLowerY = lowerY;
    gTerrainViewDistanceScale = 1.0f;
    if ((gCinematicActive == 0) && (gCurrentLevel != 0x11)) {
        computeGridTileEdgeAdjacencyMasks();
    }
    gSceneViClearFlags = 0;
    gSceneViSetFlags = 0;
}


void updateTerrainViewDistance(u8 *camera) {
    f32 fogDist;
    f32 cameraY;

    cameraY = gSceneViewSlots[0].camera->mtx.m[3][1];
    if ((gTerrainViewDistUpperY < cameraY) || (gTerrainViewDistUpperY <= gTerrainViewDistLowerY)) {
        gTerrainViewDistance = gTerrainViewDistUpper;
    } else if (cameraY < gTerrainViewDistLowerY) {
        gTerrainViewDistance = gTerrainViewDistLower;
    } else {
        gTerrainViewDistance = gTerrainViewDistUpper + (((gTerrainViewDistLower - gTerrainViewDistUpper) * (cameraY - gTerrainViewDistUpperY)) / (gTerrainViewDistLowerY - gTerrainViewDistUpperY));
    }
    if (gCurrentLevel == 10) {
        gTerrainViewDistance = 22.0f;
    }
    if ((gCurrentLevel == 2) || (gCurrentLevel == 0x13)) {
        gTerrainNearListDistSq = 0.0f;
    } else {
        fogDist = gFogStartFraction * 0.7f;
        gTerrainNearListDistSq = fogDist;
        gTerrainNearListDistSq = fogDist * fogDist * gTerrainViewDistance * gTerrainViewDistance;
    }
    ((struct SceneViewCamera *) camera)->farPlane = rs64_long_far(2.0f * ((gTerrainViewDistance - (gTerrainViewDistance * 0.25f)) + 1.0f));
}

void rs_free(void *);
void freeTerrainTextureCache(void);
void freeGridCellBuffers(void);

void teardownLevelTerrain(void) {
    if (hmpFile != NULL) {
        rs_free(gLevelTerrain.cellListHeads);
        rs_free(gLevelTerrain.tex_pointer);
        rs_free(hmpFile);
        hmpFile = NULL;
    }
    if (gCurrentLevel != 10) {
        freeTerrainTextureCache();
        freeGridCellBuffers();
        rs_free(gDoublyLinkedNodePool12);
        rs_free(gTerrainGridNodePool);
    }
}

void setTerrainViewDistanceScale(f32 scale) {
    gTerrainViewDistanceScale = scale;
}

void setTerrainViewDistanceRange(f32 upper, f32 lower) {
    gTerrainViewDistUpper = upper;
    gTerrainViewDistLower = lower;
}

INCLUDE_ASM("asm/nonmatchings/main/terrain_grid_raster", fake_func_800457CC);
