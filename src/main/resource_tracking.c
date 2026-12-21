// Craft environment mapping and engine flicker. computeEnvMapUvs writes per-vertex UVs from the eye-to-vertex
// direction (canopy "wnd_a", chrome "crm_a/b", medals); load_full_header_image loads the "ref_TM" env-map texture.
// struct AnimTexState is the per-craft state: setupCraftEnvMapAndEngineNodes finds the nodes by craft model name,
// updateCraftEnvMapAndEngineFlicker refreshes the UVs and jitters the "eng_a/b" engine nodes by speed.
// Entry points: attachedMeshOverlayNpcHandler (NPC handler spawned by every player craft),
// allocAndSetupModelInstance and updateCraftEnvMapAndEngineFlicker (menus, hangar, cutscenes).
#include "rs64_native.h"
#include "common.h"

#include "main/resource_tracking.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/asset_dma_manifest.h"
#include "main/asset_subchunk_loading.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "textures.h"
#include "main/math_vec_trig.h"
#include "main/random_numbers.h"
#include "main/texture_loader.h"
#include "PR/ultratypes.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "main/192E0.h"
#include "main/mesh_objects.h"
#include <stddef.h>
#define RS64_MESH_MTX(m) ((f32 *)((struct MeshInstance *)(m))->meshdef0[0].mtx)
#include "main/scene_slots.h"
#include "main/string_utils.h"

f32 D_main_8009EBD0[4] = { 1000.0f, 2.0f, 3.0f, 200.0f };
f32 *D_main_8009EBE0[9] = { D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0, D_main_8009EBD0 };
u32 D_main_8009EC04[3] = { 0x8FC500D0, 0x0C00A49C, 0x00000000 };

struct OverlayFaceMesh {
    void *pad00[2];
    u32 *faces;
    s32 faceCount;
};

struct OverlayMeshModel {
    void *pad00[3];
    u32 flags;
    uintptr_t pad10;
    u32 pad14[2];
    f32 pad1C;
    struct OverlayFaceMesh *mesh;
    s16 (*positions)[4];
    s16 (*normals)[4];
};

u16 gEnvMapNormalCacheIds[16];
u16 gEnvMapViewDirCacheIds[16];
struct Struct3f gEnvMapNormalCache[16];
struct Struct3f gEnvMapViewDirCache[16];
u16 gEnvMapTextureId;


void computeEnvMapUvs(struct OverlayMeshModel *model, f32 *mtx, f32 *eye) {
    struct Struct3f v;
    s32 i;
    s32 faceCount;
    u32 *face;
    u16 *normalIdx;
    u16 *positionIdx;
    u16 *uv;
    s32 vertex;
    u32 faceInfo;
    u32 idx;
    s16 *src;
    struct Struct3f *out;

    for (i = 0; i < 16; i++) {
        gEnvMapViewDirCacheIds[i] = 0xFFFF;
        gEnvMapNormalCacheIds[i] = 0xFFFF;
    }
    faceCount = model->mesh->faceCount;
    face = model->mesh->faces;
    for (; faceCount > 0; faceCount--) {
        faceInfo = face[1];
        vertex = 2;
        normalIdx = (u16 *)((u8 *)face + ((faceInfo & 0xFC0) >> 4));
        positionIdx = (u16 *)((u8 *)face + ((faceInfo >> 16) & 0xFC));
        uv = (u16 *)((u8 *)face + ((faceInfo & 0x3F) << 2));
        if (face[0] & 8) {
            vertex = 3;
        }
        for (; vertex >= 0; vertex--) {
            idx = *normalIdx++;
            out = &gEnvMapNormalCache[idx & 0xF];
            if (gEnvMapNormalCacheIds[idx & 0xF] != idx) {
                gEnvMapNormalCacheIds[idx & 0xF] = idx;
                src = model->normals[idx];
                v.x = src[0];
                v.y = src[1];
                v.z = src[2];
                rotateVec3ByMat3x3((f32 (*)[3])mtx, (f32 *)&v, (f32 *)out);
                normalize_vector((f32 *)out);
            }
            idx = *positionIdx++;
            out = &gEnvMapViewDirCache[idx & 0xF];
            if (gEnvMapViewDirCacheIds[idx & 0xF] != idx) {
                gEnvMapViewDirCacheIds[idx & 0xF] = idx;
                src = model->positions[idx];
                v.x = src[0] * 0.00390625f;
                v.y = src[1] * 0.00390625f;
                v.z = src[2] * 0.00390625f;
                transformVec3ByMat34((f32 (*)[3])mtx, (f32 *)&v, (f32 *)out);
                out->x -= eye[0];
                out->y -= eye[1];
                out->z -= eye[2];
                normalize_vector((f32 *)out);
            }
            *(u32 *)uv = ((u32)(u16)(u32)((1.0f - out->x) * 4.0f * 4096.0f) << 16) |
                         (u16)(u32)((1.0f - out->z) * 4.0f * 4096.0f);
            uv += 2;
        }
        face = (u32 *)((u8 *)face + ((face[1] >> 22) & 0xFC));
    }
}

struct ListSpacingEntry {
    u8 pad00[0x4];
    s16 z;          /* 0x04: the z of an s16[4] vertex position */
    u8 pad06[0x2];
};

struct AnimTexState {
    u16 parentSlot;                           /* 0x00: NPC slot index of the craft */
    s16 craftType;                            /* 0x02: 0 awing .. 8 koelsch, -1 unknown */
    f32 *model;                               /* 0x04: the craft model (matrix at +10, position at +19) */
    struct OverlayMeshModel **canopyNode;     /* 0x08: "wnd_a" */
    struct OverlayMeshModel **chromeNodeA;    /* 0x0C: "crm_a" */
    struct OverlayMeshModel **chromeNodeB;    /* 0x10: "crm_b" */
    struct OverlayMeshModel **engineNodes[2]; /* 0x14: the "eng_a" and "eng_b" nodes */
    struct ListSpacingEntry *engineRestPositions[2]; /* 0x1C: a copy of each engine node's positions */
    s16 unk24[2];
    u8 pad28[4];
    f32 flickerSpeedMin;                      /* 0x2C */
    f32 flickerSpeedMax;                      /* 0x30 */
};

extern u8 gMenuOverlayActive;

void setupCraftEnvMapAndEngineNodes(void *, struct AnimTexState *, u16);
void updateCraftEnvMapAndEngineFlicker(struct AnimTexState *, f32 *, f32);


void setupCraftEnvMapAndEngineNodes(void *model, struct AnimTexState *self, u16 unused UNUSED) {
    char buf[16];
    s16 type;
    s32 i;
    char *name;
    struct OverlayMeshModel **node;

    name = *(char **)model;
    if (rs_strcmp((char *)name, "awing") != 0) {
        if (rs_strcmp((char *)name, "vwing") != 0) {
            if (rs_strcmp((char *)name, "xwing") != 0) {
                if (rs_strcmp((char *)name, "ywing") != 0) {
                    if (rs_strcmp((char *)name, "snowspeeder") != 0) {
                        if (rs_strcmp((char *)name, "falcon") != 0) {
                            if (rs_strcmp((char *)name, "tie_inter") != 0) {
                                if (rs_strcmp((char *)name, "koelsch") != 0) {
                                    if (rs_strcmp((char *)name, "t16") == 0) {
                                        type = 7;
                                    } else {
                                        type = -1;
                                    }
                                } else {
                                    type = 8;
                                }
                            } else {
                                type = 6;
                            }
                        } else {
                            type = 5;
                        }
                    } else {
                        type = 4;
                    }
                } else {
                    type = 3;
                }
            } else {
                type = 2;
            }
        } else {
            type = 1;
        }
    } else {
        type = 0;
    }
    self->craftType = type;
    if (type < 0) {
        return;
    }
    self->model = (f32 *)model;
    node = (struct OverlayMeshModel **)findModelChildNodeByName((void *)model, (u8 *)"wnd_a");
    self->canopyNode = node;
    if (node != NULL) {
        (*node)->flags &= ~8;
        remapMeshFaceMaterial((void *)*self->canopyNode, 0xFFFF, gEnvMapTextureId);
    }
    self->chromeNodeA = NULL;
    self->chromeNodeB = NULL;
    for (i = 0; i < 2; i++) {
        self->engineRestPositions[i] = rs_malloc(0x80, 0);
        sprintf(buf, "eng_%c", (int)(i + 'a'));
        node = (struct OverlayMeshModel **)findModelChildNodeByName((void *)model, (u8 *)buf);
        self->engineNodes[i] = node;
        /* the flag is cleared in each arm; one store after the if gives the loop counter and the
           unk24 walker swapped saved registers (score 7) */
        if (node != NULL) {
            (*node)->flags &= ~8;
            zmemcpy(self->engineRestPositions[i], (*self->engineNodes[i])->positions, 0x80);
            self->unk24[i] = 0;
        } else {
            self->unk24[i] = 0;
        }
    }
    switch (self->craftType) {
    case 0:
        self->flickerSpeedMin = 3.0f;
        self->flickerSpeedMax = 5.625f;
        break;
    case 1:
        self->flickerSpeedMin = 3.0f;
        self->flickerSpeedMax = 4.5f;
        break;
    case 2:
        self->flickerSpeedMin = 1.875f;
        self->flickerSpeedMax = 3.75f;
        break;
    case 3:
        self->flickerSpeedMin = 2.25f;
        self->flickerSpeedMax = 3.375f;
        break;
    case 4:
        self->flickerSpeedMin = 2.625f;
        self->flickerSpeedMax = 3.5625f;
        break;
    case 5:
        self->flickerSpeedMin = 2.25f;
        self->flickerSpeedMax = 5.625f;
        break;
    case 6:
        self->flickerSpeedMin = 2.625f;
        self->flickerSpeedMax = 4.5f;
        break;
    case 8:
        node = (struct OverlayMeshModel **)findModelChildNodeByName((void *)model, (u8 *)"crm_a");
        self->chromeNodeA = node;
        if (node != NULL) {
            (*node)->flags &= ~8;
        }
        node = (struct OverlayMeshModel **)findModelChildNodeByName((void *)model, (u8 *)"crm_b");
        self->chromeNodeB = node;
        if (node != NULL) {
            (*node)->flags &= ~8;
        }
        /* fallthrough */
    case 7:
        self->flickerSpeedMin = 2.25f;
        self->flickerSpeedMax = 6.0f;
        break;
    }
}


void updateCraftEnvMapAndEngineFlicker(struct AnimTexState *self, f32 *eye, f32 speed) {
    f32 t;
    u16 frames;
    struct Struct3f v;
    struct ListSpacingEntry *src;
    struct ListSpacingEntry *p;
    struct ListSpacingEntry *dst;
    u16 value;
    s32 modulus;

    t = (speed + 0.5 - self->flickerSpeedMin) / (self->flickerSpeedMax - self->flickerSpeedMin);
    if (t < 0.0f) {
        t = 0.0f;
    }
    frames = (u32)(t * 1024.0f + 1.0f);
    if (self->canopyNode != NULL) {
        computeEnvMapUvs(*self->canopyNode, RS64_MESH_MTX(self->model), eye);
    }
    if (self->chromeNodeA != NULL) {
        if (gMenuOverlayActive != 0) {
            v.x = eye[0] - RS64_MESH_MTX(self->model)[9];
            v.y = eye[1] - RS64_MESH_MTX(self->model)[10];
            v.z = eye[2] - RS64_MESH_MTX(self->model)[11];
            v.x = RS64_MESH_MTX(self->model)[9] + v.x * 0.7f;
            v.y = RS64_MESH_MTX(self->model)[10] + v.y * 0.7f;
            v.z = RS64_MESH_MTX(self->model)[11] + v.z * 0.7f;
        } else {
            v = *(struct Struct3f *)eye;
        }
        computeEnvMapUvs(*self->chromeNodeA, RS64_MESH_MTX(self->model), (f32 *)&v);
        if (self->chromeNodeB != NULL) {
            computeEnvMapUvs(*self->chromeNodeB, RS64_MESH_MTX(self->model), (f32 *)&v);
        }
    }
    if (gFrameCounter & 1) {
        if (self->engineNodes[0] != NULL) {
            src = self->engineRestPositions[0];
            modulus = frames;
            p = src;
            value = src->z;
            dst = (struct ListSpacingEntry *)(*self->engineNodes[0])->positions;
            do {
                p++;
                dst->z = value - (s16)rand() % modulus;
                value = p->z;
                dst++;
            } while (p->z - src->z < 0x10);
        }
    } else {
        if (self->engineNodes[1] != NULL) {
            src = self->engineRestPositions[1];
            modulus = frames;
            p = src;
            value = src->z;
            dst = (struct ListSpacingEntry *)(*self->engineNodes[1])->positions;
            do {
                p++;
                dst->z = value - (s16)rand() % modulus;
                value = p->z;
                dst++;
            } while (p->z - src->z < 0x10);
        }
    }
}



#include "fp_asm_helpers.h"

s32 attachedMeshOverlayNpcHandler(struct NpcContext *self, u16 message, void *payload) {
    f32 eye[3];
    f32 len;
    u8 *vel;
    u8 *model;
    u16 *state;
    s32 i;

    state = (u16 *)self->ctx;
    switch (message) {
    case 1:
        *state = *(u16 *)payload;
        model = (u8 *)getNpcContextByIndex(*state)->mesh;
        if (model == NULL) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        setupCraftEnvMapAndEngineNodes(model, (struct AnimTexState *)state, *state);
        ((struct MeshInstance *)model)->lodDistances = (void *)D_main_8009EBD0;
        linkNpcIntoChain(gNpcCategoryHeads[0x1A], self);
        return 1;
    case 2:
        for (i = 0; i < 2; i++) {
            rs_free(((struct AnimTexState *)state)->engineRestPositions[i]);
        }
        return 1;
    case 4:
        model = (u8 *)getNpcContextByIndex(*state)->mesh;
        if (model != NULL) {
            vel = getNpcFrame(*state);
            len = sqrtfAsm(*(f32 *)(vel + 0x24) * *(f32 *)(vel + 0x24) + *(f32 *)(vel + 0x28) * *(f32 *)(vel + 0x28) +
                           *(f32 *)(vel + 0x2C) * *(f32 *)(vel + 0x2C));
            eye[0] = *(f32 *)((u8 *)gSceneViewSlots[0].camera + 0x4C);
            eye[1] = *(f32 *)((u8 *)gSceneViewSlots[0].camera + 0x50);
            eye[2] = *(f32 *)((u8 *)gSceneViewSlots[0].camera + 0x54);
            updateCraftEnvMapAndEngineFlicker((struct AnimTexState *)state, eye, len);
        }
        return 1;
    }
    return 1;
}


u16 load_full_header_image(char *name) {
    struct material_entry mat;
    u32 size;
    struct full_image_header *image;
    s32 handle;

    size = get_asset_size_extra(gDataManifestSlot, name);
    image = rs_malloc(size, 0);
    handle = findAssetAcrossSegments(gMainLoopWorkerId, 0, gDataManifestSlot, name, 0);
    setupAssetDma(gMainLoopWorkerId, 0, (void *)handle, 0, size, image);
    teardownAssetDma(gMainLoopWorkerId, (void *)handle);
    image = rs64_image_single_replace(image);
    mat.material_type = 1;
    mat.zero = 0;
    mat.alwaysa = 1;
    mat.misc_float = 0.2f;
    mat.one = 1.0f;
    image->ent.flags_type |= 0x300;
    gEnvMapTextureId = registerHmtTextureInTable(&mat, &image->ent, 1);
    rs_free(image);
    return gEnvMapTextureId;
}

void *allocAndSetupModelInstance(void *model) {
    void *inst = rs_malloc(sizeof(struct AnimTexState), 0);

    if (inst != NULL) {
        setupCraftEnvMapAndEngineNodes(model, (struct AnimTexState *)inst, 0xFFFF);
    }
    return inst;
}

void jitterEngineNodeDepths(struct ListSpacingEntry *entries, struct ListSpacingEntry *src, u16 range) {
    u16 value = src->z;
    s32 modulus = range; /* matching: copy order sets the order of the register saves */
    struct ListSpacingEntry *p = src;
    struct ListSpacingEntry *dst = entries;

    do {
        p++;
        dst->z = value - (s16)rand() % modulus;
        value = p->z;
        dst++;
    } while (p->z - src->z < 0x10);
}

struct UnkListEntryOwner {
    u8 pad00[offsetof(struct AnimTexState, engineRestPositions)];
    void *engineRestPositions[2]; /* 0x1C: as in struct AnimTexState */
};

void rs_free(void *);

void freeListEntryPointers(struct UnkListEntryOwner *owner) {
    s32 i;

    for (i = 0; i < 2; i++) {
        rs_free(owner->engineRestPositions[i]);
    }
}

INCLUDE_ASM("asm/nonmatchings/main/resource_tracking", fake_func_80054648);
