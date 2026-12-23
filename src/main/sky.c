// The level sky, run as an NPC: skyNpcHandler (spawned by the terrain render NPC) loads the
// level/sky_<n> dome, splits it into 8 sector meshes plus 8 horizon-band meshes (loadSkyHorizonHob), adds the sun or
// moon bodies and, on one level, the tl_clouds cloud layers (loadTopCloudsAsset). Each frame it places all of them
// around the camera, links the visible sectors (linkVisibleSkySectors), scrolls the cloud layers
// (updateCloudLayers) and adds three screen rects, two of them split along the horizon line (addSkyHorizonScreenRects).
// State: struct SkyState. Also holds allocAllInitialNpcSlots.
#include "common.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"

#include "hob.h"
#include "common_variables.h"
#include "game_settings.h"
#include "levels.h"

#include "common_types.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/npc_slots.h"
#include "main/sky.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/display_list_builder.h"
#include "main/asset_subchunk_loading.h"
#include "main/level_config.h"
#include "main/192E0.h"
#include "main/random_numbers.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/matrix_frame_math.h"
#include "main/scene_slots.h"

struct vertex gCloudQuadVertices[] = {
    {0xFF80, 0x0000, 0xFF80, 0x0000},
    {0x0080, 0x0000, 0xFF80, 0x0000},
    {0x0080, 0x0000, 0x0080, 0x0000},
    {0xFF80, 0x0000, 0x0080, 0x0000},
};

f32 gCloudLayerTiltDegrees[] = {
    5.0f,
    -5.0f,
    21.0f,
    -21.0f,
};

struct SkySector {
    struct SkySector *next;
    struct SkySector *prev;
    u8 pad08[offsetof(struct meshdef1, some_float) - 2 * sizeof(void *)];
    f32 unk1C;
    u8 pad20[sizeof(struct meshdef1) - offsetof(struct meshdef1, some_float) - sizeof(f32)];
};

struct SkySectorMesh {
    u8 pad00[offsetof(struct MeshInstance, meshdef0) + offsetof(struct meshdef0_inner, meshdef1_pointer)];
    struct SkySector *list;
};

struct SkySectorState {
    u8 pad00[0x18];
    struct SkySectorMesh *mesh;       /* 0x18 */
    struct SkySector segments[16]; /* 0x1C: SkyState.segments, 8 sky sectors then their 8 horizon bands */
};


struct SkyLightDir {
    u8 pad00[0x10];
    struct Struct3f dir; /* 0x10 */
};

struct SkyListNode {
    struct SkyListNode *next;
    struct SkyListNode *prev;
};

struct SkyObjectList {
    struct SkyListNode *head;
};

struct HorizonFace {
    u32 flags;                /* 0x00 */
    u32 stuffed_data;         /* 0x04 */
    u32 material;             /* 0x08 */
    u16 indices[4];           /* 0x0C */
    struct rgba colors[4];    /* 0x14 */
}; /* size 0x24 */

struct SkyState {
    s32 unk000;                       /* 0x000 */
    f32 scale;                        /* 0x004 */
    f32 horizonY;                     /* 0x008 */
    f32 pitchDivisor;                 /* 0x00C */
    f32 meshMaxY;                     /* 0x010: highest vertex y of the sky mesh / 256 */
    f32 meshMaxX;                     /* 0x014: highest vertex x of the sky mesh / 256 */
    struct MeshInstance *mesh;                       /* 0x018 */
    struct meshdef1 segments[16];     /* 0x01C: 8 sky sectors (45 degrees each), then the 8 horizon bands */
    struct facegroup groups[16];      /* 0x5DC */
    struct HorizonFace hfaces[30];    /* 0x6DC */
    struct vertex hverts[30][4];      /* 0xB14 */
    struct MeshInstance *bodyMesh[2];                /* 0xED4 */
    s32 bodyCount;                    /* 0xEDC */
    Vec3f bodyOffset[2]; /* 0xEE0 */
    f32 bodyScale[2];                 /* 0xEF8 */
    u8 *particles;                    /* 0xF00 */
    struct Struct3f lightDir;         /* 0xF04 */
    s32 unkF10;                       /* 0xF10 */
};

struct SkyNpc {
    u8 pad00[4];
    struct SkyState *walker;
};

extern u8 gEndingCutsceneActive;

void *rs_malloc(u32, u16);
void rs_free(void *);
s32 isCraftAvailableByIdx(s32);
void loadSkyHorizonHob(struct SkyState *);
void loadTopCloudsAsset(struct SkyState *);
f32 getLevelSkyHorizonY(void);
f32 getLevelSkyPitchDivisor(void);

void updateCloudLayers(void *, void *, struct SkyState *, f32 *, f32 *);
struct SkyDrawCtx;
void addSkyHorizonScreenRects(struct SkyDrawCtx *, struct SkyState *, f32 *);


struct CloudFace {
    u32 flags;                /* 0x00 */
    u32 stuffed_data;         /* 0x04 */
    u32 material;             /* 0x08 */
    u16 indices[4];           /* 0x0C */
    s16 uv[4][2];             /* 0x14 */
    struct rgba color;        /* 0x24 */
}; /* size 0x28 */

struct CloudLayer {
    f32 height;               /* 0x00 */
    f32 parallax;             /* 0x04 */
    f32 x;                    /* 0x08 */
    f32 z;                    /* 0x0C */
    f32 prevX;                /* 0x10 */
    f32 prevZ;                /* 0x14 */
    union {
        u8 rows[4][4];
        u8 cells[16];
    } grid;                   /* 0x18: [z][x] cloud tile index per cell, 0xFF = empty */
    u8 pad28[0x38 - 0x28];
}; /* size 0x38 */

#define CLOUD_CELLS (4 * 16)

struct CloudLayers {
    struct meshdef0_inner nodes[CLOUD_CELLS];  /* 0x0000 */
    struct meshdef1 meshes[CLOUD_CELLS];       /* 0x0ED8 */
    struct meshdef1 cloudMeshes[14];  /* 0x20D0 */
    struct facegroup groups[14];      /* 0x25D8 */
    struct CloudFace faces[14];       /* 0x26B8 */
    u8 pad28E8[0x2B44 - 0x28E8];
    u16 *materials;                   /* 0x2B44 */
    u8 unk2B48[CLOUD_CELLS];                   /* 0x2B48 */
    u8 unk2B7A[CLOUD_CELLS];                   /* 0x2B7A */
    u8 unk2BAC;                       /* 0x2BAC */
    struct CloudLayer layers[4];      /* 0x2BB0 */
}; /* size 0x2C90 */

void loadTopCloudsAsset(struct SkyState *walker) {
    struct CloudLayers *p;
    struct CloudFace *f;
    s32 i;
    struct CloudLayer *l;
    s32 k;

    p = rs_malloc(sizeof(struct CloudLayers), 0);
    walker->particles = (u8 *)p;
    p->materials = loadAssetAndIterateSubchunks("gnrc_stuff/tl_clouds", NULL, NULL, 0, 0);
    for (i = 0; i < CLOUD_CELLS; i++) {
        p->nodes[i].firstChild = NULL;
        p->nodes[i].parent = NULL;
        p->nodes[i].prev_meshdef0_pointer = NULL;
        p->nodes[i].next_meshdef0_pointer = NULL;
        p->nodes[i].meshdef1_pointer = &p->meshes[i];
        p->nodes[i].two_floats[0] = 0.0f;
        p->meshes[i].prev_meshdef1_pointer = NULL;
        p->meshes[i].next_meshdef1_pointer = NULL;
        p->meshes[i].sourceMesh = 0;
        p->meshes[i].flags = 4;
        p->meshes[i].some_float = 0.0f;
        p->meshes[i].unk10 = 0;
        p->meshes[i].vertex_counts[0] = 4;
        p->meshes[i].vertex_counts[1] = 0;
        p->meshes[i].facegroup_pointer = NULL;
        p->meshes[i].vertex_pointers[0] = gCloudQuadVertices;
        p->meshes[i].vertex_pointers[1] = NULL;
        resetMeshFrameStamp(&p->meshes[i]);
        p->unk2B7A[i] = i;
        p->unk2B48[i] = 0xFF;
    }
    for (i = 0, f = p->faces; i < 14; i++, f++) {
        p->cloudMeshes[i].flags = 0x02970008;
        p->cloudMeshes[i].vertex_counts[0] = 4;
        p->meshes[i].prev_meshdef1_pointer = NULL; /* sic: the original clears meshes[i], not cloudMeshes[i] */
        p->cloudMeshes[i].next_meshdef1_pointer = NULL;
        p->cloudMeshes[i].sourceMesh = 0;
        p->cloudMeshes[i].some_float = 0.0f;
        p->cloudMeshes[i].unk10 = 0;
        p->cloudMeshes[i].vertex_counts[1] = 0;
        p->cloudMeshes[i].facegroup_pointer = &p->groups[i];
        p->cloudMeshes[i].vertex_pointers[0] = gCloudQuadVertices;
        p->cloudMeshes[i].vertex_pointers[1] = NULL;
        resetMeshFrameStamp(&p->cloudMeshes[i]);
        p->groups[i].prev_facegroup = NULL;
        p->groups[i].next_facegroup = NULL;
        p->groups[i].face_offset = (struct face *)&p->faces[i];
        p->groups[i].face_count = 1;
        /* needed to match: the first stores go through p->faces[i], &p->faces[i] and the walking f, three
           separate address registers in the target */
        p->faces[i].flags = 0xC;
        (&p->faces[i])->stuffed_data = 0x0A0C9005;
        (&p->faces[i])->material = 0;
        f->flags |= 0x82;
        f->material = p->materials[i % 7] << 16;
        f->indices[2] = 2;
        f->indices[0] = 0;
        f->indices[3] = 1;
        f->indices[1] = 3;
        f->uv[0][0] = 0;
        f->uv[0][1] = 0;
        f->uv[3][0] = 0;
        f->uv[3][1] = 0x1000;
        f->uv[2][0] = 0x1000;
        f->uv[2][1] = 0x1000;
        f->uv[1][0] = 0x1000;
        f->uv[1][1] = 0;
        if (i < 7) {
            f->color.r = 0xC3;
            f->color.g = 0xA3;
            f->color.b = 0x77;
        } else {
            f->color.r = 0xB6;
            f->color.g = 0x8C;
            f->color.b = 0x57;
        }
        f->color.a = 0xFF;
    }
    for (k = 0; k < 4; k++) {
        l = &p->layers[k];
        /* nested form and the unsigned test give the target's branch chain and literal order */
        if (k != 0) {
            if (k != 1) {
                if (k == 2) {
                    l->height = 15.0f;
                } else {
                    l->height = -15.0f;
                }
            } else {
                l->height = -5.0f;
            }
        } else {
            l->height = 5.0f;
        }
        if ((u32)k < 2) {
            l->parallax = 1.0f;
        } else {
            l->parallax = 0.5f;
        }
        l->prevX = l->prevZ = l->x = l->z = 0.0f;
        for (i = 0; i < 16; i++) {
            l->grid.cells[i] = 0xFF;
        }
    }
    p->unk2BAC = 0x31;
}

f32 sinf(f32);

void updateCloudLayers(void *list, void *camera, struct SkyState *walker, f32 *view, f32 *pos) {
    f32 cellPos[3];
    f32 rot[12];
    f32 unusedMtx[12] UNUSED; /* needed to match: two unreferenced locals the frame layout requires */
    f32 axis[3];
    f32 dir[3];
    f32 unusedQuat[4] UNUSED;
    f32 quat[4];
    struct CloudLayers *p;
    struct meshdef1 *clouds;
    struct CloudLayer *l;
    struct meshdef0_inner *node;
    struct meshdef0_inner *head;
    f32 tilt;
    f32 zoff;
    f32 xoff;
    f32 t;
    s32 layer;
    s32 count;
    s32 n64Count;
    s32 i;
    s32 j;

    count = 0;
    n64Count = 0;
    p = (struct CloudLayers *)walker->particles;
    clouds = p->cloudMeshes;
    for (layer = 0; layer < 4; layer++) {
        l = &p->layers[layer];
        cellPos[1] = pos[1] + l->height;
        l->x += pos[0] * l->parallax - l->prevX;
        if (l->x < 0.0f) {
            l->x = 30.0f - floatModulo(-l->x, 30.0f);
            for (i = 0; i < 4; i++) {
                for (j = 3; j > 0; j--) {
                    l->grid.rows[i][j] = l->grid.rows[i][j - 1];
                }
                l->grid.rows[i][0] = 0xFF;
            }
        } else if (30.0f < l->x) {
            l->x = floatModulo(l->x, 30.0f);
            for (i = 0; i < 4; i++) {
                for (j = 1; j < 4; j++) {
                    l->grid.rows[i][j - 1] = l->grid.rows[i][j];
                }
                l->grid.rows[i][j - 1] = 0xFF;
            }
        }
        l->prevX = pos[0] * l->parallax;
        l->z += pos[2] * l->parallax - l->prevZ;
        if (l->z < 0.0f) {
            l->z = 30.0f - floatModulo(-l->z, 30.0f);
            for (i = 3; i > 0; i--) {
                for (j = 0; j < 4; j++) {
                    l->grid.rows[i][j] = l->grid.rows[i - 1][j];
                }
            }
            for (j = 0; j < 4; j++) {
                l->grid.cells[j] = 0xFF;
            }
        } else if (30.0f < l->z) {
            l->z = floatModulo(l->z, 30.0f);
            for (i = 1; i < 4; i++) {
                for (j = 0; j < 4; j++) {
                    l->grid.rows[i - 1][j] = l->grid.rows[i][j];
                }
            }
            /* the flat index keeps this loop from being reversed like the one above */
            for (j = 0; j < 4; j++) {
                l->grid.cells[12 + j] = 0xFF;
            }
        }
        l->prevZ = pos[2] * l->parallax;
        t = fabsfAsm(view[4]);
        if (t < 0.999f) {
            tilt = 1.0f - asinfApprox(t) * 0.63661975f;
            t = 1.0f - sinf((0.5f - tilt) * 3.1415927f);
            dir[0] = view[3];
            dir[1] = 0.0f;
            dir[2] = view[5];
            tilt = t * 0.5f;
            normalize_vector(dir);
            axis[0] = dir[2];
            axis[1] = 0.0f;
            axis[2] = -dir[0];
            quatFromAxisAngle(quat, axis, gCloudLayerTiltDegrees[layer] * tilt);
            quatToRotationMatrix(quat, (f32 (*)[3])rot);
            translateMat34((f32 (*)[3])rot, view[0], view[1], view[2]);
        } else {
            tilt = 0.0f;
        }
        for (zoff = -30.0f, j = 0; j < 16; zoff += 30.0f) {
            if (n64Count >= 50) {
                break;
            }
            for (i = 0, xoff = -30.0f; i < 4; j++, i++, xoff += 30.0f) {
                if (l->grid.cells[j] == 0xFF) {
                    l->grid.cells[j] = (s16)rand() % 7;
                }
                cellPos[0] = pos[0] - l->x + xoff;
                cellPos[2] = pos[2] - l->z + zoff;
                if (isSphereInViewFrustum(camera, NULL, cellPos, 30.0f, NULL)) {
                    node = &p->nodes[count];
                    p->meshes[count].sourceMesh = (u32)&clouds[layer >= 3 ? l->grid.cells[j] + 7 : l->grid.cells[j]];
                    buildScaleMat34(node->mtx, 30.0f, 1.0f, 30.0f);
                    translateMat34(node->mtx, cellPos[0], cellPos[1], cellPos[2]);
                    if (tilt != 0.0f) {
                        translateMat34(node->mtx, -view[0], -view[1], -view[2]);
                        mat3x4Multiply((f32 (*)[3])rot, node->mtx, node->mtx);
                    }
                    head = *(struct meshdef0_inner **)list;
                    node->next_meshdef0_pointer = (struct meshdef0 *)head;
                    if (head != NULL) {
                        head->prev_meshdef0_pointer = (struct meshdef0 *)node;
                    }
                    count++;
                    node->prev_meshdef0_pointer = NULL;
                    *(struct meshdef0_inner **)list = node;
                }
                if (isSphereInViewFrustumN64(camera, NULL, cellPos, 30.0f, NULL) && ++n64Count >= 50) {
                    break;
                }
            }
        }
    }
}

u16 findTextureByName(char *);

#define FACE_INDICES(f) ((u16 *)((u8 *)(f) + (((f)->stuffed_data & 0xFC0000) >> 16)))
#define FACE_SIZE(f) (((f)->stuffed_data & 0x3F000000) >> 22)
#define ABS(x) ((x) < 0 ? -(x) : (x))

void loadSkyHorizonHob(struct SkyState *walker) {
    u16 *bufs[16];
    u16 counts[16];
    struct vertex center;
    struct rgba color;
    struct object_entry *obj;
    u8 *copy;
    u32 sectorFlags;
    u32 horizonFlags;
    s32 maxY;
    s32 maxX;
    s32 nquads;
    struct facegroup *fg;
    struct vertex *verts;
    struct face *f;
    u16 *idx;
    struct HorizonFace *hf;
    struct vertex *hv;
    s32 offset;
    s32 i;
    s32 j;
    s32 k;

    maxY = -20000;
    maxX = maxY;
    sectorFlags = getLevelSkySectorMeshFlags() | 0x3D0008;
    horizonFlags = getLevelHorizonMeshFlags() | 0x3D0008;
    copyLevelHorizonColor(&color);
    obj = getHobObjectByName("sky");
    fg = obj->meshdef0->inner.meshdef1_pointer->facegroup_pointer;
    verts = obj->meshdef0->inner.meshdef1_pointer->vertex_pointers[0];
    findTextureByName("sky_horizon");
    for (i = 0; i < 16; i++) {
        bufs[i] = rs_malloc(fg->face_count * 2, 0);
        counts[i] = 0;
    }
    f = fg->face_offset;
    for (i = 0; (u32)i < fg->face_count; i++) {
        idx = FACE_INDICES(f);
        if (f->flags & 8) {
            for (j = 0; j < 4; j++) {
                if (maxY < verts[idx[j]].y) {
                    maxY = verts[idx[j]].y;
                }
                if (maxX < verts[idx[j]].x) {
                    maxX = verts[idx[j]].x;
                }
            }
        }
        f = (struct face *)((u8 *)f + FACE_SIZE(f));
    }
    walker->meshMaxY = maxY * 0.00390625f;
    walker->meshMaxX = maxX * 0.00390625f;
    offset = 0;
    nquads = 0;
    // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
    /* Dead clamp (maxX is reassigned before its next use, so gcc deletes it), needed to match: its branch label
       sits between `offset = 0` and the loop's `i = 0` until jump2, so reload_cse no longer rewrites `i = 0` as
       a copy of offset (`move s3,s4`); the slti compare keeps the block's schedule. */
    if (maxX < 10) {
        maxX = 10;
    }
    for (i = 0, f = fg->face_offset; (u32)i < fg->face_count;
         i++, offset += (f->stuffed_data >> 22) & 0xFC, f = (struct face *)((u8 *)f + ((f->stuffed_data >> 22) & 0xFC))) {
        idx = (u16 *)((u8 *)f + ((f->stuffed_data >> 16) & 0xFC));
        center.x = verts[idx[0]].x + (verts[idx[1]].x + verts[idx[2]].x - verts[idx[0]].x * 2) / 2;
        center.z = verts[idx[0]].z + (verts[idx[1]].z + verts[idx[2]].z - verts[idx[0]].z * 2) / 2;
        j = (s32)(atan2Approx(center.x, center.z) / 0.7853982f) & 7;
        bufs[j][counts[j]] = offset;
        counts[j]++;
        if (!(f->flags & 8)) {
            continue;
        }
        k = 0;
        if (nquads < 30) {
            for (; k < 4; k++) {
                if (ABS(maxY - verts[idx[k]].y) < 10) {
                    bufs[j + 8][counts[j + 8]] = offset;
                    nquads++;
                    counts[j + 8]++;
                    break;
                }
            }
        }
    }
    copy = rs_malloc((u16)offset, 0);
    nquads = 0;
    zmemcpy(copy, fg->face_offset, (u16)offset);
    maxX = ((s32 (*)(void))getLevelHorizonBandHeight)(); /* the target uses the result unextended: the original saw an int return */
    /* f now walks the destination faces, and is reused for the source face of each horizon quad */
    f = fg->face_offset;
    for (i = 0; i < 16; i++) {
        zmemcpy(&walker->segments[i], obj->meshdef0->inner.meshdef1_pointer, sizeof(struct meshdef1));
        walker->segments[i].next_meshdef1_pointer = NULL;
        walker->segments[i].prev_meshdef1_pointer = NULL;
        if (i < 8) {
            walker->segments[i].flags = sectorFlags;
        } else {
            walker->segments[i].flags = horizonFlags;
        }
        walker->segments[i].facegroup_pointer = &walker->groups[i];
        walker->segments[i].some_float = 1.0f;
        resetMeshFrameStamp(&walker->segments[i]);
        walker->groups[i].next_facegroup = NULL;
        walker->groups[i].prev_facegroup = NULL;
        walker->groups[i].face_offset = f;
        walker->groups[i].face_count = counts[i];
        if (i < 8) {
            for (j = 0; j < counts[i]; j++) {
                struct face *src = (struct face *)(copy + bufs[i][j]);

                zmemcpy(f, src, FACE_SIZE(src));
                f = (struct face *)((u8 *)f + FACE_SIZE(f));
            }
        } else if (gCurrentLevel != 10) {
            walker->groups[i].face_offset = (struct face *)&walker->hfaces[nquads];
            walker->groups[i].face_count = counts[i];
            hv = walker->hverts[nquads];
            walker->segments[i].vertex_pointers[0] = hv;
            for (j = 0; j < counts[i]; j++, nquads++) {
                f = (struct face *)(copy + bufs[i][j]);
                idx = FACE_INDICES(f);
                f = (struct face *)&walker->hfaces[nquads];
                hf = (struct HorizonFace *)f;
                hf->flags = 0x18;
                hf->stuffed_data = 0x090C5000;
                hf->material = 0;
                hf->flags |= 0x80;
                hf->colors[0] = gLevelClearColor;
                hf->colors[1] = gLevelClearColor;
                hf->colors[2] = color;
                hf->colors[3] = color;
                hf->indices[0] = j * 4 + 3;
                hf->indices[1] = j * 4 + 2;
                hf->indices[2] = j * 4 + 1;
                hf->indices[3] = j * 4;
                for (k = 0; k < 4; k++) {
                    if (ABS(maxY - verts[idx[k]].y) < 10) {
                        hv[3] = verts[idx[k]];
                        hv[0] = hv[3];
                        hv[2] = verts[idx[k + 1]];
                        hv[1] = hv[2];
                        hv[2].y += maxX;
                        hv[3].y += maxX;
                        break;
                    }
                }
                hv += 4;
            }
            walker->segments[i].vertex_counts[0] = j * 4;
        } else {
            walker->groups[i].face_offset = (struct face *)&walker->hfaces[nquads];
            walker->groups[i].face_count = 0;
            hv = walker->hverts[nquads];
            walker->segments[i].vertex_pointers[0] = hv;
        }
    }
    rs_free(copy);
    for (i = 0; i < 16; i++) {
        rs_free(bufs[i]);
    }
}

void linkVisibleSkySectors(f32 *frame, struct SkySectorState *state) {
    struct SkySector *segments = state->segments;
    s32 first;
    s32 last;
    s32 i;
    s32 center;
    struct SkySector *seg;

    if (0.66f < fabsfAsm(frame[4]) || rs64_widescreen_wide_scale() > 1.0f) {
        first = 0;
        last = 7;
    } else {
        center = (s32)(atan2Approx(frame[3], frame[5]) / 0.7853982f) & 7;
        first = center - 2;
        last = center + 2;
    }
    /* seg is built with integer arithmetic to get the target addu operand order */
    for (i = first; i <= last; i++) {
        seg = (struct SkySector *)((i & 7) * sizeof(struct SkySector) + (intptr_t)segments);
        if (i != first) {
            seg->prev = &segments[((i - 1) & 7) + 8];
        } else {
            seg->prev = NULL;
        }
        seg = (struct SkySector *)((i & 7) * sizeof(struct SkySector) + (intptr_t)segments);
        seg->next = &segments[(i & 7) + 8];
        seg[8].prev = seg;
        if (i != last) {
            seg[8].next = &segments[(i + 1) & 7];
        } else {
            seg[8].next = NULL;
        }
    }
    state->mesh->list = &state->segments[first & 7];
}

struct SkyCam {
    void *pad00[4];
    s32 width;
    s32 height;
    u8 pad18[4];
    s32 centerY;
    f32 fov;
    f32 nearZ;
    f32 farZ;
    Mat4x3 mtx;
};

struct SkyRect {
    s16 x0;
    s16 y0;
    s16 x1;
    s16 y1;
};

struct SkyRectList {
    s32 count;
    struct SkyRect *rects;
};

struct SkyDrawCtx {
    struct SkyCam *cam;
    void *pad04[4];
    struct SkyRectList *clip;
};

f32 cosf(f32);

void addSkyHorizonScreenRects(struct SkyDrawCtx *ctx, struct SkyState *walker, f32 *view) {
    f32 dir[3];
    f32 tmp[3];
    f32 proj[3];
    f32 m[12];
    f32 pts[3][3];
    f32 (*mp)[3];
    struct SkyRect *r;
    s32 marginY;
    s32 marginX;
    f32 f1;
    f32 f2;
    f32 angle;
    f32 hwf;
    f32 hhf;
    s32 i;
    s32 hh;
    s32 x;
    s32 y;
    s32 b;
    s32 a;
    s32 top;
    s32 bottom;
    s32 c;
    s32 d;
    s32 xa;
    s32 xb;

    i = rs64_widescreen_wide_scale() > 1.0f ? 1 : 2;
    r = &ctx->clip->rects[ctx->clip->count++];
    r->x0 = 0;
    r->x1 = ctx->cam->width - i;
    r->y0 = ctx->cam->centerY - ctx->cam->height / 2;
    r->y1 = r->y0 + ctx->cam->height - i;
    marginY = (u16)(getScreenHeight() / 30);
    marginX = (u16)(getScreenWidth() / 20);
    /* f1: radius, then half the field of view; f2: horizontal length, then the cotangent */
    f1 = sqrtfAsm(walker->meshMaxX * walker->meshMaxX + walker->meshMaxY * walker->meshMaxY) * walker->scale;
    dir[0] = view[3];
    dir[1] = 0.0f;
    dir[2] = view[5];
    f2 = sqrtfAsm(dir[0] * dir[0] + dir[2] * dir[2]);
    if (f2 < 0.5f) {
        return;
    }
    dir[0] /= f2;
    dir[1] = walker->meshMaxY / walker->meshMaxX / f2;
    dir[2] /= f2;
    normalize_vector(dir);
    dir[0] *= f1;
    dir[1] *= f1;
    dir[2] *= f1;
    f1 = ctx->cam->fov * 0.008726646f;
    f2 = cosf(f1) / sinf(f1);
    for (i = 0; i < 3; i++) {
        mp = (f32 (*)[3])m; /* needed to match: without it the hoisted li s8,2 moves one slot */
        if (i != 0) {
            angle = 0.0f;
            if (i == 2) {
                angle = 25.0f;
            }
        } else {
            angle = -25.0f;
        }
        buildRotationMatrixY(mp, angle);
        translateMat34((f32 (*)[3])m, walker->mesh->meshdef0[0].mtx[3][0], walker->mesh->meshdef0[0].mtx[3][1],
                      walker->mesh->meshdef0[0].mtx[3][2]);
        transformVec3ByMat34((f32 (*)[3])m, dir, tmp);
        transformVec3ByMat34(ctx->cam->mtx, tmp, proj);
        pts[i][0] = proj[0] * f2 / proj[2] * 0.75f;
        pts[i][1] = proj[1] * f2 / proj[2];
        pts[i][2] = proj[2];
    }
    hwf = ctx->cam->width / 2;
    hh = ctx->cam->height / 2;
    hhf = hh;
    r = &ctx->clip->rects[ctx->clip->count];
    x = hwf + hwf * pts[1][0];
    y = hhf + hhf * pts[1][1];
    if (fabsfAsm(ctx->cam->mtx[1][1]) > fabsfAsm(ctx->cam->mtx[1][0])) {
        if (x & 3) {
            x = (x + 4) & 0xFFFC;
        }
        a = y - x * ((pts[1][1] - pts[0][1]) / (pts[1][0] - pts[0][0]));
        b = y + (ctx->cam->width - x) * ((pts[2][1] - pts[1][1]) / (pts[2][0] - pts[1][0]));
        top = ctx->cam->centerY - hh;
        bottom = ctx->cam->centerY + hh;
        if (pts[0][0] < pts[2][0]) {
            y -= marginY;
            if (y < top) {
                y = top;
            } else if (y >= bottom) {
                y = bottom - 1;
            }
            b -= marginY;
            if (b < top) {
                b = top;
            } else if (b >= bottom) {
                b = bottom - 1;
            }
            a -= marginY;
            if (a < top) {
                a = top;
            } else if (a >= bottom) {
                a = bottom - 1;
            }
            marginY = bottom - ctx->cam->height / 10;
            if (marginY < a) {
                a = marginY;
            }
            if (marginY < b) {
                b = marginY;
            }
            r[0].x0 = x;
            r[0].x1 = ctx->cam->width - 1;
            r[0].y0 = (b < y) ? b : y;
            /* store order (x0, x1, y0, y1 per rect) sets x's live length in sched1, which decides a3/t0 for a and x */
            r[0].y1 = bottom - 1;
            r[1].x0 = 0;
            r[1].x1 = x - 1;
            r[1].y0 = (a < y) ? a : y;
            r[1].y1 = bottom - 1;
        } else {
            y += marginY;
            if (y < top) {
                y = top;
            } else if (y >= bottom) {
                y = bottom - 1;
            }
            b += marginY;
            if (b < top) {
                b = top;
            } else if (b >= bottom) {
                b = bottom - 1;
            }
            a += marginY;
            if (a < top) {
                a = top;
            } else if (a >= bottom) {
                a = bottom - 1;
            }
            marginY = top + ctx->cam->height / 10;
            if (a < marginY) {
                a = marginY;
            }
            if (b < marginY) {
                b = marginY;
            }
            r[0].x0 = x;
            r[0].x1 = ctx->cam->width - 1;
            r[0].y0 = top;
            d = y;
            if (y < b) {
                d = b;
            }
            r[0].y1 = d;
            r[1].x0 = 0;
            r[1].x1 = x - 1;
            r[1].y0 = top;
            c = y;
            if (c < a) {
                c = a;
            }
            r[1].y1 = c;
        }
    } else {
        xa = x - y * ((pts[1][0] - pts[0][0]) / (pts[1][1] - pts[0][1]));
        xb = x + (ctx->cam->height - y) * ((pts[2][0] - pts[1][0]) / (pts[2][1] - pts[1][1]));
        if (pts[0][1] < pts[2][1]) {
            x += marginY;
            if (x < 0) {
                x = 0;
            } else if (x >= ctx->cam->width) {
                x = ctx->cam->width - 1;
            }
            xa += marginX;
            if (xa < 0) {
                xa = 0;
            } else if (xa >= ctx->cam->width) {
                xa = ctx->cam->width - 1;
            }
            xb += marginX;
            if (xb < 0) {
                xb = 0;
            } else if (xb >= ctx->cam->width) {
                xb = ctx->cam->width - 1;
            }
            if (x & 3) {
                x = (x + 4) & 0xFFFC;
            }
            if (xa & 3) {
                xa = (xa + 4) & 0xFFFC;
            }
            if (xb & 3) {
                xb = (xb + 4) & 0xFFFC;
            }
            r[0].x0 = 0;
            r[0].x1 = ((x < xa) ? xa : x) - 1;
            r[0].y0 = 0;
            r[0].y1 = y;
            r[1].x0 = 0;
            r[1].x1 = ((x < xb) ? xb : x) - 1;
            r[1].y0 = y + 1;
        } else {
            x -= marginY;
            if (x < 0) {
                x = 0;
            } else if (x >= ctx->cam->width) {
                x = ctx->cam->width - 1;
            }
            xa -= marginX;
            if (xa < 0) {
                xa = 0;
            } else if (xa >= ctx->cam->width) {
                xa = ctx->cam->width - 1;
            }
            xb -= marginX;
            if (xb < 0) {
                xb = 0;
            } else if (xb >= ctx->cam->width) {
                xb = ctx->cam->width - 1;
            }
            x &= 0xFFFC;
            xa &= 0xFFFC;
            xb &= 0xFFFC;
            r[0].x0 = (xa < x) ? xa : x;
            r[0].x1 = ctx->cam->width - 1;
            r[0].y0 = 0;
            r[0].y1 = y;
            r[1].x0 = (xb < x) ? xb : x;
            r[1].x1 = ctx->cam->width - 1;
            r[1].y0 = y + 1;
        }
        r[1].y1 = ctx->cam->height - 1;
    }
    ctx->clip->count += 2;
}


/* light->dir is read through a u8 cast (and bodyMesh[0] stored through one below) so that these accesses are not
   reordered against each other; the plain struct member forms schedule differently */
static inline void orientSkyBody(f32 *v, f32 *out, struct SkyLightDir *light, f32 heightDivisor, f32 rotX, f32 rotZ, f32 rotY) {
    Mat4x3 m;

    v[0] = -*(f32 *)((u8 *)light + 0x10);
    v[2] = -*(f32 *)((u8 *)light + 0x18);
    if (v[0] == 0.0f) {
        v[0] = 1.0f;
    }
    v[1] = -sqrtfAsm(v[0] * v[0] + v[2] * v[2]) / heightDivisor;
    normalize_vector(v);
    buildScaleMat34(m, 18.0f, 18.0f, 18.0f);
    rotateMat34X(m, rotX);
    rotateMat34Z(m, rotZ);
    rotateMat34Y(m, rotY);
    rotateVec3ByMat3x3(m, v, out);
}

s32 skyNpcHandler(struct NpcContext *self, u16 action, void *payload) {
    struct SkyNpc *npc = (struct SkyNpc *)self;
    u8 **args = payload;
    char path[0x28];
    f32 v[3];
    struct SkyState *walker;
    s32 i;
    struct MeshInstance *mesh;
    struct SkyListNode *node;
    struct SkyListNode *head;
    char *name;

    walker = npc->walker;
    switch (action) {
    case 1:
        walker = rs_malloc(sizeof(struct SkyState), 0);
        npc->walker = walker;
        i = *(u8 *)&gGameSettings;
        if (gCinematicActive != 0) {
            if (i == 0x13) {
                i = 0;
            }
            if (gEndingCutsceneActive != 0) {
                i = 0x11;
            }
        }
        switch (i) {
        case 9:
            i = 8;
            break;
        case 0x10:
            i = 0;
            break;
        case 0x11:
            i = 5;
            break;
        case 0x14:
            i = 1;
            break;
        }
        sprintf(path, "level/sky_%c", (int)((i < 10) ? i + '0' : i + 'W'));
        load_hmt_and_hob(path, 0, isCraftAvailableByIdx(0) != 0 ? 2 : 0, 0);
        walker->mesh = instantiateHobObjectByName("sky");
        loadSkyHorizonHob(walker);
        if (gCinematicActive != 0 && gEndingCutsceneActive != 0) {
            walker->horizonY = 7.0f;
            walker->pitchDivisor = 1.5f;
        } else {
            walker->horizonY = getLevelSkyHorizonY() * 18.0f / 18.0f;
            walker->pitchDivisor = getLevelSkyPitchDivisor() * 18.0f / 18.0f;
        }
        walker->unk000 = 0;
        walker->bodyCount = 0;
        walker->particles = NULL;
        switch (gCurrentLevel) {
        case 10:
            loadTopCloudsAsset(walker);
            break;
        case 5:
            if (gGameSettings.expansionPakPresent != 0 || gCinematicActive != 0) {
                name = "gnrc_stuff/1ade_moon";
            } else {
                name = "gnrc_stuff/jade_moon";
            }
            load_hmt_and_hob(name, 0, 0, 0);
            walker->bodyMesh[0] = instantiateHobObjectByName("jade_moon");
            orientSkyBody(v, walker->bodyOffset[0], (struct SkyLightDir *)gLevelTerrain.lights[0], 2.0f, 0.0f, 13.0f, 0.0f);
            walker->bodyScale[0] = 2.0f;
            setMeshInstanceFlags(walker->bodyMesh[0], 0, 0x470000, 0);
            walker->bodyCount = 1;
            break;
        case 0:
        case 0x10:
            load_hmt_and_hob("gnrc_stuff/tat_sun", 0, 0, 0);
            walker->bodyMesh[0] = instantiateHobObjectByName("tat_sun");
            orientSkyBody(v, walker->bodyOffset[0], ((struct SkyLightDir *)gLevelTerrain.lights[0]), 1.8f, 0.0f, 0.0f, 0.0f);
            walker->bodyScale[0] = 1.4f;
            setMeshInstanceFlags(walker->bodyMesh[0], 0, 0x9070000, 0);
            walker->bodyMesh[1] = instantiateHobObjectByName("tat_sun2");
            orientSkyBody(v, walker->bodyOffset[1], ((struct SkyLightDir *)gLevelTerrain.lights[0]), 1.8f, -10.0f, 0.0f, 15.0f);
            walker->bodyScale[1] = 1.5f;
            setMeshInstanceFlags(walker->bodyMesh[1], 0, 0x9070000, 0);
            walker->bodyCount = 2;
            break;
        case 1:
            load_hmt_and_hob("gnrc_stuff/bark_moon", 0, 0, 0);
            walker->bodyMesh[0] = instantiateHobObjectByName("moon");
            orientSkyBody(v, walker->bodyOffset[0], (struct SkyLightDir *)gLevelTerrain.lights[0], 1.8f, 5.0f, 0.0f, 30.0f);
            walker->bodyScale[0] = 1.0f;
            setMeshInstanceFlags(walker->bodyMesh[0], 0, 0x70000, 0);
            walker->bodyCount = 1;
            break;
        default:
            break;
        }
        walker->lightDir = ((struct SkyLightDir *)gLevelTerrain.lights[0])->dir;
        walker->unkF10 = 0;
        break;
    case 2:
        for (i = 0; i < walker->bodyCount; i++) {
            releaseMeshInstance(walker->bodyMesh[i]);
        }
        releaseMeshInstance(walker->mesh);
        if (walker->particles != NULL) {
            rs_free(((struct CloudLayers *)walker->particles)->materials);
            rs_free(walker->particles);
        }
        break;
    case 3:
        break;
    case 4: {
        f32 view[12];
        f32 frame[12];
        u8 **ctx = args;

        extractFrameFromMat34((f32 (*)[3])view, (f32 (*)[3])((u8 *)gSceneViewSlots[0].camera + 0x28));
        if (walker->mesh != NULL) {
            walker->scale = 18.0f;
            for (i = 0; i < 16; i++) {
                walker->segments[i].some_float = ((struct SkyCam *)*ctx)->farZ - 0.2f;
            }
            v[0] = view[0];
            v[1] = view[1] / walker->pitchDivisor + walker->horizonY;
            v[2] = view[2];
            for (i = 0; i < walker->bodyCount; i++) {
                node = (struct SkyListNode *)&walker->bodyMesh[i]->meshdef0[0];
                frame[0] = v[0] + walker->bodyOffset[i][0];
                frame[1] = v[1] + walker->bodyOffset[i][1];
                frame[2] = v[2] + walker->bodyOffset[i][2];
                frame[3] = -(frame[0] - view[0]);
                frame[4] = -(frame[1] - view[1]);
                frame[5] = -(frame[2] - view[2]);
                if (gCurrentLevel == 0) {
                    frame[6] = view[6];
                    frame[7] = view[7];
                    frame[8] = view[8];
                } else {
                    frame[6] = 0.0f;
                    frame[8] = 0.0f;
                    frame[7] = 1.0f;
                }
                orthonormalizeFrame((f32 (*)[3])frame);
                buildMat34FromFrame(((struct meshdef0_inner *)node)->mtx, (f32 (*)[3])frame, walker->bodyScale[i]);
                head = ((struct SkyObjectList *)ctx[1])->head;
                node->next = head;
                if (head != NULL) {
                    head->prev = node;
                }
                ((struct SkyObjectList *)ctx[1])->head = node;
                node->prev = NULL;
            }
            if (walker->particles != NULL) {
                updateCloudLayers(ctx[1], ctx[0], walker, view, v);
            }
            mesh = walker->mesh;
            buildScaleMat34(mesh->meshdef0[0].mtx, walker->scale, walker->scale, walker->scale);
            translateMat34(mesh->meshdef0[0].mtx, v[0], v[1], v[2]);
            linkVisibleSkySectors(view, (struct SkySectorState *)walker);
            addSkyHorizonScreenRects((struct SkyDrawCtx *)ctx, walker, view);
            node = (struct SkyListNode *)&mesh->meshdef0[0];
            head = ((struct SkyObjectList *)ctx[1])->head;
            node->next = head;
            if (head != NULL) {
                head->prev = node;
            }
            ((struct SkyObjectList *)ctx[1])->head = node;
            node->prev = NULL;
        }
        break;
    }
    }
    return 1;
}

void allocAllInitialNpcSlots(void) {
    s32 i;

    for (i = 0; i < 0x20; i++) {
        gNpcCategoryHeads[i] = allocateNpcSlot(NULL);
    }
}

INCLUDE_ASM("asm/nonmatchings/main/sky", fake_func_8005C61C);
