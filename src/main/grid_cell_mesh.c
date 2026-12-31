// Terrain vertex normals and lighting for the visible grid cells (GridCell, the 0xB8 entries of gGridCells).
// computeGridCell{Corner,Half,Quarter}Normals fill a cell's normal blocks (gGridCellNormals) per level of detail,
// lightGridCellVertices gives its 25 vertices a colour from the ambient, the sun and the static level lights, and
// updateGridCellColors adds point lights into a per-frame buffer. Lights are linked into the cells they reach
// through gDoublyLinkedNodePool12 (linkLightToGridCells, linkPointLightToGridCells); terrainPointLightNpcHandler
// is the NPC that owns a moving, colour-animated point light.
#include "common.h"
#include "main/npc_cues_emitters.h"

#include "main/grid_cell_mesh.h"
#include "hmp.h"
#include "main/npc_slots.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_layer.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "PR/os.h"

/* Same record as struct GridCellNode in main/grid_cell_cache.c. */
typedef struct GridCell {
    /* 0x00 */ u16 prev;
    /* 0x02 */ u16 next;
    /* 0x04 */ u16 clonePrev;       /* clone chain of a cell seen past the map edge */
    /* 0x06 */ u16 cloneNext;
    /* 0x08 */ u16 cloneSource;     /* for a clone (flag 0x20): the cell it copies */
    /* 0x0A */ u16 normalBlocks[5]; /* gGridCellNormals blocks of 5 normals: corners, half steps, quarter steps */
    /* 0x14 */ u16 flags;           /* low 2 bits: normal levels left to compute; 0x20 clone; 0x40/0x80 in water */
    /* 0x16 */ u16 index;
    /* 0x18 */ s16 x;
    /* 0x1A */ s16 z;
    /* 0x1C */ u16 texMapEntry;
    /* 0x1E */ u16 linkNode;        /* its gDoublyLinkedNodePool12 node */
    void *faceLinks[2];
    s16 facePos[3];
    s16 facePad;
    /* 0x30 */ u8 lod;              /* 0 all 25 vertices, 1 corners and half steps, 2 corners only */
    /* 0x31 */ u8 pad31[0x44 - 0x31];
    /* 0x44 */ s8 *heights;
    /* 0x48 */ void *colors;        /* the 25 RGBA vertex colours drawn: litColors, water or point-lit colours */
    /* 0x4C */ u8 pad4C[0x54 - 0x4C];
    /* 0x54 */ u8 litColors[0xB8 - 0x54];
} GridCell; // size 0xB8

extern u16 *gGridNormalBlockStack;
extern u16 gGridNormalBlockStackCount;
/* The header declares these as void * / struct GridCellNode *: view them as this file's types. */
#define GRID_NORMALS ((Vec3f *)gGridCellNormals)
#define GRID_CELLS ((GridCell *)gGridCells)

float sqrtf(float);


s32 reclaimGridNormalBlocks(void) {
    GridCell *cell;
    s32 i;

    cell = &GRID_CELLS[GRID_CELLS[3].next];
    while (gGridNormalBlockStackCount < 10) {
        if (cell->index == 4) {
            return 0;
        }
        if ((cell->cloneNext == 0xFFFF || cell->cloneSource != 0xFFFF) && !(cell->flags & 0x40) && cell->normalBlocks[0] != 0) {
            for (i = 0; cell->normalBlocks[i] != 0; i++) {
                if (i >= 5) {
                    break;
                }
                gGridNormalBlockStack[gGridNormalBlockStackCount++] = cell->normalBlocks[i];
                cell->normalBlocks[i] = 0;
            }
            cell->flags |= 3;
        }
        cell = &GRID_CELLS[cell->next];
    }
    return 1;
}

/* A light: the head has the layout of struct light_object (hmp.h), which the lighting code reads it as. */
typedef struct DebrisData {
    /* 0x00 */ f32 color[3];
    /* 0x0C */ u8 active;
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 intensityBoost; /* nonzero: links into every cell in its square, whatever the height */
    /* 0x0F */ u8 unkF;
    /* 0x10 */ f32 pos[3];
    /* 0x1C */ f32 radius;
    /* 0x20 */ u16 linkNodes[64];   /* its gDoublyLinkedNodePool12 nodes, 0xFFFF-terminated */
    /* 0xA0 */ u32 flags;
    /* 0xA4 */ u8 *frames;
    /* 0xA8 */ u8 frameStart;
    /* 0xA9 */ u8 frameEnd;
    /* 0xAC */ f32 rate;
    /* 0xB0 */ f32 frame;
} DebrisData;

typedef struct DebrisMsg {
    /* 0x00 */ f32 pos[3];
    /* 0x0C */ f32 radius;
    /* 0x10 */ u16 flags;
    /* 0x12 */ u16 unk12;
    /* 0x14 */ u32 frames;
    /* 0x18 */ u8 frameStart;
    /* 0x19 */ u8 frameEnd;
    /* 0x1C */ f32 rate;
} DebrisMsg;

extern u16 gDoublyLinkedNodePool12FreeHead;
extern struct hmp_related_linked_list *gDoublyLinkedNodePool12;
void linkPointLightToGridCells(DebrisData *, u16 *);

void computeGridCellCornerNormals(GridCell *cell, struct hmp_context *ctx) {
    s32 idx;
    s8 *c;
    s8 *left;
    s8 *right;
    s8 *up;
    s8 *down;
    Vec3f *n;
    f32 h;
    f32 hSq;
    f32 dx, dz, len;

    idx = cell->x + cell->z * ctx->width;
    c = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    h = 256.0f / ctx->heightScale;
    if (cell->normalBlocks[0] == 0) {
        if (gGridNormalBlockStackCount == 0 && reclaimGridNormalBlocks() == 0) {
            return;
        }
        cell->normalBlocks[0] = gGridNormalBlockStack[--gGridNormalBlockStackCount];
    }
    n = &GRID_NORMALS[cell->normalBlocks[0]];
    if (cell->x > 0) {
        left = ctx->tiles[ctx->tile_indices[idx - 1] & 0x1FFF].height_values;
    } else {
        left = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->x < ctx->width - 1) {
        right = ctx->tiles[ctx->tile_indices[idx + 1] & 0x1FFF].height_values;
    } else {
        right = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z > 0) {
        up = ctx->tiles[ctx->tile_indices[idx - ctx->width] & 0x1FFF].height_values;
    } else {
        up = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z < ctx->height - 1) {
        down = ctx->tiles[ctx->tile_indices[idx + ctx->width] & 0x1FFF].height_values;
    } else {
        down = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    hSq = h * h;

    dx = left[3] - c[1];
    dz = up[15] - c[5];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[0][0] = dx / len;
    n[0][1] = h / len;
    n[0][2] = dz / len;

    dx = c[3] - right[1];
    dz = up[19] - c[9];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[1][0] = dx / len;
    n[1][1] = h / len;
    n[1][2] = dz / len;

    dx = left[23] - c[21];
    dz = c[15] - down[5];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[2][0] = dx / len;
    n[2][1] = h / len;
    n[2][2] = dz / len;

    dx = c[23] - right[21];
    dz = c[19] - down[9];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[3][0] = dx / len;
    n[3][1] = h / len;
    n[3][2] = dz / len;

    cell->flags = (cell->flags & ~3) | 2;
}

void computeGridCellHalfNormals(GridCell *cell, struct hmp_context *ctx) {
    s32 idx;
    s8 *c;
    s8 *left;
    s8 *right;
    s8 *up;
    s8 *down;
    Vec3f *n;
    f32 h;
    f32 hSq;
    f32 dx, dz, len;

    idx = cell->x + cell->z * ctx->width;
    c = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    h = 256.0f / ctx->heightScale;
    if (cell->normalBlocks[1] == 0) {
        if (gGridNormalBlockStackCount == 0 && reclaimGridNormalBlocks() == 0) {
            return;
        }
        cell->normalBlocks[1] = gGridNormalBlockStack[--gGridNormalBlockStackCount];
    }
    n = &GRID_NORMALS[cell->normalBlocks[1]];
    if (cell->x > 0) {
        left = ctx->tiles[ctx->tile_indices[idx - 1] & 0x1FFF].height_values;
    } else {
        left = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->x < ctx->width - 1) {
        right = ctx->tiles[ctx->tile_indices[idx + 1] & 0x1FFF].height_values;
    } else {
        right = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z > 0) {
        up = ctx->tiles[ctx->tile_indices[idx - ctx->width] & 0x1FFF].height_values;
    } else {
        up = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z < ctx->height - 1) {
        down = ctx->tiles[ctx->tile_indices[idx + ctx->width] & 0x1FFF].height_values;
    } else {
        down = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    hSq = h * h;

    dx = c[1] - c[3];
    dz = up[17] - c[7];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[0][0] = dx / len;
    n[0][1] = h / len;
    n[0][2] = dz / len;

    dx = left[13] - c[11];
    dz = c[5] - c[15];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[1][0] = dx / len;
    n[1][1] = h / len;
    n[1][2] = dz / len;

    dx = c[11] - c[13];
    dz = c[7] - c[17];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[2][0] = dx / len;
    n[2][1] = h / len;
    n[2][2] = dz / len;

    dx = c[13] - right[11];
    dz = c[9] - c[19];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[3][0] = dx / len;
    n[3][1] = h / len;
    n[3][2] = dz / len;

    dx = c[21] - c[23];
    dz = c[17] - down[7];
    len = sqrtfAsm(dx * dx + hSq + dz * dz);
    n[4][0] = dx / len;
    n[4][1] = h / len;
    n[4][2] = dz / len;


    cell->flags = (cell->flags & ~3) | 1;
}

void computeGridCellQuarterNormals(GridCell *cell, struct hmp_context *ctx) {
    s32 idx;
    s8 *c;
    s8 *left;
    s8 *right;
    s8 *up;
    s8 *down;
    s32 i;
    Vec3f *n;
    f32 h;
    f32 dx, dz, len;

    idx = cell->x + cell->z * ctx->width;
    c = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    h = 256.0f / ctx->heightScale;
    if (cell->normalBlocks[2] == 0) {
        if (gGridNormalBlockStackCount < 3 && reclaimGridNormalBlocks() == 0) {
            return;
        }
        cell->normalBlocks[2] = gGridNormalBlockStack[--gGridNormalBlockStackCount];
        cell->normalBlocks[3] = gGridNormalBlockStack[--gGridNormalBlockStackCount];
        cell->normalBlocks[4] = gGridNormalBlockStack[--gGridNormalBlockStackCount];
    }
    if (cell->x > 0) {
        left = ctx->tiles[ctx->tile_indices[idx - 1] & 0x1FFF].height_values;
    } else {
        left = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->x < ctx->width - 1) {
        right = ctx->tiles[ctx->tile_indices[idx + 1] & 0x1FFF].height_values;
    } else {
        right = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z > 0) {
        up = ctx->tiles[ctx->tile_indices[idx - ctx->width] & 0x1FFF].height_values;
    } else {
        up = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }
    if (cell->z < ctx->height - 1) {
        down = ctx->tiles[ctx->tile_indices[idx + ctx->width] & 0x1FFF].height_values;
    } else {
        down = ctx->tiles[ctx->tile_indices[idx] & 0x1FFF].height_values;
    }

    n = &GRID_NORMALS[cell->normalBlocks[2]];
    dx = left[8] - c[6];
    dz = c[0] - c[10];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[0][0] = dx / len;
    n[0][1] = h / len;
    n[0][2] = dz / len;
    for (i = 1; i < 4; i++) {
        dx = c[i + 4] - c[i + 6];
        dz = c[i + 0] - c[i + 10];
        len = sqrtfAsm(dx * dx + h * h + dz * dz);
        n[i][0] = dx / len;
        n[i][1] = h / len;
        n[i][2] = dz / len;
    }
    dx = c[8] - right[6];
    dz = c[4] - c[14];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[4][0] = dx / len;
    n[4][1] = h / len;
    n[4][2] = dz / len;

    n = &GRID_NORMALS[cell->normalBlocks[3]];
    dx = left[18] - c[16];
    dz = c[10] - c[20];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[0][0] = dx / len;
    n[0][1] = h / len;
    n[0][2] = dz / len;
    for (i = 1; i < 4; i++) {
        dx = c[i + 14] - c[i + 16];
        dz = c[i + 10] - c[i + 20];
        len = sqrtfAsm(dx * dx + h * h + dz * dz);
        n[i][0] = dx / len;
        n[i][1] = h / len;
        n[i][2] = dz / len;
    }
    dx = c[18] - right[16];
    dz = c[14] - c[24];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[4][0] = dx / len;
    n[4][1] = h / len;
    n[4][2] = dz / len;

    n = &GRID_NORMALS[cell->normalBlocks[4]];
    dx = c[0] - c[2];
    dz = up[16] - c[6];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[0][0] = dx / len;
    n[0][1] = h / len;
    n[0][2] = dz / len;
    dx = c[2] - c[4];
    dz = up[18] - c[8];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[1][0] = dx / len;
    n[1][1] = h / len;
    n[1][2] = dz / len;
    dx = c[10] - c[12];
    dz = c[6] - c[16];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[2][0] = dx / len;
    n[2][1] = h / len;
    n[2][2] = dz / len;
    dx = c[12] - c[14];
    dz = c[8] - c[18];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[3][0] = dx / len;
    n[3][1] = h / len;
    n[3][2] = dz / len;
    dx = c[20] - c[22];
    dz = c[16] - down[6];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[4][0] = dx / len;
    n[4][1] = h / len;
    n[4][2] = dz / len;

    n = &GRID_NORMALS[cell->normalBlocks[0]];
    dx = c[22] - c[24];
    dz = c[18] - down[8];
    len = sqrtfAsm(dx * dx + h * h + dz * dz);
    n[4][0] = dx / len;
    n[4][1] = h / len;
    n[4][2] = dz / len;

    cell->flags &= ~3;
}

void computeTerrainVertexColor(u8 *out, f32 *normal, struct light_object **lights, f32 x, f32 y, f32 z) {
    struct light_object *light;
    struct light_object *sun;
    f32 r, g, b;
    f32 d;
    f32 dot, distSq, t, radius;

    sun = gLevelTerrain.lights[0];
    dot = normal[0] * sun->location[0] + normal[1] * sun->location[1] + normal[2] * sun->location[2];
    if (dot > 0.0f) {
        r = gLevelTerrain.shadowColor[0] + sun->rgb_intensity[0] * dot;
        g = gLevelTerrain.shadowColor[1] + sun->rgb_intensity[1] * dot;
        b = gLevelTerrain.shadowColor[2] + sun->rgb_intensity[2] * dot;
    } else {
        r = gLevelTerrain.shadowColor[0];
        g = gLevelTerrain.shadowColor[1];
        b = gLevelTerrain.shadowColor[2];
    }
    light = *lights++;
    while (light != NULL) {
        if (light->intesity_boost) {
            distSq = x - light->location[0];
            if (distSq < 0.0f) {
                distSq = -distSq;
            }
            dot = z - light->location[2];
            if (dot < 0.0f) {
                dot = -dot;
            }
            radius = light->size_scale;
            if (!(radius <= distSq) && !(radius <= dot)) {
                if (dot < distSq) {
                    t = 1.0f - distSq / radius;
                } else {
                    t = 1.0f - dot / radius;
                }
                dot = sqrtfAsm(t);
                goto accum;
            }
        } else {
            distSq = x - light->location[0];
            dot = normal[0] * distSq;
            distSq *= distSq;
            d = y - light->location[1];
            dot += normal[1] * d;
            distSq += d * d;
            d = z - light->location[2];
            dot += normal[2] * d;
            distSq += d * d;
            if (0.01f < dot) {
                radius = light->size_scale;
                if (distSq < radius * radius) {
                    if (distSq < 0.0001f) {
                        r += light->rgb_intensity[0];
                        g += light->rgb_intensity[1];
                        b += light->rgb_intensity[2];
                    } else {
                        dot *= 1.0f / sqrtfAsm(distSq) - 1.0f / radius;
accum:
                        r += light->rgb_intensity[0] * dot;
                        g += light->rgb_intensity[1] * dot;
                        b += light->rgb_intensity[2] * dot;
                    }
                }
            }
        }
        light = *lights++;
    }
    if (r >= 256.0f) {
        out[0] = 255;
    } else if (r < 0.0f) {
        out[0] = 0;
    } else {
        out[0] = (u32)r;
    }
    if (g >= 256.0f) {
        out[1] = 255;
    } else if (g < 0.0f) {
        out[1] = 0;
    } else {
        out[1] = (u32)g;
    }
    if (b >= 256.0f) {
        out[2] = 255;
    } else if (b < 0.0f) {
        out[2] = 0;
    } else {
        out[2] = (u32)b;
    }
}


void lightGridCellVertices(GridCell *cell) {
    struct light_object *lights[10];
    s32 count;
    s32 n;
    s8 *heights;
    Vec3f *normals;
    f32 fx, fz, heightScale;

    count = 0;
    if (gLevelTerrain.cellListHeads != NULL) {
        n = gLevelTerrain.cellListHeads[cell->x + cell->z * gLevelTerrain.width];
        if (n != 0xFFFF) {
            for (n = gDoublyLinkedNodePool12[n & 0x7FFF].next; n != 0xFFFF; n = gDoublyLinkedNodePool12[n].next) {
                if (gDoublyLinkedNodePool12[n].kind == 2) {
                    lights[count++] = (struct light_object *)gDoublyLinkedNodePool12[n].payload;
                }
                if (count >= 9) {
                    break;
                }
            }
        }
    }
    lights[count] = NULL;
    do { // needed to match: keeps the lights[count] store ahead of the code below
    } while (0);
    heightScale = gLevelTerrain.heightScale * 0.00390625f * 0.5f;
    normals = &GRID_NORMALS[cell->normalBlocks[0]];
    heights = cell->heights;
    fx = cell->x;
    fz = cell->z;
    computeTerrainVertexColor(&cell->litColors[0 * 4], *normals++, lights, fx + 0.0f, heights[0] * heightScale, fz + 0.0f);
    computeTerrainVertexColor(&cell->litColors[4 * 4], *normals++, lights, fx + 1.0f, heights[4] * heightScale, fz + 0.0f);
    computeTerrainVertexColor(&cell->litColors[20 * 4], *normals++, lights, fx + 0.0f, heights[20] * heightScale, fz + 1.0f);
    computeTerrainVertexColor(&cell->litColors[24 * 4], *normals++, lights, fx + 1.0f, heights[24] * heightScale, fz + 1.0f);
    if (cell->lod < 2) {
        normals = &GRID_NORMALS[cell->normalBlocks[1]];
        computeTerrainVertexColor(&cell->litColors[2 * 4], *normals++, lights, fx + 0.5f, heights[2] * heightScale, fz + 0.0f);
        computeTerrainVertexColor(&cell->litColors[10 * 4], *normals++, lights, fx + 0.0f, heights[10] * heightScale, fz + 0.5f);
        computeTerrainVertexColor(&cell->litColors[12 * 4], *normals++, lights, fx + 0.5f, heights[12] * heightScale, fz + 0.5f);
        computeTerrainVertexColor(&cell->litColors[14 * 4], *normals++, lights, fx + 1.0f, heights[14] * heightScale, fz + 0.5f);
        computeTerrainVertexColor(&cell->litColors[22 * 4], *normals++, lights, fx + 0.5f, heights[22] * heightScale, fz + 1.0f);
        if (cell->lod == 0) {
            normals = &GRID_NORMALS[cell->normalBlocks[2]];
            computeTerrainVertexColor(&cell->litColors[5 * 4], *normals++, lights, fx + 0.0f, heights[5] * heightScale, fz + 0.25f);
            computeTerrainVertexColor(&cell->litColors[6 * 4], *normals++, lights, fx + 0.25f, heights[6] * heightScale, fz + 0.25f);
            computeTerrainVertexColor(&cell->litColors[7 * 4], *normals++, lights, fx + 0.5f, heights[7] * heightScale, fz + 0.25f);
            computeTerrainVertexColor(&cell->litColors[8 * 4], *normals++, lights, fx + 0.75f, heights[8] * heightScale, fz + 0.25f);
            computeTerrainVertexColor(&cell->litColors[9 * 4], *normals++, lights, fx + 1.0f, heights[9] * heightScale, fz + 0.25f);
            normals = &GRID_NORMALS[cell->normalBlocks[3]];
            computeTerrainVertexColor(&cell->litColors[15 * 4], *normals++, lights, fx + 0.0f, heights[15] * heightScale, fz + 0.75f);
            computeTerrainVertexColor(&cell->litColors[16 * 4], *normals++, lights, fx + 0.25f, heights[16] * heightScale, fz + 0.75f);
            computeTerrainVertexColor(&cell->litColors[17 * 4], *normals++, lights, fx + 0.5f, heights[17] * heightScale, fz + 0.75f);
            computeTerrainVertexColor(&cell->litColors[18 * 4], *normals++, lights, fx + 0.75f, heights[18] * heightScale, fz + 0.75f);
            computeTerrainVertexColor(&cell->litColors[19 * 4], *normals++, lights, fx + 1.0f, heights[19] * heightScale, fz + 0.75f);
            normals = &GRID_NORMALS[cell->normalBlocks[4]];
            computeTerrainVertexColor(&cell->litColors[1 * 4], *normals++, lights, fx + 0.25f, heights[1] * heightScale, fz + 0.0f);
            computeTerrainVertexColor(&cell->litColors[3 * 4], *normals++, lights, fx + 0.75f, heights[3] * heightScale, fz + 0.0f);
            computeTerrainVertexColor(&cell->litColors[11 * 4], *normals++, lights, fx + 0.25f, heights[11] * heightScale, fz + 0.5f);
            computeTerrainVertexColor(&cell->litColors[13 * 4], *normals++, lights, fx + 0.75f, heights[13] * heightScale, fz + 0.5f);
            computeTerrainVertexColor(&cell->litColors[21 * 4], *normals++, lights, fx + 0.25f, heights[21] * heightScale, fz + 1.0f);
            normals = &GRID_NORMALS[cell->normalBlocks[0]];
            computeTerrainVertexColor(&cell->litColors[23 * 4], normals[4], lights, fx + 0.75f, heights[23] * heightScale, fz + 1.0f);
        }
    }
}

s32 linkLightToGridCells(DebrisData *light, s32 link) {
    struct hmp_context *ctx;
    struct hmp_tile *tile;
    f32 radiusSq, heightScale;
    f32 dz, dx, dy, d;
    s32 z0, z1, x0, x1;
    s32 count;
    s32 off;
    s32 idx;
    s32 n;
    s32 head;

    light->pos[0] *= 0.5f;
    light->pos[1] *= 0.5f;
    light->pos[2] *= 0.5f;
    light->radius *= 0.5f;
    ctx = &gLevelTerrain;
    radiusSq = light->radius * light->radius;
    heightScale = ctx->heightScale * 0.00390625f * 0.5f;
    count = 0;
    z0 = light->pos[2] - light->radius;
    if (z0 < 0) {
        z0 = 0;
    }
    z1 = light->pos[2] + light->radius;
    if (z1 >= ctx->height) {
        z1 = ctx->height - 1;
    }
    x1 = light->pos[0] + light->radius;
    if (x1 >= ctx->width) {
        x1 = ctx->width - 1;
    }
    if (z0 <= z1) {
    do {
        x0 = light->pos[0] - light->radius;
        if (x0 < 0) {
            x0 = 0;
        }
        idx = x0 + z0 * gLevelTerrain.width;
        off = idx;
        for (; x0 <= x1; x0++) {
            tile = &gLevelTerrain.tiles[gLevelTerrain.tile_indices[off] & 0x1FFF];
            dz = light->pos[2] - z0;
            if (0.0f < dz) {
                dz -= 1.0f;
            }
            dx = light->pos[0] - x0;
            if (0.0f < dx) {
                dx -= 1.0f;
            }
            dy = tile->min_height * heightScale - light->pos[1];
            if (dy < 0.0f) {
                dy = light->pos[1] - tile->max_height * heightScale;
                if (dy < 0.0f) {
                    dy = 0.0f;
                }
            }
            d = dx * dx + dy * dy + dz * dz;
            if (light->intensityBoost != 0 || d < radiusSq) {
                count++;
                if (!link) {
                    continue;
                }
                head = gDoublyLinkedNodePool12FreeHead;
                if (head == 0xFFFF) {
                    return count;
                }
                n = gDoublyLinkedNodePool12[head].next;
                if (n != 0xFFFF) {
                    gDoublyLinkedNodePool12[n].prev = gDoublyLinkedNodePool12[head].prev;
                }
                n = gDoublyLinkedNodePool12[head].prev;
                if (n != 0xFFFF) {
                    gDoublyLinkedNodePool12[n].next = gDoublyLinkedNodePool12[head].next;
                } else {
                    gDoublyLinkedNodePool12FreeHead = gDoublyLinkedNodePool12[head].next;
                }
                n = gLevelTerrain.cellListHeads[off];
                if (n != 0xFFFF) {
                    n &= 0x7FFF;
                    while (gDoublyLinkedNodePool12[n].kind != 2) {
                        if (gDoublyLinkedNodePool12[n].next == 0xFFFF) {
                            gDoublyLinkedNodePool12[n].next = head;
                            gDoublyLinkedNodePool12[head].prev = n;
                            n = 0xFFFF;
                            gDoublyLinkedNodePool12[head].next = 0xFFFF;
                            break;
                        }
                        n = gDoublyLinkedNodePool12[n].next;
                    }
                    if (n != 0xFFFF) {
                        gDoublyLinkedNodePool12[head].prev = gDoublyLinkedNodePool12[n].prev;
                        if (gDoublyLinkedNodePool12[head].prev != 0xFFFF) {
                            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12[n].prev].next = head;
                        } else {
                            gLevelTerrain.cellListHeads[off] = head;
                        }
                        gDoublyLinkedNodePool12[head].next = n;
                        gDoublyLinkedNodePool12[n].prev = head;
                    }
                } else {
                    gDoublyLinkedNodePool12[head].prev = n;
                    gDoublyLinkedNodePool12[head].next = n;
                    gLevelTerrain.cellListHeads[off] = head;
                }
                gDoublyLinkedNodePool12[head].kind = 2;
                gDoublyLinkedNodePool12[head].cellIndex = idx;
                gDoublyLinkedNodePool12[head].payload = (u32)light;
            }
            off++;
            idx++;
        }
    } while (++z0 <= z1);
    }
    if (!link) {
        light->pos[0] = 2.0f * light->pos[0];
        light->pos[1] = 2.0f * light->pos[1];
        light->pos[2] = 2.0f * light->pos[2];
        light->radius = 2.0f * light->radius;
    }
    return count;
}


void addPointLightsToVertexColor(u8 *out, f32 *normal, struct light_object **lights, u8 *base, f32 x, f32 y, f32 z) {
    struct light_object *light;
    f32 r, g, b;
    f32 d;
    f32 dot, distSq, radius;

    light = *lights++;
    r = base[0];
    g = base[1];
    b = base[2];
    while (light != NULL) {
        distSq = x - light->location[0];
        dot = normal[0] * distSq;
        distSq *= distSq;
        d = y - light->location[1];
        dot += normal[1] * d;
        distSq += d * d;
        d = z - light->location[2];
        dot += normal[2] * d;
        distSq += d * d;
        if (0.01f < dot) {
            radius = light->size_scale;
            if (distSq < radius * radius) {
                if (distSq < 0.0001f) {
                    r += light->rgb_intensity[0];
                    g += light->rgb_intensity[1];
                    b += light->rgb_intensity[2];
                } else {
                    dot *= 1.0f / sqrtfAsm(distSq) - 1.0f / radius;
                    r += light->rgb_intensity[0] * dot;
                    g += light->rgb_intensity[1] * dot;
                    b += light->rgb_intensity[2] * dot;
                }
            }
        }
        light = *lights++;
    }
    if (r >= 256.0f) {
        out[0] = 255;
    } else if (r < 0.0f) {
        out[0] = 0;
    } else {
        out[0] = (u32)r;
    }
    if (g >= 256.0f) {
        out[1] = 255;
    } else if (g < 0.0f) {
        out[1] = 0;
    } else {
        out[1] = (u32)g;
    }
    if (b >= 256.0f) {
        out[2] = 255;
    } else if (b < 0.0f) {
        out[2] = 0;
    } else {
        out[2] = (u32)b;
    }
}

extern s32 gGridLitColorBufsLeft;

void updateGridCellColors(GridCell *cell) {
    GridCell *source;
    struct light_object *lights[9];
    s32 count;
    s32 n;
    u16 mode;
    u8 *baseColors;
    u8 *out;
    s8 *heights;
    Vec3f *normals;
    f32 fx, fz, heightScale;

    if (cell->flags & 0x20) {
        if (cell->flags & 0x40) {
            cell->colors = getWaterCellColors((struct LblCell *)cell);
            return;
        }
        source = &GRID_CELLS[cell->cloneSource];
        if (!(source->flags & 0x40)) {
            mode = source->flags & 3;
            if (mode == 0) {
                cell->colors = source->litColors;
                return;
            }
            if (source->lod < 3 && mode == 3) {
                computeGridCellCornerNormals(source, &gLevelTerrain);
            }
            if (source->lod < 2 && (source->flags & 3) == 2) {
                computeGridCellHalfNormals(source, &gLevelTerrain);
            }
            if (source->lod == 0) {
                computeGridCellQuarterNormals(source, &gLevelTerrain);
            }
            lightGridCellVertices(source);
        }
        cell->colors = source->litColors;
        return;
    }
    if (!(cell->flags & 0x40)) {
        mode = cell->flags & 3;
        if (cell->lod < mode) {
            if (cell->lod < 3 && mode == 3) {
                computeGridCellCornerNormals(cell, &gLevelTerrain);
            }
            if (cell->lod < 2 && (cell->flags & 3) == 2) {
                computeGridCellHalfNormals(cell, &gLevelTerrain);
            }
            if (cell->lod == 0) {
                computeGridCellQuarterNormals(cell, &gLevelTerrain);
            }
            lightGridCellVertices(cell);
            cell->litColors[3] = 1;
        }
    }
    baseColors = cell->litColors;
    if (cell->flags & 0xC0) {
        baseColors = getWaterCellColors((struct LblCell *)cell);
    }
    n = gDoublyLinkedNodePool12[cell->linkNode].next;
    if (n == 0xFFFF || gDoublyLinkedNodePool12[n].kind != 1) {
        cell->colors = baseColors;
        return;
    }
    if (gGridLitColorBufsLeft <= 0) {
        cell->colors = cell->litColors;
        return;
    }
    gGridLitColorBufsLeft--;
    out = gGridLitColorBufsFrame[gGridLitColorBufsLeft];
    cell->colors = out;
    count = 0;
    do {
        lights[count++] = (struct light_object *)gDoublyLinkedNodePool12[n].payload;
        n = gDoublyLinkedNodePool12[n].next;
    } while (n != 0xFFFF && gDoublyLinkedNodePool12[n].kind == 1 && count < 8);
    lights[count] = NULL;
    fx = cell->x;
    heightScale = gLevelTerrain.heightScale * 0.00390625f * 0.5f;
    heights = cell->heights;
    fz = cell->z;
    normals = &GRID_NORMALS[cell->normalBlocks[0]];
    addPointLightsToVertexColor(&out[0 * 4], *normals++, lights, &baseColors[0 * 4], fx + 0.0f, heights[0] * heightScale, fz + 0.0f);
    addPointLightsToVertexColor(&out[4 * 4], *normals++, lights, &baseColors[4 * 4], fx + 1.0f, heights[4] * heightScale, fz + 0.0f);
    addPointLightsToVertexColor(&out[20 * 4], *normals++, lights, &baseColors[20 * 4], fx + 0.0f, heights[20] * heightScale, fz + 1.0f);
    addPointLightsToVertexColor(&out[24 * 4], *normals++, lights, &baseColors[24 * 4], fx + 1.0f, heights[24] * heightScale, fz + 1.0f);
    if (cell->lod < 2) {
        normals = &GRID_NORMALS[cell->normalBlocks[1]];
        addPointLightsToVertexColor(&out[2 * 4], *normals++, lights, &baseColors[2 * 4], fx + 0.5f, heights[2] * heightScale, fz + 0.0f);
        addPointLightsToVertexColor(&out[10 * 4], *normals++, lights, &baseColors[10 * 4], fx + 0.0f, heights[10] * heightScale, fz + 0.5f);
        addPointLightsToVertexColor(&out[12 * 4], *normals++, lights, &baseColors[12 * 4], fx + 0.5f, heights[12] * heightScale, fz + 0.5f);
        addPointLightsToVertexColor(&out[14 * 4], *normals++, lights, &baseColors[14 * 4], fx + 1.0f, heights[14] * heightScale, fz + 0.5f);
        addPointLightsToVertexColor(&out[22 * 4], *normals++, lights, &baseColors[22 * 4], fx + 0.5f, heights[22] * heightScale, fz + 1.0f);
        if (cell->lod == 0) {
            normals = &GRID_NORMALS[cell->normalBlocks[2]];
            addPointLightsToVertexColor(&out[5 * 4], *normals++, lights, &baseColors[5 * 4], fx + 0.0f, heights[5] * heightScale, fz + 0.25f);
            addPointLightsToVertexColor(&out[6 * 4], *normals++, lights, &baseColors[6 * 4], fx + 0.25f, heights[6] * heightScale, fz + 0.25f);
            addPointLightsToVertexColor(&out[7 * 4], *normals++, lights, &baseColors[7 * 4], fx + 0.5f, heights[7] * heightScale, fz + 0.25f);
            addPointLightsToVertexColor(&out[8 * 4], *normals++, lights, &baseColors[8 * 4], fx + 0.75f, heights[8] * heightScale, fz + 0.25f);
            addPointLightsToVertexColor(&out[9 * 4], *normals++, lights, &baseColors[9 * 4], fx + 1.0f, heights[9] * heightScale, fz + 0.25f);
            normals = &GRID_NORMALS[cell->normalBlocks[3]];
            addPointLightsToVertexColor(&out[15 * 4], *normals++, lights, &baseColors[15 * 4], fx + 0.0f, heights[15] * heightScale, fz + 0.75f);
            addPointLightsToVertexColor(&out[16 * 4], *normals++, lights, &baseColors[16 * 4], fx + 0.25f, heights[16] * heightScale, fz + 0.75f);
            addPointLightsToVertexColor(&out[17 * 4], *normals++, lights, &baseColors[17 * 4], fx + 0.5f, heights[17] * heightScale, fz + 0.75f);
            addPointLightsToVertexColor(&out[18 * 4], *normals++, lights, &baseColors[18 * 4], fx + 0.75f, heights[18] * heightScale, fz + 0.75f);
            addPointLightsToVertexColor(&out[19 * 4], *normals++, lights, &baseColors[19 * 4], fx + 1.0f, heights[19] * heightScale, fz + 0.75f);
            normals = &GRID_NORMALS[cell->normalBlocks[4]];
            addPointLightsToVertexColor(&out[1 * 4], *normals++, lights, &baseColors[1 * 4], fx + 0.25f, heights[1] * heightScale, fz + 0.0f);
            addPointLightsToVertexColor(&out[3 * 4], *normals++, lights, &baseColors[3 * 4], fx + 0.75f, heights[3] * heightScale, fz + 0.0f);
            addPointLightsToVertexColor(&out[11 * 4], *normals++, lights, &baseColors[11 * 4], fx + 0.25f, heights[11] * heightScale, fz + 0.5f);
            addPointLightsToVertexColor(&out[13 * 4], *normals++, lights, &baseColors[13 * 4], fx + 0.75f, heights[13] * heightScale, fz + 0.5f);
            addPointLightsToVertexColor(&out[21 * 4], *normals++, lights, &baseColors[21 * 4], fx + 0.25f, heights[21] * heightScale, fz + 1.0f);
            normals = &GRID_NORMALS[cell->normalBlocks[0]];
            addPointLightsToVertexColor(&out[23 * 4], normals[4], lights, &baseColors[23 * 4], fx + 0.75f, heights[23] * heightScale, fz + 1.0f);
        }
    }
}

void linkPointLightToGridCells(DebrisData *light, u16 *out) {
    struct hmp_related_linked_list *node;
    struct hmp_tile *tile;
    u16 *tilep;
    u16 *listp;
    f32 x, y, z, r;
    f32 heightScale;
    f32 dz, dx, d, dy;
    s32 z0, z1, x0, x1;
    s32 xi;
    s32 idx;
    s32 budget;
    s32 n;
    u16 head;

    r = light->radius;
    z = light->pos[2];
    x = light->pos[0];
    y = light->pos[1];
    z0 = z - r;
    heightScale = gLevelTerrain.heightScale * 0.00390625f * 0.5f;
    if (z0 < 0) {
        z0 = 0;
    }
    z1 = z + r;
    if (z1 >= gLevelTerrain.height) {
        z1 = gLevelTerrain.height - 1;
    }
    x1 = x + r;
    if (x1 >= gLevelTerrain.width) {
        x1 = gLevelTerrain.width - 1;
    }
    x0 = x - r;
    if (x0 < 0) {
        x0 = 0;
    }
    idx = x0 + z0 * gLevelTerrain.width;
    x1 -= x0;
    budget = 64;
    x -= x0;
    tilep = &gLevelTerrain.tile_indices[idx];
    listp = &gLevelTerrain.cellListHeads[idx];
    x0 = gLevelTerrain.width - x1 - 1;
    r *= r;
    for (; z0 <= z1; z0++) {
        dz = z - z0;
        if (0.5f < dz) {
            dz -= 1.0f;
        }
        dz *= dz;
        for (xi = 0; xi <= x1; xi++) {
            dx = x - xi;
            if (0.5f < dx) {
                dx -= 1.0f;
            }
            d = dz + dx * dx;
            if (d < r) {
                tile = (struct hmp_tile *)((*tilep & 0x1FFF) * sizeof(struct hmp_tile) + (u32)gLevelTerrain.tiles);
                dy = tile->min_height * heightScale - y;
                if (dy < 0.0f) {
                    dy = y - tile->max_height * heightScale;
                    if (dy < 0.0f) {
                        dy = 0.0f;
                    }
                }
                if (d + dy * dy < r) {
                    if (gDoublyLinkedNodePool12FreeHead == 0xFFFF) {
                        *out = 0xFFFF;
                        return;
                    }
                    node = &gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead];
                    *out++ = gDoublyLinkedNodePool12FreeHead;
                    n = *listp;
                    if (n != 0xFFFF) {
                        n &= 0x7FFF;
                        while (gDoublyLinkedNodePool12[n].kind == 0) {
                            if (gDoublyLinkedNodePool12[n].next == 0xFFFF) {
                                gDoublyLinkedNodePool12[n].next = gDoublyLinkedNodePool12FreeHead;
                                node->prev = n;
                                n = 0xFFFF;
                                head = node->next;
                                node->next = 0xFFFF;
                                gDoublyLinkedNodePool12FreeHead = head;
                                break;
                            }
                            n = gDoublyLinkedNodePool12[n].next;
                        }
                        if (n != 0xFFFF) {
                            node->prev = gDoublyLinkedNodePool12[n].prev;
                            if (node->prev != 0xFFFF) {
                                gDoublyLinkedNodePool12[gDoublyLinkedNodePool12[n].prev].next = gDoublyLinkedNodePool12FreeHead;
                            } else {
                                *listp = gDoublyLinkedNodePool12FreeHead;
                            }
                            gDoublyLinkedNodePool12[n].prev = gDoublyLinkedNodePool12FreeHead;
                            head = node->next;
                            node->next = n;
                            gDoublyLinkedNodePool12FreeHead = head;
                        }
                    } else {
                        *listp = gDoublyLinkedNodePool12FreeHead;
                        head = node->next;
                        node->prev = 0xFFFF;
                        node->next = 0xFFFF;
                        gDoublyLinkedNodePool12FreeHead = head;
                    }
                    budget--;
                    node->kind = 1;
                    node->cellIndex = idx;
                    node->payload = (u32)light;
                    if (budget == 0) {
                        if (gDoublyLinkedNodePool12FreeHead != 0xFFFF) {
                            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = 0xFFFF;
                        }
                        return;
                    }
                }
            }
            tilep++;
            listp++;
            idx++;
        }
        tilep += x0;
        listp += x0;
        idx += x0;
    }
    *out = 0xFFFF;
    if (gDoublyLinkedNodePool12FreeHead != 0xFFFF) {
        gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = 0xFFFF;
    }
}

s32 terrainPointLightNpcHandler(struct NpcContext *npc, u16 msgId, void *msgArgs) {
    DebrisMsg *arg = msgArgs;
    s32 msg = msgId & 0xFFFF;
    DebrisData *light;
    s32 idx;
    s32 prev;
    s32 next;
    f32 frame;
    s32 i;

    light = (DebrisData *)npc->ctx;
    switch (msg) {
        case 1:
            linkNpcIntoChain(gNpcCategoryHeads[0x1B], npc);
            light->flags = 0;
            light->linkNodes[0] = 0xFFFF;
            light->active = msg;
            light->intensityBoost = 0;
            if (arg != NULL) {
                arg->flags |= 3;
                terrainPointLightNpcHandler(npc, 0x1000, arg);
                return 1;
            }
            light->flags = 0x10000;
            break;
        case 0x1000:
            if (arg == NULL) {
                break;
            }
            if (arg->flags & 1) {
                light->pos[0] = (arg->pos[0] - gLevelTerrain.origin[0]) * 0.5f;
                light->pos[1] = (arg->pos[1] - gLevelTerrain.origin[1]) * 0.5f;
                light->pos[2] = (arg->pos[2] - gLevelTerrain.origin[2]) * 0.5f;
                light->radius = arg->radius * 0.5f;
                light->flags |= 1;
            }
            if (arg->flags & 2) {
                if (arg->flags & 0x100) {
                    light->frames = (u8 *)(uintptr_t)arg->frames;
                    light->frameStart = arg->frameStart;
                    light->frameEnd = arg->frameEnd;
                    light->rate = arg->rate;
                    light->frame = light->frameStart;
                    light->color[0] = light->frames[light->frameStart * 4 + 0];
                    light->color[1] = light->frames[light->frameStart * 4 + 1];
                    light->color[2] = light->frames[light->frameStart * 4 + 2];
                    light->flags |= arg->flags & 0x300;
                } else {
                    light->color[0] = (u8)(arg->frames >> 24);
                    light->color[1] = (u8)(arg->frames >> 16);
                    light->color[2] = (u8)(arg->frames >> 8);
                }
            }
            break;
        case 2:
            rs64_lamp_out(light);
            for (i = 0; i < 64; i++) {
                idx = light->linkNodes[i];
                if (idx == 0xFFFF) {
                    break;
                }
                next = gDoublyLinkedNodePool12[idx].next;
                prev = gDoublyLinkedNodePool12[idx].prev;
                if (next != 0xFFFF) {
                    gDoublyLinkedNodePool12[next].prev = prev;
                }
                if (prev != 0xFFFF) {
                    gDoublyLinkedNodePool12[prev].next = next;
                } else {
                    gLevelTerrain.cellListHeads[gDoublyLinkedNodePool12[idx].cellIndex] = next;
                }
                next = gDoublyLinkedNodePool12[idx].next = gDoublyLinkedNodePool12FreeHead;
                if (next != 0xFFFF) {
                    gDoublyLinkedNodePool12[next].prev = idx;
                }
                gDoublyLinkedNodePool12FreeHead = idx;
            }
            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = 0xFFFF;
            break;
        case 3:
            if (light->flags & 0x100) {
                frame = light->frame + *(f32 *)arg * light->rate;
                i = frame;
                light->frame = frame;
                if (i >= light->frameEnd) {
                    if (light->flags & 0x200) {
                        destroyNpcSlotByIndex(npc->slot);
                        return 1;
                    }
                    light->frame = (frame - (f32)i) + (f32)light->frameStart;
                    i = light->frame;
                }
                light->color[0] = light->frames[i * 4 + 0];
                light->color[1] = light->frames[i * 4 + 1];
                light->color[2] = light->frames[i * 4 + 2];
            }
            if (light->flags & 1) {
                light->flags &= ~1;
            for (i = 0; i < 64; i++) {
                idx = light->linkNodes[i];
                if (idx == 0xFFFF) {
                    break;
                }
                next = gDoublyLinkedNodePool12[idx].next;
                prev = gDoublyLinkedNodePool12[idx].prev;
                if (next != 0xFFFF) {
                    gDoublyLinkedNodePool12[next].prev = prev;
                }
                if (prev != 0xFFFF) {
                    gDoublyLinkedNodePool12[prev].next = next;
                } else {
                    gLevelTerrain.cellListHeads[gDoublyLinkedNodePool12[idx].cellIndex] = next;
                }
                next = gDoublyLinkedNodePool12[idx].next = gDoublyLinkedNodePool12FreeHead;
                if (next != 0xFFFF) {
                    gDoublyLinkedNodePool12[next].prev = idx;
                }
                gDoublyLinkedNodePool12FreeHead = idx;
            }
            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = 0xFFFF;
                linkPointLightToGridCells(light, light->linkNodes);
            }
            rs64_lamp_lit(light, light->pos, light->radius, light->color, gLevelTerrain.origin);
            break;
        case 4:
            break;
    }
    return 1;
}

void updateEdgeCellColors(GridCell *cell) {
    GridCell *source;
    u16 mode;

    if (cell->flags & 0x40) {
        cell->colors = getWaterCellColors((struct LblCell *)cell);
        return;
    }
    source = &GRID_CELLS[cell->cloneSource];
    if (!(source->flags & 0x40)) {
        mode = source->flags & 3;
        if (mode == 0) {
            cell->colors = source->litColors;
            return;
        }
        if (source->lod < 3 && mode == 3) {
            computeGridCellCornerNormals(source, &gLevelTerrain);
        }
        if (source->lod < 2 && (source->flags & 3) == 2) {
            computeGridCellHalfNormals(source, &gLevelTerrain);
        }
        if (source->lod == 0) {
            computeGridCellQuarterNormals(source, &gLevelTerrain);
        }
        lightGridCellVertices(source);
    }
    cell->colors = source->litColors;
}


INCLUDE_ASM("asm/nonmatchings/main/grid_cell_mesh", fake_func_8004CCF8);

// The two words after this file's last float literal: garbage the original linker left in the alignment padding.
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x2E020010\n"
        ".word 0x1440FFFA\n"
        ".section .text\n");
#endif
