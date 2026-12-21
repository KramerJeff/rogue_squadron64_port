// The radar: a 64x64 CI4 map (struct Radar, gRadar) rasterized from HMP terrain heights and scrolled one tile
// row/column at a time with the player craft, drawn on an octagon mesh (HUD) or the cockpit "ckp_ra" panel.
// NPC blips are painted into the map each frame (radarBlipCategoryColors) and undone the next; a rim arc points
// at the nearest visible objective marker (gRadarObjectiveMarkers, DAT items of type 0x3A).
// Entry points: initializeRadar, renderRadarMinimap (per frame), recenterRadarOnPlayerCraft,
// clearRadarObjectiveMarkers / registerRadarObjectiveMarker (from parseDatEventTriggers).
#include <stdint.h>
#include "common.h"
#include "mission_overlay/mission_flow.h"
#include "player.h"

#include "main/craft_npc_spawning.h"
#include "levels.h"
#include "mission_overlay/radar_display.h"
#include "mission_overlay/cockpit_model.h"
#include "hmp.h"
#include "game_settings.h"
#include "main/npc_slots.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "rs_math.h"
#include "main/math_vec_trig.h"
#include "mission_overlay/hud_targeting.h"
#include "main/dat_file_loading.h"
#include "main/display_list_builder.h"
#include "main/texture_loader.h"
#include "PR/os.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"

struct RadarVec3 {
    f32 v[3];
};

struct RadarTargetSource {
    u8 pad00[6];
    u16 npcIdx;             /* 0x06 */
    u8 pad08[8];
    struct RadarVec3 pos;   /* 0x10 */
};

struct UnkRegisteredObject {
    u8 pad00[0x10];
    struct RadarVec3 pos;   /* 0x10 */
    u8 pad1C[0x10];
    u32 linkedItem;         /* 0x2C: offset of a DAT item name, resolved to the item (or 0) on registration */
    s32 reqBool;            /* 0x30 */
    s32 reqCountIdx;        /* 0x34 */
    s32 reqCount;           /* 0x38 */
    s32 blockBool;          /* 0x3C */
    s32 maxCountIdx;        /* 0x40 */
    s32 maxCount;           /* 0x44 */
};

struct Radar *gRadar;
u32 D_mission_overlay_8010BFE4;
u32 D_mission_overlay_8010BFE8[2];
u16 gRadarNearbyNpcCounts[8];
struct UnkRegisteredObject *gRadarObjectiveMarkers[32];
s16 gRadarObjectiveMarkerCount;
extern s32 gObjectiveCounts[0x80];
extern u8 gObjectiveBooleans[0x80];
#include "fp_asm_helpers.h"

struct RadarFaceView {
    u32 flags;         /* 0x00 */
    u32 stuffed;       /* 0x04 */
    u32 material;         /* 0x08 */
    s16 vi[3];         /* 0x0C */
    u16 pad12;
    struct {
        s16 t;
        s16 s;
    } tc[3];
    struct rgba color; /* 0x20 */
}; // size 0x24

f32 sinf(f32);
f32 cosf(f32);

f32 gRadarNearbyNpcRadius = 0.25f;
u8 radarBlipCategoryColors[20] = {
    0x19, 0x0C, 0x17, 0x0C, 0x12, 0x0D, 0x13, 0x0C, 0x14, 0x0D,
    0x16, 0x0D, 0x18, 0x0D, 0x15, 0x0E, 0xFF, 0x00, 0x00, 0x00,
};
u8 gRadarPaletteNormal[0x30] = {
    0x00, 0x00, 0x00, 0x16, 0x16, 0x16, 0x2A, 0x2A, 0x2A, 0x3F, 0x3F, 0x3F,
    0x55, 0x55, 0x55, 0x6A, 0x6A, 0x6A, 0x7F, 0x7F, 0x7F, 0x94, 0x94, 0x94,
    0xAA, 0xAA, 0xAA, 0xBF, 0xBF, 0xBF, 0xD4, 0xD4, 0xD4, 0xE9, 0xE9, 0xE9,
    0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
};
u8 gRadarPaletteInverted[0x30] = {
    0xE9, 0xE9, 0xE9, 0xD4, 0xD4, 0xD4, 0xBF, 0xBF, 0xBF, 0xAA, 0xAA, 0xAA,
    0x94, 0x94, 0x94, 0x7F, 0x7F, 0x7F, 0x6A, 0x6A, 0x6A, 0x55, 0x55, 0x55,
    0x3F, 0x3F, 0x3F, 0x2A, 0x2A, 0x2A, 0x16, 0x16, 0x16, 0x00, 0x00, 0x00,
    0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
};
u8 gRadarPaletteAtSt[0x30] = {
    0xE9, 0xE9, 0xE9, 0xE9, 0xE9, 0xE9, 0xBF, 0xBF, 0xBF, 0xAA, 0xAA, 0xAA,
    0x94, 0x94, 0x94, 0x7F, 0x7F, 0x7F, 0x6A, 0x6A, 0x6A, 0x55, 0x55, 0x55,
    0x3F, 0x3F, 0x3F, 0x2A, 0x2A, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
};
u32 D_mission_overlay_8010A088[2] = { 0x08042880, 0x00000000 };


void rasterizeRadarTerrainColumn(struct Radar *radar, s32 x) {
    s32 y;
    s32 end;
    s32 maxY;
    u16 *tileIdx;
    struct hmp_tile *tiles;
    struct hmp_tile *tile;
    u8 *col;
    u8 *px;

    y = radar->mapCenterZ - 16;
    end = radar->mapCenterZ + 16;
    maxY = gLevelTerrain.height - 1;
    col = &radar->colorIndexes[x & 0x1F];
    if (x < 0) {
        tileIdx = gLevelTerrain.tile_indices;
    } else if (x >= gLevelTerrain.width) {
        tileIdx = gLevelTerrain.tile_indices + (gLevelTerrain.width - 1);
    } else {
        tileIdx = gLevelTerrain.tile_indices + x;
    }
    if (y > 0) {
        if (y <= maxY) {
            tileIdx += y * gLevelTerrain.width;
        } else {
            tileIdx += maxY * gLevelTerrain.width;
        }
    }
    tiles = gLevelTerrain.tiles;
    while (y < end) {
        tile = &tiles[*tileIdx & 0x1FFF];
        px = &col[(y & 0x1F) << 6];
        px[0] = (((tile->height_values[0] + 0x80) * 16 / 22) & ~0xF) | ((u8)(tile->height_values[2] - 0x80) / 22);
        y++;
        px[0x20] = (((tile->height_values[10] + 0x80) * 16 / 22) & ~0xF) | ((u8)(tile->height_values[12] - 0x80) / 22);
        if (y > 0 && y < maxY) {
            tileIdx += gLevelTerrain.width;
        }
    }
}

void rasterizeRadarTerrainRow(struct Radar *radar, s32 y) {
    s32 x;
    s32 end;
    s32 maxX;
    u16 *tileIdx;
    struct hmp_tile *tiles;
    struct hmp_tile *tile;
    u8 *row;
    u8 *px;

    x = radar->mapCenterX - 16;
    end = radar->mapCenterX + 16;
    maxX = gLevelTerrain.width - 1;
    row = &radar->colorIndexes[(y & 0x1F) << 6];
    if (y < 0) {
        tileIdx = gLevelTerrain.tile_indices;
    } else if (y < gLevelTerrain.height) {
        tileIdx = gLevelTerrain.tile_indices + y * gLevelTerrain.width;
    } else {
        tileIdx = gLevelTerrain.tile_indices + (gLevelTerrain.height - 1) * gLevelTerrain.width;
    }
    if (x > 0) {
        if (x <= maxX) {
            tileIdx += x;
        } else {
            tileIdx += maxX;
        }
    }
    tiles = gLevelTerrain.tiles;
    while (x < end) {
        tile = &tiles[*tileIdx & 0x1FFF];
        px = &row[x & 0x1F];
        px[0] = (((tile->height_values[0] + 0x80) * 16 / 22) & ~0xF) | ((u8)(tile->height_values[2] - 0x80) / 22);
        x++;
        px[0x20] = (((tile->height_values[10] + 0x80) * 16 / 22) & ~0xF) | ((u8)(tile->height_values[12] - 0x80) / 22);
        if (x > 0 && x < maxX) {
            tileIdx++;
        }
    }
}

void *rs_malloc(u32, u16);
u16 loadAndRelocateAsset(char *, char *, u32);
void *findCockpitModelNode(char *);
char *strcpy(char *, const char *);

struct Radar *initializeRadar(struct meshdef0_inner **outMesh, Mat4x3 **outMtx) {
    struct Radar *radar;
    struct RadarFaceView *face;
    struct meshdef1 **ckpNode;
    struct facegroup *fg;
    struct radar_face *rf;
    u32 i;
    u32 j;
    u32 k;
    u32 centerIdx;
    u32 cornerCount;
    s32 n;
    f32 angle;
    f32 bestDistSq;
    f32 distSq;
    f32 vertAngle;
    f32 dir[3];
    f32 centroid[3];
    f32 ofs[3];
    struct vertex lastCorner;
    f32 angles[8];

    gRadar = radar = rs_malloc(sizeof(struct Radar), 0);
    radar->mapCenterZ = 0;
    radar->mapCenterX = 0;
    for (n = 0; n < 32; n++) {
        rasterizeRadarTerrainColumn(radar, n);
    }
    radar->material.material_type = 1;
    radar->material.misc_float = 0.2f;
    radar->material.one = 1.0f;
    radar->material.zero = 0;
    radar->material.alwaysa = 1;
    strcpy(radar->material.material_name, "radar_disp");
    radar->texture.pixel_offsets[0] = radar;
    if (gMissionFlags & 0x200) {
        radar->texture.plte_offset = gRadarPaletteInverted;
    } else {
        radar->texture.plte_offset = gRadarPaletteNormal;
    }
    if (gCurrentLevel == 0x14) {
        radar->texture.plte_offset = gRadarPaletteAtSt;
    }
    radar->texture.one = 1;
    radar->texture.height = 64;
    radar->texture.width = 64;
    radar->texture.flags_type = 0x300;
    radar->texture.texture_name_offset = radar->material.material_name;
    radar->textureId1 = registerHmtTextureInTable(&radar->material, &radar->texture, 0);
    radar->textureId2 = loadAndRelocateAsset("ov/ov_rdir", NULL, 0);

    radar->radarmeshdef1.flags = 0x2770000;
    radar->radarmeshdef1.vertex_counts[0] = 11;
    radar->radarmeshdef1.facegroup_pointer = &radar->facegroup;
    radar->radarmeshdef0.firstChild = NULL;
    radar->radarmeshdef0.parent = NULL;
    radar->radarmeshdef0.prev_meshdef0_pointer = NULL;
    radar->radarmeshdef0.next_meshdef0_pointer = NULL;
    radar->radarmeshdef0.meshdef1_pointer = &radar->radarmeshdef1;
    radar->radarmeshdef0.two_floats[0] = 0.0f;
    radar->radarmeshdef1.prev_meshdef1_pointer = NULL;
    radar->radarmeshdef1.next_meshdef1_pointer = NULL;
    radar->radarmeshdef1.sourceMesh = 0;
    radar->radarmeshdef1.some_float = 0.0f;
    radar->radarmeshdef1.unk10 = 0;
    radar->radarmeshdef1.vertex_counts[1] = 0;
    radar->radarmeshdef1.vertex_pointers[0] = radar->hudOctagonCorners;
    radar->radarmeshdef1.vertex_pointers[1] = NULL;
    resetMeshFrameStamp(&radar->radarmeshdef1);

    radar->facegroup.prev_facegroup = NULL;
    radar->facegroup.next_facegroup = NULL;
    radar->facegroup.face_offset = (struct face *)radar->faces;
    face = (struct RadarFaceView *)radar->faces; // separate from the face_offset store: the target copies it (move a1,v0)
    radar->facegroup.face_count = 8;
    for (n = 0; n < 16; face++, n++) { // increment order needed to match
        face->flags = 4;
        face->stuffed = 0x090C8005;
        face->material = 0;
        face->flags |= 0x82;
        face->vi[0] = 10;
        face->vi[1] = n % 8;
        face->vi[2] = (n + 1) % 8;
        face->tc[0].s = 0x800;
        face->tc[0].t = 0x1000;
        face->tc[1].s = 0;
        face->tc[1].t = 0;
        face->tc[2].s = 0x1000;
        face->tc[2].t = 0;
        if (n >= 8) {
            face->material = radar->textureId1 << 16;
            face->color.r = 255;
            face->color.g = 255;
            face->color.b = 255;
            face->color.a = 210;
        } else {
            face->material = radar->textureId2 << 16;
            face->color.r = 255;
            face->color.g = 143;
            face->color.b = 32;
            face->color.a = 255;
        }
    }

    for (n = 0; n < 8; n++) {
        angle = n;
        angle *= M_PI_F;
        angle *= 2.0f;
        angle /= 8.0f;
        angle -= M_PI_F / 8.0f;
        radar->hudOctagonCorners[n].x = sinf(angle) * 256.0f;
        radar->hudOctagonCorners[n].y = -cosf(angle) * 256.0f;
        radar->hudOctagonCorners[n].z = 0;
    }
    radar->hudObjectiveSlice[2].x = 0;
    radar->hudObjectiveSlice[2].y = 0;
    radar->hudObjectiveSlice[2].z = 0;

    ckpNode = findCockpitModelNode("ckp_ra");
    if (ckpNode != NULL) {
        radar->hasCockpitRadar = 1;
        centroid[0] = centroid[1] = centroid[2] = 0.0f;
        for (i = 0; i < 9; i++) {
            centroid[0] += (*ckpNode)->vertex_pointers[0][i].x;
            centroid[1] += (*ckpNode)->vertex_pointers[0][i].y;
            centroid[2] += (*ckpNode)->vertex_pointers[0][i].z;
        }
        centroid[0] /= 9.0f;
        centroid[1] /= 9.0f;
        centroid[2] /= 9.0f;
        radar->cockpitObjectiveSlice[2].x = (*ckpNode)->vertex_pointers[0][0].x;
        radar->cockpitObjectiveSlice[2].y = (*ckpNode)->vertex_pointers[0][0].y;
        radar->cockpitObjectiveSlice[2].z = (*ckpNode)->vertex_pointers[0][0].z;
        ofs[0] = (*ckpNode)->vertex_pointers[0][0].x - centroid[0];
        ofs[1] = (*ckpNode)->vertex_pointers[0][0].y - centroid[1];
        ofs[2] = (*ckpNode)->vertex_pointers[0][0].z - centroid[2];
        bestDistSq = ofs[0] * ofs[0] + ofs[1] * ofs[1] + ofs[2] * ofs[2];
        centerIdx = 0;
        for (i = 1; i < 9; i++) {
            ofs[0] = (*ckpNode)->vertex_pointers[0][i].x - centroid[0];
            ofs[1] = (*ckpNode)->vertex_pointers[0][i].y - centroid[1];
            ofs[2] = (*ckpNode)->vertex_pointers[0][i].z - centroid[2];
            distSq = ofs[0] * ofs[0] + ofs[1] * ofs[1] + ofs[2] * ofs[2];
            if (distSq < bestDistSq) {
                radar->cockpitObjectiveSlice[2].x = (*ckpNode)->vertex_pointers[0][i].x;
                radar->cockpitObjectiveSlice[2].y = (*ckpNode)->vertex_pointers[0][i].y;
                radar->cockpitObjectiveSlice[2].z = (*ckpNode)->vertex_pointers[0][i].z;
                bestDistSq = distSq;
                centerIdx = i;
            }
        }
        cornerCount = 0;
        for (i = 0; i < 9; i++) {
            if (i == centerIdx) {
                continue;
            }
            dir[0] = (*ckpNode)->vertex_pointers[0][i].x - (*ckpNode)->vertex_pointers[0][centerIdx].x;
            dir[1] = (*ckpNode)->vertex_pointers[0][i].y - (*ckpNode)->vertex_pointers[0][centerIdx].y;
            dir[2] = 0.0f;
            normalize_vector(dir);
            vertAngle = atan2Approx(dir[0], -dir[1]);
            for (j = 0; j < cornerCount; j++) {
                if (vertAngle < angles[j]) {
                    break;
                }
            }
            for (k = cornerCount; k != j; k--) {
                radar->cockpitOctagonCorners[k] = radar->cockpitOctagonCorners[k - 1];
                angles[k] = angles[k - 1];
            }
            cornerCount++;
            radar->cockpitOctagonCorners[j] = (*ckpNode)->vertex_pointers[0][i];
            angles[j] = vertAngle;
        }
        lastCorner = radar->cockpitOctagonCorners[cornerCount - 1];
        for (i = cornerCount - 1; i != 0; i--) {
            radar->cockpitOctagonCorners[i] = radar->cockpitOctagonCorners[i - 1];
        }
        radar->cockpitOctagonCorners[0] = lastCorner;
        fg = (*ckpNode)->facegroup_pointer;
        rf = (struct radar_face *)fg->face_offset;
        for (i = 0; i < fg->face_count; i++) {
            rf->flags |= 0x100;
            rf = (struct radar_face *)((u8 *)rf + ((rf->stuffed_data & 0x3F000000) >> 22));
        }
    } else {
        radar->hasCockpitRadar = 0;
    }
    *outMesh = &radar->radarmeshdef0;
    *outMtx = &radar->matrix1;
    buildScaleMat34(radar->matrix1, 0.2f, 0.2f, 0.2f);
    translateMat34(radar->matrix1, 0.0f, -0.25f, 1.0f);
    radar->numRadarDots = 0;
    radar->arcMarkerIdx = -1;
    radar->arcFadeTimer = 2.0f;
    return radar;
}

void updateRadarMapTexCoords(struct Radar *radar, f32 *craft, f32 dirX, f32 dirZ, f32 alpha) {
    struct RadarFaceView *face;
    s32 i;
    s32 centerU;
    s32 centerV;
    s16 prevU;
    s16 prevV;
    u32 fracU;
    u32 fracV;
    f32 frac;
    f32 sinA;
    f32 cosA;
    f32 angle;

    face = &((struct RadarFaceView *)radar->faces)[8];
    frac = craft[0] * 0.5f;
    frac = 2.0f * (frac - (s32)frac);
    fracU = frac * 4096.0f * 0.015625f;
    centerU = ((fracU + ((s16)(radar->mapCenterX % 32) << 7)) & 0xFFF) | 0x1000;
    frac = craft[2] * 0.5f;
    frac = 2.0f * (frac - (s32)frac);
    fracV = frac * 4096.0f * 0.015625f;
    centerV = ((fracV + ((s16)(radar->mapCenterZ % 32) << 7)) & 0xFFF) | 0x1000;
    angle = -M_PI_F / 8.0f;
    sinA = sinf(angle);
    cosA = cosf(angle);
    prevU = (u32)(centerU + (sinA * dirZ + cosA * dirX) * 0.45f * 4096.0f);
    prevV = (u32)(centerV - -(cosA * dirZ - sinA * dirX) * 0.45f * 4096.0f);
    for (i = 0; i < 8; i++, face++) {
        face->tc[0].s = centerU;
        face->tc[0].t = centerV;
        angle = i + 1;
        angle *= M_PI_F;
        angle *= 2.0f;
        angle /= 8.0f;
        angle -= M_PI_F / 8.0f;
        face->tc[1].s = prevU;
        face->tc[1].t = prevV;
        sinA = sinf(angle);
        cosA = cosf(angle);
        face->tc[2].s = prevU = (u32)(centerU + (sinA * dirZ + cosA * dirX) * 0.45f * 4096.0f);
        face->tc[2].t = prevV = (u32)(centerV - -(cosA * dirZ - sinA * dirX) * 0.45f * 4096.0f);
        face->color.a = (u32)(alpha * 210.0f);
    }
}

void placeRadarDots(struct Radar *radar, f32 *craft) {
    struct findActiveNpcInSlotChain_arg1 iter;
    s32 minX;
    s32 maxX;
    s32 minZ;
    s32 maxZ;
    s32 i;
    s32 dotCount;
    u16 nearCount;
    u16 npcIdx;
    u8 color;
    struct NpcContext *ctx;
    f32 *pos;
    s32 px;
    s32 pz;
    u16 pixIdx;
    u8 *p;
    u8 *q;
    f32 dx;
    f32 dz;

    minX = 2.0f * (craft[0] * 0.5f) - 28.8f;
    maxX = 2.0f * (craft[0] * 0.5f) + 28.8f;
    minZ = 2.0f * (craft[2] * 0.5f) - 28.8f;
    maxZ = 2.0f * (craft[2] * 0.5f) + 28.8f;
    dotCount = i = 0;
    for (; radarBlipCategoryColors[i] != 0xFF; i += 2) {
        nearCount = 0;
        if (dotCount >= 64) {
            break;
        }
        color = radarBlipCategoryColors[i + 1];
        npcIdx = findActiveNpcInSlotChain(gNpcCategoryHeads[radarBlipCategoryColors[i]], &iter);
        while (npcIdx != 0xFFFF) {
            ctx = getNpcContextByIndex(npcIdx);
            if (ctx != NULL && (pos = (f32 *)ctx->frame) != NULL) {
                px = 2.0f * (pos[0] * 0.5f) - 1.0f;
                pz = 2.0f * (pos[2] * 0.5f) - 1.0f;
                if (minX < px && px < maxX && minZ < pz && pz < maxZ) {
                    pixIdx = ((px & 0x3F) >> 1) + ((pz & 0x3F) << 5);
                    radar->dotBackups[dotCount].tlPixelIndex = pixIdx;
                    p = &radar->colorIndexes[pixIdx];
                    radar->dotBackups[dotCount].tlOrigColorIndex = *p;
                    radar->dotBackups[dotCount].trOrigColorIndex = radar->colorIndexes[(pixIdx + 1) & 0x7FF];
                    radar->dotBackups[dotCount].blOrigColorIndex = radar->colorIndexes[(pixIdx + 0x20) & 0x7FF];
                    radar->dotBackups[dotCount].brOrigColorIndex = radar->colorIndexes[(pixIdx + 0x21) & 0x7FF];
                    if (color == 0xE) {
                        if (px & 1) {
                            *p = color | (*p & 0xF0);
                        } else {
                            *p = (*p & 0xF) | (color << 4);
                        }
                    } else if (px & 1) {
                        *p = color | (*p & 0xF0);
                        pixIdx = (pixIdx + 1) & 0x7FF;
                        p = &radar->colorIndexes[pixIdx];
                        *p = (*p & 0xF) | (color << 4);
                        pixIdx = (pixIdx + 0x1F) & 0x7FF;
                        p = &radar->colorIndexes[pixIdx];
                        *p = color | (*p & 0xF0);
                        q = &radar->colorIndexes[(pixIdx + 1) & 0x7FF];
                        *q = (*q & 0xF) | (color << 4);
                    } else {
                        *p = color | (color << 4);
                        radar->colorIndexes[(pixIdx + 0x20) & 0x7FF] = color | (color << 4);
                    }
                    dotCount++;
                    if (dotCount >= 64) {
                        break;
                    }
                    dx = pos[0] - craft[0];
                    dz = pos[2] - craft[2];
                    if (dx * dx + dz * dz < gRadarNearbyNpcRadius * gRadarNearbyNpcRadius) {
                        nearCount++;
                    }
                }
            }
            npcIdx = revalidateNpcSlotIterator(&iter);
        }
        gRadarNearbyNpcCounts[i >> 1] = nearCount;
    }
    radar->numRadarDots = dotCount;
}

void findClosestRadarContactAndSetSweep(struct Radar *radar, f32 *craft, f32 *unused UNUSED, f32 alpha) {
    f32 d[3];
    s32 i;
    s32 bestIdx;
    f32 bestDist UB_INIT(0);
    f32 dist;
    struct UnkRegisteredObject *marker;
    s32 visible;
    struct RadarTargetSource *linked;
    struct RadarVec3 *npcPos;

    bestIdx = -1;
    for (i = 0; i < gRadarObjectiveMarkerCount; i++) {
        marker = gRadarObjectiveMarkers[i];
        visible = 1;
        if (marker->reqBool > 0) {
            visible = gObjectiveBooleans[marker->reqBool - 1] != 0;
        }
        if (marker->reqCountIdx > 0 && gObjectiveCounts[marker->reqCountIdx - 1] < marker->reqCount) {
            visible = 0;
        }
        if (marker->blockBool > 0 && gObjectiveBooleans[marker->blockBool - 1] != 0) {
            visible = 0;
        }
        if (marker->maxCountIdx > 0 && gObjectiveCounts[marker->maxCountIdx - 1] >= marker->maxCount) {
            visible = 0;
        }
        if (visible) {
            linked = (struct RadarTargetSource *)(uintptr_t)marker->linkedItem;
            if (linked != NULL) {
                if (linked->npcIdx != 0xFFFF && (npcPos = getNpcFrame(linked->npcIdx)) != NULL) {
                    marker->pos = *npcPos;
                } else {
                    marker->pos = linked->pos;
                }
            }
            d[0] = marker->pos.v[0] - craft[0];
            d[2] = marker->pos.v[2] - craft[2];
            dist = d[0] * d[0] + d[2] * d[2];
            if (bestIdx < 0 || dist < bestDist) {
                bestIdx = i;
                bestDist = dist;
            }
        } else if (i == radar->arcMarkerIdx) {
            radar->arcMarkerIdx = -1;
        }
    }
    if (radar->arcMarkerIdx >= 0) {
        if (bestIdx != radar->arcMarkerIdx) {
            d[0] = gRadarObjectiveMarkers[radar->arcMarkerIdx]->pos.v[0] - craft[0];
            d[2] = gRadarObjectiveMarkers[radar->arcMarkerIdx]->pos.v[2] - craft[2];
            dist = d[0] * d[0] + d[2] * d[2];
            dist *= 1.5625f;
            if (bestIdx >= 0 && bestDist < dist) {
                radar->arcMarkerIdx = bestIdx;
                radar->arcFadeTimer = 0.0f;
            }
        } else if (bestIdx < 0) {
            radar->arcMarkerIdx = bestIdx;
            radar->arcFadeTimer = 0.0f;
        } else {
            goto sweep;
        }
    } else {
        radar->arcMarkerIdx = bestIdx;
        radar->arcFadeTimer = 0.0f;
    }
    if (radar->arcMarkerIdx >= 0) {
    sweep:
        d[0] = gRadarObjectiveMarkers[radar->arcMarkerIdx]->pos.v[0] - craft[0];
        d[2] = gRadarObjectiveMarkers[radar->arcMarkerIdx]->pos.v[2] - craft[2];
        dist = sqrtfAsm(d[0] * d[0] + d[2] * d[2]);
        if (dist > 8.0f) {
            if (dist > 20.0f) {
                dist = 20.0f;
            }
            dist = 1.0f - (dist - 8.0f) / 12.0f;
            radar->arcBearingDeg = atan2Approx(d[0], d[2]) * 57.29578f;
            radar->arcHalfWidthDeg = dist * 145.0f + 15.0f;
            radar->arcAlpha = (1.0f - dist) * alpha;
        } else {
            radar->arcAlpha = 0.0f;
        }
    } else {
        radar->arcAlpha = 0.0f;
    }
}

void renderRadarSweep(struct Radar *radar, f32 *craft UNUSED, f32 dirX, f32 dirZ) {
    struct rgba arcColor;
    struct RadarFaceView *face;
    struct vertex *verts;
    s32 n;
    f32 t;
    f32 start;
    f32 end;
    f32 range;
    f32 acc;
    f32 frac;
    s32 seg;
    s32 i0;
    s32 next;
    f32 x;
    f32 frac2;

    face = &((struct RadarFaceView *)radar->faces)[7];
    verts = radar->radarmeshdef1.vertex_pointers[0];
    n = 0;
    if (radar->arcAlpha > 0.0f) {
        if (radar->arcFadeTimer < 1.0f) {
            t = (sinf(radar->arcFadeTimer * 3.0f * 2.0f * M_PI_F - M_PI_F / 2.0f) + 1.0f) * 0.5f;
            arcColor.r = (u32)(t * 0.0f + 255.0f);
            arcColor.g = (u32)(t * 77.0f + 143.0f);
            arcColor.b = (u32)(t * 188.0f + 32.0f);
            t = radar->arcFadeTimer / 0.33333334f;
            if (t < 1.0f) {
                arcColor.a = (u32)(t * 255.0f);
            } else {
                arcColor.a = 255;
            }
        } else {
            arcColor.r = 255;
            arcColor.g = 143;
            arcColor.b = 32;
            arcColor.a = 255;
        }
        arcColor.a = (u32)(arcColor.a * radar->arcAlpha);
        if (dirZ > 0.0f) {
            t = asinfApprox(dirX);
        } else {
            t = M_PI_F - asinfApprox(dirX);
        }
        start = floatModulo((radar->arcBearingDeg - radar->arcHalfWidthDeg) * 0.017453292f + 12.566371f - t, 6.2831855f);
        end = floatModulo((radar->arcBearingDeg + radar->arcHalfWidthDeg) * 0.017453292f + 12.566371f - t, 6.2831855f);
        if (end < start) {
            end += 6.2831855f;
        }
        acc = 0.0f;
        start /= 0.7853982f;
        end /= 0.7853982f;
        range = end - start;
        if (start < end) {
            do {
                x = start + 0.5f;
                // no-op branch (identical arms, merged by jump2), needed to match: the join stops
                // cse from knowing frac == x, so (s32)frac is truncated again as in the target
                if (n > 0) {
                    frac = x;
                } else {
                    frac = x;
                }
                seg = (s32)x;
                frac -= (s32)frac;
                i0 = seg % 8;
                face->vi[1] = i0;
                next = i0 + 1;
                next %= 8;
                face->vi[2] = next;
                if (n == 0) {
                    verts[8].x = verts[i0].x + (verts[next].x - verts[i0].x) * frac;
                    verts[8].y = verts[i0].y + (verts[next].y - verts[i0].y) * frac;
                    verts[8].z = verts[i0].z + (verts[next].z - verts[i0].z) * frac;
                    face->vi[1] = 8;
                }
                face->tc[1].s = (u32)(acc / range * 4096.0f);
                acc += 1.0f - frac;
                if (acc > range) {
                    acc = range;
                }
                face->tc[2].s = (u32)(acc / range * 4096.0f);
                start += 1.0f - frac;
                if (start > end) {
                    do { // needed to match: sets the hoisted 0.5f register's priority
                        x = end + 0.5f;
                    } while (0);
                    next = i0 + 1;
                    // a separate variable from frac, and x reused, are both needed to match
                    frac2 = x;
                    frac2 -= (s32)frac2;
                    verts[9].x = verts[i0].x + (verts[next % 8].x - verts[i0].x) * frac2;
                    verts[9].y = verts[i0].y + (verts[next % 8].y - verts[i0].y) * frac2;
                    verts[9].z = verts[i0].z + (verts[next % 8].z - verts[i0].z) * frac2;
                    start = end;
                    face->vi[2] = 9;
                }
                face->color = arcColor;
                face--;
                n++;
            } while (n < 8 && start < end);
        }
    }
    radar->facegroup.face_offset = (struct face *)(face + 1);
    radar->facegroup.face_count = n + 8;
}

struct RadarMat43 {
    f32 m[4][3];
};

extern f32 gHudOpacity;
f32 getCockpitDisplayTimer(void);
u8 getHudSecondaryWeaponCount(void);
void updateRadarMapTexCoords(struct Radar *, f32 *, f32, f32, f32);
void findClosestRadarContactAndSetSweep(struct Radar *, f32 *, f32 *, f32);
void renderRadarSweep(struct Radar *, f32 *, f32, f32);
void placeRadarDots(struct Radar *, f32 *);


void renderRadarMinimap(struct Radar *radar) {
    f32 *craft;
    s32 i;
    u16 pixIdx;
    s32 mapX;
    s32 mapZ;
    f32 speed;
    f32 alpha;

    craft = getPlayerCraftPosition(0);
    for (i = radar->numRadarDots - 1; i >= 0; i--) {
        pixIdx = radar->dotBackups[i].tlPixelIndex;
        radar->colorIndexes[pixIdx] = radar->dotBackups[i].tlOrigColorIndex;
        radar->colorIndexes[(pixIdx + 1) & 0x7FF] = radar->dotBackups[i].trOrigColorIndex;
        radar->colorIndexes[(pixIdx + 0x20) & 0x7FF] = radar->dotBackups[i].blOrigColorIndex;
        radar->colorIndexes[(pixIdx + 0x21) & 0x7FF] = radar->dotBackups[i].brOrigColorIndex;
    }
    radar->numRadarDots = 0;
    mapX = craft[0] * 0.5f;
    mapZ = craft[2] * 0.5f;
    if (mapX != radar->mapCenterX || mapZ != radar->mapCenterZ) {
        if (mapZ < radar->mapCenterZ) {
            rasterizeRadarTerrainRow(radar, radar->mapCenterZ - 16);
            radar->mapCenterZ--;
        } else if (radar->mapCenterZ < mapZ) {
            rasterizeRadarTerrainRow(radar, radar->mapCenterZ + 16);
            radar->mapCenterZ++;
        }
        if (mapX < radar->mapCenterX) {
            rasterizeRadarTerrainColumn(radar, radar->mapCenterX - 16);
            radar->mapCenterX--;
        } else if (radar->mapCenterX < mapX) {
            rasterizeRadarTerrainColumn(radar, radar->mapCenterX + 16);
            radar->mapCenterX++;
        }
    }
    speed = sqrtfAsm(craft[3] * craft[3] + craft[5] * craft[5]);
    if (gSceneViewSlots[0].camera->viewMode != 3 || !(gGameSettings.unlockAndSettingsFlags[0] & 0x10) || radar->hasCockpitRadar == 0) {
        radar->radarmeshdef1.vertex_pointers[0] = radar->hudOctagonCorners;
        *(struct RadarMat43 *)radar->radarmeshdef0.mtx = *(struct RadarMat43 *)radar->matrix1;
        alpha = gHudOpacity;
    } else {
        copyCockpitModelMatrix((struct UnkMat4x3Copy *)radar->radarmeshdef0.mtx);
        radar->radarmeshdef1.vertex_pointers[0] = radar->cockpitOctagonCorners;
        if ((gGameSettings.unlockAndSettingsFlags[0] & 0x10) && !(gPlayers[0].inner.stateFlags.flags & 0x100) &&
            getCockpitDisplayTimer() == 0.0f && (!isBombSightActive() || !getHudSecondaryWeaponCount())) {
            alpha = 1.0f;
        } else {
            alpha = 0.0f;
        }
    }
    updateRadarMapTexCoords(radar, craft, craft[3] / speed, craft[5] / speed, alpha);
    findClosestRadarContactAndSetSweep(radar, craft, &craft[3], alpha);
    renderRadarSweep(radar, craft, craft[3] / speed, craft[5] / speed);
    placeRadarDots(radar, craft);
    reloadMaterialSlot(radar->textureId1, &radar->material, &radar->texture, 0);
}

u16 getRadarNearbyNpcCount(s32 category) {
    s32 i = 0;

    while (radarBlipCategoryColors[i] != 0xFF) {
        if (radarBlipCategoryColors[i] == category) {
            break;
        }
        i += 2;
    }
    if (radarBlipCategoryColors[i] != 0xFF) {
        return gRadarNearbyNpcCounts[i >> 1];
    }
    return 0;
}

void clearRadarObjectiveMarkers(void) {
    gRadarObjectiveMarkerCount = 0;
}


void registerRadarObjectiveMarker(struct UnkRegisteredObject *marker) {
    void *item;

    if (gRadarObjectiveMarkerCount < 32) {
        gRadarObjectiveMarkers[gRadarObjectiveMarkerCount++] = marker;
        if (marker->linkedItem != 0) {
            if (*((u8 *)marker + marker->linkedItem) == '-') {
                marker->linkedItem = 0;
            } else {
                item = getLevelDatItemByName((char *)marker + marker->linkedItem);
                if (item != NULL) {
                    marker->linkedItem = (u32)(uintptr_t)item;
                } else {
                    marker->linkedItem = 0;
                }
            }
        }
    }
}

void recenterRadarOnPlayerCraft(void) {
    f32 *craft;
    s32 i;
    struct Radar *radar;

    radar = gRadar;
    craft = getPlayerPosition(0);
    radar->mapCenterX = craft[0] * 0.5f;
    radar->mapCenterZ = craft[2] * 0.5f;
    for (i = -0x10; i < 0x10; i++) {
        rasterizeRadarTerrainColumn(radar, radar->mapCenterX + i);
    }
    radar->numRadarDots = 0;
    reloadMaterialSlot(radar->textureId1, &radar->material, &radar->texture, 0);
    radar->arcMarkerIdx = -1;
    radar->arcFadeTimer = 0.0f;
}

void advanceRadarArcFadeTimer(struct Radar *radar, f32 dt) {
    if (radar->arcFadeTimer < 1.0f) {
        radar->arcFadeTimer += dt;
    }
}

u8 hasCockpitRadarPanel(struct Radar *radar) {
    return radar->hasCockpitRadar;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/radar_display", fake_func_800C64A4);

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
const u32 rodat_junk_0C4DB0[] = {
    0x93C30004,
    0x3C01801D,
    0x00220821,
};
