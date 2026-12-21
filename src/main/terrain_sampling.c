// Terrain queries on the level HMP grid (gLevelTerrain; a tile is HmpTile, 5x5 heights, one tile per 2 world units).
// sampleTerrainHeightAtWorldXz: ground height at x,z, plus position and normal (out[0..5]) for one triangle.
// sampleTerrainSurfaceAtWorldXz: the same with a normal smoothed over the neighbouring heights.
// raycastTerrain: casts the segment pos..pos+dir through the grid; returns 1 on a hit, with the
// surface, the fraction t (out[6]) and the distance (out[7]). isTerrainCellBlockedAtWorldXz tests a cell's flags.
#include "common.h"
#include "PR/ultratypes.h"
#include "main/terrain_sampling.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"

typedef struct {
    u16 texIndex;
    u8 flags;
    s8 minHeight;
    s8 maxHeight;
    s8 h[5][5];
} HmpTile;

typedef struct {
    f32 x;
    f32 y;
    f32 z;
} TerrainNormal;

extern s32 gWaterLevel;

f32 intersectRayWithHmpTile(f32 x0, f32 y0, f32 z0, f32 dx, f32 dy, f32 dz, HmpTile *tile);

#include "fp_asm_helpers.h"

f32 sampleTerrainHeightAtWorldXz(f32 x, f32 z, void *unused UNUSED, f32 *out) {
    s32 ix;
    s32 iz;
    s32 tx;
    s32 tz;
    s32 fx;
    s32 fz;
    f32 u;
    f32 v;
    f32 scale;
    f32 h;
    HmpTile *cell;
    s32 h0;

    u = x - gLevelTerrain.extentX[0];
    if (u < 0.0f) {
        u = (u - 2.0f * (f32)(s32)(u * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentX[1] <= u) {
        u -= 2.0f * (f32)(s32)(u * 0.5f);
    }
    u = 2.0f * u;
    ix = u;
    u -= ix;
    fx = ix / 4;
    tx = fx;
    fx = ix - tx * 4;
    ix = tx;
    v = z - gLevelTerrain.extentZ[0];
    if (v < 0.0f) {
        v = (v - 2.0f * (f32)(s32)(v * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentZ[1] <= v) {
        v -= 2.0f * (f32)(s32)(v * 0.5f);
    }
    v = 2.0f * v;
    iz = v;
    v -= iz;
    fz = iz / 4;
    tz = fz;
    fz = iz - tz * 4;
    iz = tz;
    if (ix < 0 || ix >= gLevelTerrain.width || iz < 0 || iz >= gLevelTerrain.height) {
        if (out != NULL) {
            out[0] = x;
            out[1] = 0.0f;
            out[2] = z;
            out[3] = 0.0f;
            out[5] = 0.0f;
            out[4] = 1.0f;
        }
        return 0.0f;
    }
    scale = gLevelTerrain.heightScale * 0.00390625f;
    cell = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + iz * gLevelTerrain.width] & 0x1FFF) * 0x1E);
    if (u - v >= 0.0f) {
        h0 = cell->h[fz][fx + 1];
        ix = cell->h[fz][fx] - h0;
        iz = cell->h[fz + 1][fx + 1] - h0;
        h = (1.0f - u) * (f32)ix;
        h += v * (f32)iz;
        h += (f32)h0;
        if (out != NULL) {
            out[3] = (f32)ix * scale;
            out[4] = 1.0f;
            out[5] = (f32)-iz * scale;
        }
    } else {
        h0 = cell->h[fz + 1][fx];
        ix = cell->h[fz + 1][fx + 1] - h0;
        iz = cell->h[fz][fx] - h0;
        h = u * (f32)ix;
        h += (1.0f - v) * (f32)iz;
        h += (f32)h0;
        if (out != NULL) {
            out[3] = (f32)-ix * scale;
            out[4] = 1.0f;
            out[5] = (f32)iz * scale;
        }
    }
    h *= scale;
    h += gLevelTerrain.origin[1];
    if (out != NULL) {
        scale = sqrtfAsm(out[3] * out[3] + 1.0f + out[5] * out[5]);
        out[3] /= scale;
        out[0] = x;
        out[1] = h;
        out[2] = z;
        out[4] /= scale;
        out[5] /= scale;
    }
    return h;
}

/* z is const: its spilled stack home is then read-only (RTX_UNCHANGING), so sched2 may hoist its reloads above the out[] stores */
f32 sampleTerrainSurfaceAtWorldXz(f32 x, const f32 z, void *unused UNUSED, f32 *out) {
    s8 heights[4][4];
    TerrainNormal nrm[3];
    s32 ix;
    s32 iz;
    s32 tx;
    s32 tz;
    s32 fx;
    s32 fz;
    f32 u;
    f32 v;
    f32 normalY;
    f32 s2 UNUSED;
    f32 scale;
    f32 h;
    f32 len;
    f32 dx;
    f32 dz;
    f32 w;
    HmpTile *cell;
    HmpTile *neighbor;
    s32 h0 UNUSED;

    normalY = 256.0f / gLevelTerrain.heightScale;
    u = x - gLevelTerrain.extentX[0];
    if (u < 0.0f) {
        u = (u - 2.0f * (f32)(s32)(u * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentX[1] <= u) {
        u -= 2.0f * (f32)(s32)(u * 0.5f);
    }
    u = 2.0f * u;
    ix = u;
    u -= ix;
    fx = ix / 4;
    tx = fx;
    fx = ix - tx * 4;
    ix = tx;
    v = z - gLevelTerrain.extentZ[0];
    if (v < 0.0f) {
        v = (v - 2.0f * (f32)(s32)(v * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentZ[1] <= v) {
        v -= 2.0f * (f32)(s32)(v * 0.5f);
    }
    v = 2.0f * v;
    iz = v;
    v -= iz;
    fz = iz / 4;
    tz = fz;
    fz = iz - tz * 4;
    iz = tz;
    if (ix < 0 || ix >= gLevelTerrain.width || iz < 0 || iz >= gLevelTerrain.height) {
        if (out != NULL) {
            out[2] = z;
            out[0] = x;
            out[1] = 0.0f;
            out[3] = 0.0f;
            out[5] = 0.0f;
            out[4] = 1.0f;
        }
        return 0.0f;
    }
    cell = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + iz * gLevelTerrain.width] & 0x1FFF) * 0x1E);
    heights[1][1] = cell->h[fz][fx];
    heights[1][2] = cell->h[fz][fx + 1];
    heights[2][1] = cell->h[fz + 1][fx];
    heights[2][2] = cell->h[fz + 1][fx + 1];
    scale = gLevelTerrain.heightScale * 0.00390625f;
    if (fx == 0) {
        if (ix > 0) {
            neighbor = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix - 1 + iz * gLevelTerrain.width] & 0x1FFF) * 0x1E);
        } else {
            neighbor = cell;
        }
        heights[1][0] = neighbor->h[fz][2];
        heights[2][0] = neighbor->h[fz + 1][2];
    } else {
        heights[1][0] = cell->h[fz][fx - 1];
        heights[2][0] = cell->h[fz + 1][fx - 1];
    }
    if (fx == 3) {
        if (ix < gLevelTerrain.width - 1) {
            neighbor = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + 1 + iz * gLevelTerrain.width] & 0x1FFF) * 0x1E);
        } else {
            neighbor = cell;
        }
        heights[1][3] = neighbor->h[fz][1];
        heights[2][3] = neighbor->h[fz + 1][1];
    } else {
        heights[1][3] = cell->h[fz][fx + 2];
        heights[2][3] = cell->h[fz + 1][fx + 2];
    }
    if (fz == 0) {
        if (iz > 0) {
            neighbor = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + (iz - 1) * gLevelTerrain.width] & 0x1FFF) * 0x1E);
        } else {
            neighbor = cell;
        }
        heights[0][1] = neighbor->h[2][fx];
        heights[0][2] = neighbor->h[2][fx + 1];
    } else {
        heights[0][1] = cell->h[fz - 1][fx];
        heights[0][2] = cell->h[fz - 1][fx + 1];
    }
    if (fz == 3) {
        if (iz < gLevelTerrain.height - 1) {
            neighbor = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + (iz + 1) * gLevelTerrain.width] & 0x1FFF) * 0x1E);
        } else {
            neighbor = cell;
        }
        heights[3][1] = neighbor->h[1][fx];
        heights[3][2] = neighbor->h[1][fx + 1];
    } else {
        heights[3][1] = cell->h[fz + 2][fx];
        heights[3][2] = cell->h[fz + 2][fx + 1];
    }
    dx = heights[1][0] - heights[1][2];
    dz = heights[0][1] - heights[2][1];
    len = sqrtfAsm(dx * dx + normalY * normalY + dz * dz);
    nrm[1].x = dx / len;
    nrm[1].y = normalY / len;
    nrm[1].z = dz / len;
    dx = heights[2][1] - heights[2][3];
    dz = heights[1][2] - heights[3][2];
    len = sqrtfAsm(dx * dx + normalY * normalY + dz * dz);
    nrm[2].x = dx / len;
    nrm[2].y = normalY / len;
    nrm[2].z = dz / len;
    if (u - v >= 0.0f) {
        ix = heights[1][1] - heights[1][2];
        iz = heights[2][2] - heights[1][2];
        w = 1.0f - u;
        h = w * (f32)ix;
        h += v * (f32)iz;
        h += (f32)heights[1][2];
        if (out != NULL) {
            dx = heights[1][1] - heights[1][3];
            dz = heights[0][2] - heights[2][2];
            len = sqrtfAsm(dx * dx + normalY * normalY + dz * dz);
            nrm[0].x = dx / len;
            nrm[0].y = normalY / len;
            nrm[0].z = dz / len;
            out[3] = nrm[0].x + (nrm[1].x - nrm[0].x) * w + (nrm[2].x - nrm[0].x) * v;
            out[4] = nrm[0].y + (nrm[1].y - nrm[0].y) * w + (nrm[2].y - nrm[0].y) * v;
            out[5] = nrm[0].z + (nrm[1].z - nrm[0].z) * w + (nrm[2].z - nrm[0].z) * v;
            len = 1.0f / sqrtfAsm(out[3] * out[3] + out[4] * out[4] + out[5] * out[5]);
            out[3] *= len;
            out[4] *= len;
            out[5] *= len;
        }
    } else {
        ix = heights[2][2] - heights[2][1];
        iz = heights[1][1] - heights[2][1];
        w = 1.0f - v;
        h = u * (f32)ix;
        h += w * (f32)iz;
        h += (f32)heights[2][1];
        if (out != NULL) {
            dx = heights[2][0] - heights[2][2];
            dz = heights[1][1] - heights[3][1];
            len = sqrtfAsm(dx * dx + normalY * normalY + dz * dz);
            nrm[0].x = dx / len;
            nrm[0].y = normalY / len;
            nrm[0].z = dz / len;
            out[3] = nrm[0].x + (nrm[2].x - nrm[0].x) * u + (nrm[1].x - nrm[0].x) * w;
            out[4] = nrm[0].y + (nrm[2].y - nrm[0].y) * u + (nrm[1].y - nrm[0].y) * w;
            out[5] = nrm[0].z + (nrm[2].z - nrm[0].z) * u + (nrm[1].z - nrm[0].z) * w;
            len = 1.0f / sqrtfAsm(out[3] * out[3] + out[4] * out[4] + out[5] * out[5]);
            out[3] *= len;
            out[4] *= len;
            out[5] *= len;
        }
    }
    h *= scale;
    h += gLevelTerrain.origin[1];
    if (out != NULL) {
        out[0] = x;
        out[1] = h;
        out[2] = z;
    }
    return h;
}

f32 intersectRayWithHmpTile(f32 x0, f32 y0, f32 z0, f32 dx, f32 dy, f32 dz, HmpTile *tile) {
    s32 i;
    s32 j;
    s8 c;
    f32 e1;
    f32 e2;
    f32 num;
    f32 den;
    f32 t;
    f32 best;

    if (x0 + dx < -0.001f) {
        x0 += 4.0f;
    }
    if (z0 + dz < -0.001f) {
        z0 += 4.0f;
    }
    best = 1.0f;
    for (j = 0; j < 4; j++) {
        for (i = 0; i < 4; i++) {
            /* e2 is the x slope and e1 the z slope in both triangles. c is loaded inside e2's expression so that
               the row j + 1 offset dies at c's + 1, which lets loop.c hoist (j + 1) * 5 + 1 into its own giv */
            e2 = tile->h[j + 1][i] - (c = tile->h[j + 1][i + 1]);
            e1 = tile->h[j][i + 1] - c;
            num = (((f32)i + 1.0f) - x0) * e2 + ((f32)c - y0) + (((f32)j + 1.0f) - z0) * e1;
            den = e2 * dx + dy + e1 * dz;
            if (num >= 0.0f && num < den) {
                t = num / den;
                if (t < best && (s32)(x0 + dx * t) == i && (s32)(z0 + dz * t) == j) {
                    best = t;
                }
            }
            c = tile->h[j][i];
            e2 = c - tile->h[j][i + 1];
            e1 = c - tile->h[j + 1][i];
            num = ((f32)i - x0) * e2 + ((f32)c - y0) + ((f32)j - z0) * e1;
            den = e2 * dx + dy + e1 * dz;
            if (num >= 0.0f && num < den) {
                t = num / den;
                if (t < best && (s32)(x0 + dx * t) == i && (s32)(z0 + dz * t) == j) {
                    best = t;
                }
            }
        }
    }
    return best;
}

s32 raycastTerrain(f32 *pos, f32 *dir, void *ignored, f32 *out) {
    f32 py;
    f32 dx;
    f32 dy;
    f32 px;
    f32 pz;
    f32 dz;
    f32 t;
    f32 sx;
    f32 sz;
    f32 tx;
    f32 tz;
    f32 fx1;
    f32 fx2;
    f32 fx3;
    f32 fz1;
    f32 fz2;
    f32 fz3;
    /* one step pair per branch, each set once: sched1 then orders the (1 - t) term as the target does */
    f32 a2;
    f32 b2;
    f32 a3;
    f32 b3;
    u16 *tileIdx;
    s32 outside;
    s32 cellIdx;
    HmpTile *cell;

    t = 0.0f;
    px = (pos[0] - gLevelTerrain.extentX[0]) * 0.5f;
    if (px == 0.0f) {
        px = 0.1f;
    }
    pz = (pos[2] - gLevelTerrain.extentZ[0]) * 0.5f;
    if (pz == 0.0f) {
        pz = 0.1f;
    }
    dx = dir[0] * 0.5f;
    dz = dir[2] * 0.5f;
    py = (pos[1] - gLevelTerrain.origin[1]) / gLevelTerrain.heightScale * 256.0f;
    dy = dir[1] / gLevelTerrain.heightScale * 256.0f;
    outside = 0;
    if (px < 0.0f) {
        tileIdx = gLevelTerrain.tile_indices;
        outside = 1;
    } else if ((f32)gLevelTerrain.width <= px) {
        outside = 1;
        tileIdx = &gLevelTerrain.tile_indices[gLevelTerrain.width - 1];
    } else if (dx < 0.0f && px - (f32)(s32)px == 0.0f) {
        tileIdx = &gLevelTerrain.tile_indices[(s32)px - 1];
    } else {
        tileIdx = &gLevelTerrain.tile_indices[(s32)px];
    }
    if ((f32)gLevelTerrain.height <= pz) {
        outside = 1;
        tileIdx += gLevelTerrain.width * (gLevelTerrain.height - 1);
    } else if (pz < 0.0f) {
        outside = 1;
    } else if (dz < 0.0f && pz - (f32)(s32)pz == 0.0f) {
        tileIdx += gLevelTerrain.width * ((s32)pz - 1);
    } else {
        tileIdx += gLevelTerrain.width * (s32)pz;
    }
    if ((f32)gLevelTerrain.width <= px + dx || px + dx < 0.0f) {
        outside = 1;
    }
    if ((f32)gLevelTerrain.height <= pz + dz || pz + dz < 0.0f) {
        outside = 1;
    }
    for (;;) {
        if (px < 0.0f) {
            if (dx < 0.0f) {
                sx = -1.0f - (px - (f32)(s32)px);
            } else {
                sx = (1.0f - (f32)(s32)px) - px;
            }
        } else {
            /* same shape as sz below; a shared int k here makes sx the spilled one */
            if (dx < 0.0f) {
                sx = (f32)(s32)px - px;
            } else {
                sx = (f32)((s32)px + 1) - px;
            }
            if (sx == 0.0f) {
                sx = -1.0f;
            }
        }
        if (pz < 0.0f) {
            if (dz < 0.0f) {
                sz = -1.0f - (pz - (f32)(s32)pz);
            } else {
                sz = (1.0f - (f32)(s32)pz) - pz;
            }
        } else {
            /* sz set in each arm: the join label makes reload reload the spilled sz for the test below */
            if (dz < 0.0f) {
                sz = (f32)(s32)pz - pz;
            } else {
                sz = (f32)((s32)pz + 1) - pz;
            }
            if (sz == 0.0f) {
                sz = -1.0f;
            }
        }
        tx = 1.0f;
        if (dx != 0.0f) {
            tx = sx / dx;
        }
        tz = 1.0f;
        if (dz != 0.0f) {
            tz = sz / dz;
        }
        if (tx >= 1.0 && tz >= 1.0f) {
            if (dx == 0.0f && dz == 0.0f) {
                break;
            }
            cell = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (*tileIdx & 0x1FFF) * 0x1E);
            if (cell->minHeight < py || cell->minHeight < py + dy) {
                if (px < 0.0f) {
                    fx1 = ((px + 1.0f) - (f32)(s32)px) * 4.0f;
                } else {
                    fx1 = (px - (f32)(s32)px) * 4.0f;
                }
                if (pz < 0.0f) {
                    fz1 = ((pz + 1.0f) - (f32)(s32)pz) * 4.0f;
                } else {
                    fz1 = (pz - (f32)(s32)pz) * 4.0f;
                }
                tx = intersectRayWithHmpTile(fx1, py, fz1, dx * 4.0f, dy, dz * 4.0f, cell);
                if (tx >= 1.0f) {
                    t = 1.0f;
                } else {
                    t += tx - tx * t;
                }
            } else {
                t = 1.0f;
            }
            break;
        } else if (tx < tz) {
            cell = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (*tileIdx & 0x1FFF) * 0x1E);
            if (cell->minHeight < py || cell->minHeight < py + dy * tx) {
                if (px < 0.0f) {
                    fx2 = ((px + 1.0f) - (f32)(s32)px) * 4.0f;
                } else {
                    fx2 = (px - (f32)(s32)px) * 4.0f;
                }
                if (pz < 0.0f) {
                    fz2 = ((pz + 1.0f) - (f32)(s32)pz) * 4.0f;
                } else {
                    fz2 = (pz - (f32)(s32)pz) * 4.0f;
                }
                tz = intersectRayWithHmpTile(fx2, py, fz2, sx * 4.0f, dy * tx, dz * tx * 4.0f, cell);
                if (tz < 1.0f) {
                    t += tx * tz * (1.0f - t);
                    break;
                }
            }
            t += tx * (1.0f - t);
            a2 = dz * tx;
            b2 = dy * tx;
            px += sx;
            dx -= sx;
            pz += a2;
            dz -= a2;
            py += b2;
            dy -= b2;
            if (!outside || ((cellIdx = (s32)px) > 0 && cellIdx < gLevelTerrain.width)) {
                if (dx >= 0.0f) {
                    tileIdx++;
                } else {
                    tileIdx--;
                }
            }
        } else {
            cell = (HmpTile *)(((u8 *)gLevelTerrain.tiles) + (*tileIdx & 0x1FFF) * 0x1E);
            if (cell->minHeight < py || cell->minHeight < py + dy * tz) {
                if (px < 0.0f) {
                    fx3 = ((px + 1.0f) - (f32)(s32)px) * 4.0f;
                } else {
                    fx3 = (px - (f32)(s32)px) * 4.0f;
                }
                if (pz < 0.0f) {
                    fz3 = ((pz + 1.0f) - (f32)(s32)pz) * 4.0f;
                } else {
                    fz3 = (pz - (f32)(s32)pz) * 4.0f;
                }
                tx = intersectRayWithHmpTile(fx3, py, fz3, dx * tz * 4.0f, dy * tz, sz * 4.0f, cell);
                if (tx < 1.0f) {
                    t += tz * tx * (1.0f - t);
                    break;
                }
            }
            t += tz * (1.0f - t);
            a3 = dx * tz;
            b3 = dy * tz;
            pz += sz;
            dz -= sz;
            px += a3;
            dx -= a3;
            py += b3;
            dy -= b3;
            if (!outside || ((cellIdx = (s32)pz) > 0 && cellIdx < gLevelTerrain.height)) {
                if (dz >= 0.0f) {
                    tileIdx += gLevelTerrain.width;
                } else {
                    tileIdx -= gLevelTerrain.width;
                }
            }
        }
    }
    if (t < 1.0f) {
        if (out != NULL) {
            sampleTerrainHeightAtWorldXz(pos[0] + dir[0] * t, pos[2] + dir[2] * t, ignored, out);
            out[7] = sqrtfAsm(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) * t;
            out[6] = t;
        }
        return 1;
    }
    return 0;
}

s32 isTerrainCellBlockedAtWorldXz(f32 x, f32 z, void *unused UNUSED) {
    s32 ix;
    s32 iz;
    s32 tx;
    s32 tz;
    s32 fx;
    s32 fz;
    u8 *cell;
    u8 flags;

    x -= gLevelTerrain.extentX[0];
    if (x < 0.0f) {
        x = (x - 2.0f * (f32)(s32)(x * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentX[1] <= x) {
        x -= 2.0f * (f32)(s32)(x * 0.5f);
    }
    x = 2.0f * x;
    ix = x;
    /* the roundabout split into ix / 4 and the remainder is needed to match */
    fx = ix / 4;
    tx = fx;
    fx = ix - tx * 4;
    ix = tx;
    z -= gLevelTerrain.extentZ[0];
    if (z < 0.0f) {
        z = (z - 2.0f * (f32)(s32)(z * 0.5f)) + 2.0f;
    } else if (gLevelTerrain.extentZ[1] <= z) {
        z -= 2.0f * (f32)(s32)(z * 0.5f);
    }
    z = 2.0f * z;
    iz = z;
    fz = iz / 4;
    tz = fz;
    fz = iz - tz * 4;
    cell = ((u8 *)gLevelTerrain.tiles) + (gLevelTerrain.tile_indices[ix + tz * gLevelTerrain.width] & 0x1FFF) * 0x1E;
    flags = cell[2];
    if ((flags & 8) || ((flags & 0x10) && (((s8 *)(cell + (fx + ((fz << 2) + fz))))[5] >= gWaterLevel))) {
        return 1;
    }
    return 0;
}

INCLUDE_ASM("asm/nonmatchings/main/terrain_sampling", fake_func_80069AEC);

const u32 D_main_8003C8C8[2] = { 0x46003006, 0x46000007 };
