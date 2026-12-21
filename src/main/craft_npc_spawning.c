// Craft shadows and destructible structures. allocateCraftShadow builds a CraftShadow: a 3x3 grid of
// shadow quads textured from "pl_crafts/shadows_TM" (loadCraftShadowTextures, gCraftShadowTextureIds);
// updateCraftShadow places it on the terrain under a craft's BankingBasis, shifted along the light, and fades it
// when terrain hides it from the camera. staticShadowNpcHandler and fadingShadowNpcHandler are standalone shadow NPCs.
// updateDestructionDebrisNpc is the handler of a destructible dat structure (DebrisState / DebrisParams): hits,
// health per difficulty, debris and swap to a wrecked model (attachDebrisModelVariant). Also small gPlayers getters.
#include "rs64_native.h"
#include "common.h"
#include "PR/ultratypes.h"

u16 gShadowOcclusionTestCount;
u32 gShadowOcclusionTestFrame;
u16 gCraftShadowTextureIds[14];

#include "main/192E0.h"

#include "player.h"

#include "main/craft_npc_spawning.h"
#include "main/npc_slots.h"
#include "main/main_heap.h"
#include "main/texture_loader.h"
#include "main/asset_subchunk_loading.h"
#include "main/lookup_tables_asset_load.h"
#include "textures.h"
#include "main/asset_dma_manifest.h"
#include "main/level_config.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "main/dat_file_loading.h"
#include "main/math_vec_trig.h"
#include "main/random_numbers.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "hob.h"
u8 isSphereInViewFrustumN64(void *camera, void *mat, void *center, f32 radius, f32 *outDepth);
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/matrix_frame_math.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "common_variables.h"
#include "game_settings.h"
#include "levels.h"
#include "main/object_collision.h"


// Interim BSS externs

#include "npc_common.h"

struct SplineWalkerState {
    f32 pos[3];      /* 0x00 */
    struct CraftShadow *ctx;  /* 0x0C */
};

/* Spawn args (message 1). Message 4 reuses the same bytes as a struct NpcRenderMsg: ctx at 0, path list at 8. */
struct SplineWalkerArgs {
    void *basis;
    union {
        f32 f;
        void *p;
    } halfWidth, halfLength;
    u16 shadowType;
};

extern f32 D_main_8003C9A0;

struct CraftNode;
struct BankingBasis;

struct StubMarkerState {
    f32 pos[3];      /* 0x00 */
    struct CraftShadow *ctx;  /* 0x0C */
    f32 timer;                /* 0x10 */
};

union F32OrPtr {
    f32 f;
    void *p;
};

struct StubMarkerArgs {
    union F32OrPtr posX;
    union F32OrPtr posZ;
    union F32OrPtr halfWidth;
    union F32OrPtr halfLength;
    u16 shadowType;
};

struct CurvePathParams {
    f32 v[12];
};


u32 craftShadowQuadTemplate[40] = {
    0x0000000E, 0x0A0C9005, 0x00000000, 0x00000003,
    0x00040001, 0x00000000, 0x00000800, 0x10000800,
    0x10000000, 0x00000000, 0x0000000E, 0x0A0C9005,
    0x00000000, 0x00010004, 0x00050002, 0x10000000,
    0x10000800, 0x00000800, 0x00000000, 0x00000000,
    0x0000000E, 0x0A0C9005, 0x00000000, 0x00030006,
    0x00070004, 0x00000800, 0x00001000, 0x10001000,
    0x10000800, 0x00000000, 0x0000000E, 0x0A0C9005,
    0x00000000, 0x00040007, 0x00080005, 0x10000800,
    0x10001000, 0x00001000, 0x00000800, 0x00000000,
};


/* The level dat item a destructible structure is placed from (spawned by main/dat_npc_setup.c). */
struct DebrisParams {
    u16 unk00;
    u8 pad02[4];
    u16 unk06;                     /* 0x06: set to 0xFFFF on teardown */
    u8 pad08[8];
    f32 pos[3];                    /* 0x10 */
    f32 rot[3];                    /* 0x1C */
    f32 scale[3];                  /* 0x28 */
    u8 pad34[0x5C - 0x34];
    u32 name;
    u8 pad60[0x6C - 0x60];
    union {
        s32 health[4];             /* 0x6C: per difficulty */
        struct {
            s32 pad;
            struct ObjectiveCallArgs args; /* 0x70: objective on destruction */
        } objective;
    } u6C;
    s32 detailLevel;                     /* 0x88: detail level */
    s32 wantsFourthSlot; /* 0x8C: wants a fourth slot */
    s32 variant;                   /* 0x90 */
    f32 scaleOverride[3];          /* 0x94 */
    s32 ignoresPlayer0;                     /* 0xA0: only damaged by others than player 0 */
    s32 noSecondSlot; /* 0xA4: no second slot */
};

struct DebrisVec3 {
    f32 v[3];
};

/* Context of updateDestructionDebrisNpc (self->ctx). */
struct DebrisState {
    Mat4x3 frame;                          /* 0x00: rows position, forward, up, velocity */
    struct MeshInstance *mesh; /* 0x30 */
    struct DebrisParams *params;           /* 0x34 */
    f32 radius;                            /* 0x38 */
    u16 slot3C;                            /* 0x3C */
    u16 slot3E;                            /* 0x3E */
    u16 slot40;                            /* 0x40 */
    u16 slot42;                            /* 0x42 */
    u8 outOfRange;                         /* 0x44 */
    u8 destroyed;                          /* 0x45 */
    u8 visible;                            /* 0x46 */
    struct GlowNode glows;                    /* 0x48 */
};

/* The projectile of message 5. */
struct DebrisProjectile {
    struct DebrisVec3 pos; /* 0x00 */
    u8 padC[0x20 - 0xC];
    f32 power;             /* 0x20 */
};

/* Message 5 (hit). */
struct DebrisHitMsg {
    u16 slot;                     /* 0x00: projectile NPC slot */
    u16 owner;                    /* 0x02 */
    u16 kind;                     /* 0x04 */
    u16 damage;                   /* 0x06 */
    struct DebrisProjectile *proj; /* 0x08 */
};

/* Message 9. */
struct DebrisSetMsg {
    s32 level;  /* 0x00: detail level for sub-kind 8 */
    u8 pad4[0x14];
    u8 kind;    /* 0x18 */
};

/* Message 11. */
struct DebrisInfoMsg {
    u16 unk0;
    u16 type;   /* 0x02 */
    s32 health; /* 0x04 */
};


extern u8 D_main_bss_80138058[];

#define ABS(x) ((x) < 0 ? -(x) : (x))

struct CraftNode {
    struct CraftNode *next;  /* 0x00 */
    struct CraftNode **prev; /* 0x04 */
};

struct CurvedPathRefA {
    u8 pad0[0x10];
    f32 lightDirX;
    u8 pad14[4];
    f32 lightDirZ;
};

struct CurvedPathRefB {
    u8 pad0[0x4C];
    f32 pos[3]; /* 0x4C */
};



void loadCraftShadowTextures(s32 idx) {
    struct material_entry mat;
    struct full_image_header *hdr;
    struct texture_entry *tex;
    u8 *asset;
    s32 i;

    if (gCraftShadowTextureIds[idx] == 0xFFFF) {
        {
            extern s32 gDataManifestSlot;
            s32 get_asset_size_extra(s32, char *);
            u32 rs64_size = get_asset_size_extra(gDataManifestSlot, "pl_crafts/shadows_TM");
            asset = rs64_image_file_replace(load_asset("pl_crafts/shadows_TM"), rs64_size, &rs64_size);
        }
        while (1) {
            hdr = (struct full_image_header *)asset;
            for (i = 0; i < idx; i++) {
                hdr = (struct full_image_header *)(((uintptr_t)hdr + hdr->image_size + 7) & ~(uintptr_t)3);
            }
            tex = &hdr->ent;
            hdr->ent.flags_type |= 0x2000;
            mat.material_type = 1;
            mat.material_name[0] = 0;
            gCraftShadowTextureIds[idx] = registerHmtTextureInTable(&mat, tex, 1);
            if (gCraftShadowTextureIds[9] == 0xFFFF) {
                idx = 9;
            } else if (gCraftShadowTextureIds[10] == 0xFFFF) {
                idx = 10;
            } else if (gCraftShadowTextureIds[11] == 0xFFFF) {
                idx = 11;
            } else if (gCraftShadowTextureIds[12] == 0xFFFF) {
                idx = 12;
            } else {
                break;
            }
        }
        rs_free(asset);
    }
}


void sampleCraftShadowGrid(f32 *pos, struct CraftShadow *ctx, struct BankingBasis *basis, f32 unusedA UNUSED, f32 unusedB UNUSED) {
    f32 side[3];
    f32 halfWidth;
    f32 halfLength;
    f32 (*grid)[3];

    halfWidth = ctx->halfWidth;
    halfLength = ctx->halfLength;
    grid = ctx->grid;
    if (basis->up[1] >= 0.0f) {
        side[0] = (basis->up[1] * basis->fwd[2] - basis->up[2] * basis->fwd[1]) * halfWidth;
        side[1] = (basis->up[2] * basis->fwd[0] - basis->up[0] * basis->fwd[2]) * halfWidth;
        side[2] = (basis->up[0] * basis->fwd[1] - basis->up[1] * basis->fwd[0]) * halfWidth;
    } else {
        side[0] = -(basis->up[1] * basis->fwd[2] - basis->up[2] * basis->fwd[1]) * halfWidth;
        side[1] = -(basis->up[2] * basis->fwd[0] - basis->up[0] * basis->fwd[2]) * halfWidth;
        side[2] = -(basis->up[0] * basis->fwd[1] - basis->up[1] * basis->fwd[0]) * halfWidth;
    }
    grid[0][0] = basis->fwd[0] * halfLength - side[0];
    grid[0][2] = basis->fwd[2] * halfLength - side[2];
    grid[2][0] = basis->fwd[0] * halfLength + side[0];
    grid[2][2] = basis->fwd[2] * halfLength + side[2];
    grid[6][0] = -basis->fwd[0] * halfLength - side[0];
    grid[6][2] = -basis->fwd[2] * halfLength - side[2];
    grid[8][0] = -basis->fwd[0] * halfLength + side[0];
    grid[8][2] = -basis->fwd[2] * halfLength + side[2];
    grid[0][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[0][0], pos[2] + grid[0][2], D_main_bss_80138058, NULL) - pos[1];
    grid[2][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[2][0], pos[2] + grid[2][2], D_main_bss_80138058, NULL) - pos[1];
    grid[6][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[6][0], pos[2] + grid[6][2], D_main_bss_80138058, NULL) - pos[1];
    grid[8][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[8][0], pos[2] + grid[8][2], D_main_bss_80138058, NULL) - pos[1];
    grid[1][0] = grid[0][0] + (grid[2][0] - grid[0][0]) * 0.5f;
    grid[1][2] = grid[0][2] + (grid[2][2] - grid[0][2]) * 0.5f;
    grid[3][0] = grid[0][0] + (grid[6][0] - grid[0][0]) * 0.5f;
    grid[3][2] = grid[0][2] + (grid[6][2] - grid[0][2]) * 0.5f;
    grid[4][0] = grid[0][0] + (grid[8][0] - grid[0][0]) * 0.5f;
    grid[4][2] = grid[0][2] + (grid[8][2] - grid[0][2]) * 0.5f;
    grid[5][0] = grid[8][0] + (grid[2][0] - grid[8][0]) * 0.5f;
    grid[5][2] = grid[8][2] + (grid[2][2] - grid[8][2]) * 0.5f;
    grid[7][0] = grid[8][0] + (grid[6][0] - grid[8][0]) * 0.5f;
    grid[7][2] = grid[8][2] + (grid[6][2] - grid[8][2]) * 0.5f;
    grid[1][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[1][0], pos[2] + grid[1][2], D_main_bss_80138058, NULL) - pos[1];
    grid[3][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[3][0], pos[2] + grid[3][2], D_main_bss_80138058, NULL) - pos[1];
    grid[4][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[4][0], pos[2] + grid[4][2], D_main_bss_80138058, NULL) - pos[1];
    grid[5][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[5][0], pos[2] + grid[5][2], D_main_bss_80138058, NULL) - pos[1];
    grid[7][1] = sampleTerrainHeightAtWorldXz(pos[0] + grid[7][0], pos[2] + grid[7][2], D_main_bss_80138058, NULL) - pos[1];
}

struct CraftShadow *allocateCraftShadow(f32 halfWidth, f32 halfLength, u16 shadowType) {
    struct CraftShadow *ctx;
    u16 *texIds;
    u16 tex;
    struct meshdef0 *zero;

    ctx = rs_malloc(sizeof(struct CraftShadow), 0);
    loadCraftShadowTextures(shadowType & 0xF);
    texIds = gCraftShadowTextureIds;
    tex = texIds[shadowType & 0xF];
    zero = ctx->node.prev_meshdef0_pointer = ctx->node.parent = ctx->node.firstChild = NULL;
    ctx->mesh.vertex_counts[0] = 9;
    ctx->mesh.facegroup_pointer = &ctx->faceGroup;
    ctx->node.next_meshdef0_pointer = zero;
    ctx->node.meshdef1_pointer = &ctx->mesh;
    ctx->node.two_floats[0] = 0;
    ctx->mesh.next_meshdef1_pointer = ctx->mesh.prev_meshdef1_pointer = NULL;
    ctx->mesh.sourceMesh = 0;
    ctx->mesh.flags = 0x02960001;
    ctx->mesh.vertex_counts[1] = ctx->mesh.unk10 = ctx->mesh.some_float = 0;
    ctx->mesh.vertex_pointers[0] = (struct vertex *)ctx->grid;
    ctx->mesh.vertex_pointers[1] = NULL;
    resetMeshFrameStamp(&ctx->mesh);
    ctx->faceGroup.next_facegroup = ctx->faceGroup.prev_facegroup = NULL;
    ctx->faceGroup.face_offset = (struct face *)ctx->quads;
    ctx->faceGroup.face_count = 4;
    zmemcpy(ctx->quads, craftShadowQuadTemplate, sizeof(ctx->quads));
    ctx->quads[0].tex = ctx->quads[1].tex = ctx->quads[2].tex = ctx->quads[3].tex = tex << 16;
    if (tex == texIds[5] || tex == texIds[12]) {
        ctx->quads[0].u1C = ctx->quads[0].u20 = ctx->quads[1].u14 = ctx->quads[1].u18 =
            ctx->quads[2].u1C = ctx->quads[2].u20 = ctx->quads[3].u14 = ctx->quads[3].u18 = 0x800;
        ctx->quads[1].u1C = ctx->quads[1].u20 = ctx->quads[3].u1C = ctx->quads[3].u20 = 0x1000;
    }
    ctx->halfWidth = halfWidth;
    ctx->halfLength = halfLength;
    ctx->occlusionTestDelay = 0;
    ctx->fadeAlpha = 0xFF;
    ctx->sideOffset = ctx->forwardOffset = 0.0f;
    ctx->fadeHeight = 2.0f;
    ctx->alphaScale = 1.0f;
    ctx->lightShift = 0.5f;
    return ctx;
}

void updateCraftShadow(struct CraftNode **drawList, void *view, struct BankingBasis *basis, struct CraftShadow *ctx) {
    f32 pos[3];
    f32 toCamera[3];
    f32 t;
    u8 alpha;
    u32 i;
    struct facegroup *list;
    struct CraftShadowQuad *q;
    struct CraftNode *next;

    if (basis != NULL) {
        pos[0] = basis->pos[0] + basis->fwd[0] * ctx->forwardOffset + (basis->up[1] * basis->fwd[2] - basis->up[2] * basis->fwd[1]) * ctx->sideOffset;
        pos[2] = basis->pos[2] + basis->fwd[2] * ctx->forwardOffset + (basis->up[0] * basis->fwd[1] - basis->up[1] * basis->fwd[0]) * ctx->sideOffset;
        pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, NULL);
        t = (pos[1] - basis->pos[1]) * ctx->lightShift;
        pos[0] += ((struct CurvedPathRefA *)gLevelTerrain.lights[0])->lightDirX * t;
        pos[2] += ((struct CurvedPathRefA *)gLevelTerrain.lights[0])->lightDirZ * t;
        pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, NULL);
    } else {
        pos[0] = ctx->node.mtx[3][0];
        pos[1] = ctx->node.mtx[3][1];
        pos[2] = ctx->node.mtx[3][2];
    }
    if (drawList != NULL && !isSphereInViewFrustumN64(view, 0, pos, 1.0f, NULL)) {
        return;
    }
    if (--ctx->occlusionTestDelay <= 0) {
        if (gShadowOcclusionTestFrame != gFrameCounter) {
            gShadowOcclusionTestFrame = gFrameCounter;
            gShadowOcclusionTestCount = 0;
        }
        if (gShadowOcclusionTestCount < 3) {
            toCamera[0] = ((struct CurvedPathRefB *)gSceneViewSlots[0].camera)->pos[0] - pos[0];
            toCamera[1] = ((struct CurvedPathRefB *)gSceneViewSlots[0].camera)->pos[1] - pos[1];
            toCamera[2] = ((struct CurvedPathRefB *)gSceneViewSlots[0].camera)->pos[2] - pos[2];
            gShadowOcclusionTestCount++;
            if (raycastTerrain(pos, toCamera, D_main_bss_80138058, NULL)) {
                ctx->fadeAlpha = -ABS(ctx->fadeAlpha);
            } else if (ctx->fadeAlpha <= 0) {
                if (ctx->fadeAlpha != 0) {
                    ctx->fadeAlpha = -ctx->fadeAlpha;
                } else {
                    ctx->fadeAlpha = 1;
                }
            }
            ctx->occlusionTestDelay = (rand() & 7) + 4;
        } else {
            ctx->occlusionTestDelay = rand() & 7;
        }
    }
    if (ctx->fadeAlpha == 0) {
        return;
    }
    if (ctx->fadeAlpha < 0) {
        ctx->fadeAlpha += 0x20;
        if (ctx->fadeAlpha >= 0) {
            ctx->fadeAlpha = 0;
        }
    } else {
        ctx->fadeAlpha += 0x20;
        if (ctx->fadeAlpha >= 0x100) {
            ctx->fadeAlpha = 0xFF;
        }
    }
    if (basis == NULL) {
        alpha = (u32)(ctx->alphaScale * ABS(ctx->fadeAlpha));
        list = &ctx->faceGroup;
        q = (struct CraftShadowQuad *)list->face_offset;
        for (i = 0; i < list->face_count; i++) {
            q->alpha = alpha;
            q++;
        }
    } else {
        t = 1.0f - (pos[1] - basis->pos[1]) / ctx->fadeHeight;
        if (t < 0.0f) {
            return;
        }
        if (1.0f < t) {
            t = 1.0f;
        }
        t *= ctx->alphaScale;
        alpha = (u32)(t * ABS(ctx->fadeAlpha));
        list = &ctx->faceGroup;
        q = (struct CraftShadowQuad *)list->face_offset;
        for (i = 0; i < list->face_count; i++) {
            q->alpha = alpha;
            q++;
        }
        sampleCraftShadowGrid(pos, ctx, basis, 0.5f, 0.5f);
        buildTranslationMat34(ctx->node.mtx, pos[0], pos[1], pos[2]);
    }
    if (drawList != NULL) {
        next = *drawList;
        ((struct CraftNode *)&ctx->node)->next = next;
        if (next != NULL) {
            next->prev = &((struct CraftNode *)&ctx->node)->next;
        }
        *drawList = (struct CraftNode *)&ctx->node;
        ((struct CraftNode *)&ctx->node)->prev = NULL;
    }
}

s32 staticShadowNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct SplineWalkerState *state = (struct SplineWalkerState *)self->ctx;
    struct SplineWalkerArgs *args = arg;
    struct CraftShadow *ctx;

    switch (msg) {
        case 1:
            ctx = allocateCraftShadow(args->halfWidth.f, args->halfLength.f, args->shadowType);
            state->ctx = ctx;
            if (ctx == NULL) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            ctx->lightShift = 0.0f;
            ctx->fadeHeight = 100.0f;
            updateCraftShadow(NULL, NULL, args->basis, ctx);
            ctx->mesh.flags = (ctx->mesh.flags & ~0x0E000000) | 0x08000000;
            state->pos[0] = ctx->node.mtx[3][0];
            state->pos[1] = ctx->node.mtx[3][1];
            state->pos[2] = ctx->node.mtx[3][2];
            /* Read as an aggregate member, as in the original: the target keeps this load below the pos stores
               (gcc's MEM_IN_STRUCT rule). */
            linkNpcIntoChain(((struct { u16 v; } *)&gNpcCategoryHeads[0x1A])->v, self);
            return 1;
        case 2:
            rs_free(state->ctx);
            return 1;
        case 4:
            if (!isNpcWithinActiveReferenceRange((f32 *)state)) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            updateCraftShadow(args->halfLength.p, args->basis, NULL, state->ctx);
            break;
    }
    return 1;
}

s32 fadingShadowNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct StubMarkerState *state = (struct StubMarkerState *)self->ctx;
    struct StubMarkerArgs *args = arg;
    struct CraftShadow *ctx;
    struct CurvePathParams params;
    f32 t;

    switch (msg) {
        case 1:
            state->timer = 1.0f;
            ctx = allocateCraftShadow(args->halfWidth.f, args->halfLength.f, args->shadowType);
            state->ctx = ctx;
            if (ctx == NULL) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            ctx->alphaScale = state->timer;
            ctx->lightShift = 0.0f;
            ctx->fadeHeight = 100.0f;
            params.v[0] = args->posX.f;
            params.v[1] = 0.0f;
            params.v[2] = args->posZ.f;
            params.v[3] = 0.0f;
            params.v[4] = 0.0f;
            params.v[5] = 1.0f;
            params.v[6] = 0.0f;
            params.v[7] = 1.0f;
            params.v[8] = 0.0f;
            updateCraftShadow(NULL, NULL, (struct BankingBasis *)&params, ctx);
            ctx->mesh.flags = (ctx->mesh.flags & ~0x0E000000) | 0x08000000;
            state->pos[0] = ctx->node.mtx[3][0];
            state->pos[1] = ctx->node.mtx[3][1];
            state->pos[2] = ctx->node.mtx[3][2];
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            rs_free(state->ctx);
            return 1;
        case 3:
            t = state->timer - args->posX.f * 0.5f;
            state->timer = t;
            if (t <= 0.0f) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            state->ctx->alphaScale = t;
            break;
        case 4:
            updateCraftShadow(args->halfWidth.p, args->posX.p, NULL, state->ctx);
            break;
    }
    return 1;
}

void resetCraftShadowTextureIds(void) {
    s32 i;
    u16 v = 0xFFFF;

    for (i = 13; i >= 0; i--) {
        gCraftShadowTextureIds[i] = v;
    }
}

struct UnkSplineWalkerTemplate {
    void *basis;
    f32 halfWidth;
    f32 halfLength;
    s16 shadowType;
};


void spawnStaticShadowNpc(void *basis, f32 halfWidth, f32 halfLength, s16 shadowType) {
    struct UnkSplineWalkerTemplate tmpl;

    tmpl.basis = basis;
    tmpl.halfWidth = halfWidth;
    tmpl.halfLength = halfLength;
    tmpl.shadowType = shadowType;
    spawnNpcOfType(staticShadowNpcHandler, &tmpl, 1, 10);
}

struct UnkStubMarkerTemplate {
    f32 x;
    f32 z;
    f32 halfWidth;
    f32 halfLength;
    s16 shadowType;
    u8 pad12[6];
};


u16 spawnFadingShadowNpc(f32 x, f32 z, f32 halfWidth, f32 halfLength, s16 shadowType) {
    struct UnkStubMarkerTemplate tmpl;

    tmpl.x = x;
    tmpl.z = z;
    tmpl.halfWidth = halfWidth;
    tmpl.halfLength = halfLength;
    tmpl.shadowType = shadowType;
    return spawnNpcOfType(fadingShadowNpcHandler, &tmpl, 1, 10);
}


u32 load_naboo_starfighter(u32 key) {
    u32 size;
    u8 *buf;
    s32 handle;
    u32 ret;

    size = get_asset_size_extra(gDataManifestSlot, "pl_crafts/koelsch_HMT");
    buf = rs_malloc(size, 0);
    handle = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, "pl_crafts/koelsch_HMT", 0);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *)handle, 0, size, buf);
    teardownAssetDma(gMainLoopWorkerId, (void *)handle);
    decrypt_ns_hmt(buf, size, key);
    ret = rs64_hmt_naboo_check(buf, size) ? key : 0;
    rs_free(buf);
    return ret;
}

f32 *getPlayerPosition(s32 playerIdx) {
    return gPlayers[playerIdx].inner.frame.v.pos;
}

f32 *getPlayerCraftPosition(s32 playerIdx) {
    return gPlayers[playerIdx].inner.frame.v.pos;
}

enum PlayerCraft getPlayerVehicleId(s32 playerId) {
    return gPlayers[playerId].inner.vehicleId;
}

u16 *getPlayerRecordTargetBuffer(s32 playerIdx) {
    return gPlayers[playerIdx].inner.triggerZoneList;
}

u16 getPlayerNpcSlot(s32 playerIdx) {
    return gPlayers[playerIdx].npcSlot;
}

/* The ten bytes that follow the "pl_crafts/koelsch_HMT" literal (0x16 bytes) in the target's .rodata, up to the
   next string. They are not zero, so they are not alignment padding; they are kept as data (a halfword at the
   string's end, then two words) so the strings after them stay at their offsets. */
const u16 rodata_junk_koelsch_HMT_0 = 0x8005;
const u32 rodata_junk_koelsch_HMT_1[] = { 0x45010004, 0x00000000 };

u8 attachDebrisModelVariant(struct NpcContext *self, struct DebrisState *state) {
    f32 scale;
    char *name;
    f32 sx, sy, sz;
    struct MeshInstance *mesh;
    f32 (*mtx)[3];

    scale = state->mesh->object_entry->afloat;
    releaseMeshInstance(state->mesh);
    switch (state->params->variant) {
        default:
            name = (char *)(uintptr_t)state->params->name;
            break;
        case 1:
            name = "bld_a_dst";
            break;
        case 2:
            name = "bld_b_dst";
            break;
        case 3:
            name = "bld_c_dst";
            break;
        case 4:
            name = "fueltnk_dst";
            break;
        case 5:
            state->mesh = NULL;
            return 0;
    }
    self->mesh = 0;
    mesh = instantiateHobObjectByName(name);
    state->mesh = mesh;
    mtx = mesh->meshdef0[0].mtx;
    if (state->params->scaleOverride[0] != 0.0f) {
        sx = state->params->scaleOverride[0] * 0.25f;
    } else {
        sx = state->params->scale[0] * scale;
    }
    if (state->params->scaleOverride[1] != 0.0f) {
        sy = state->params->scaleOverride[1] * 0.25f;
    } else {
        sy = state->params->scale[1] * scale;
    }
    if (state->params->scaleOverride[2] != 0.0f) {
        sz = state->params->scaleOverride[2] * 0.25f;
    } else {
        sz = state->params->scale[2] * scale;
    }
    buildScaleMat34(mtx, sx, sy, sz);
    rotateMat34X(state->mesh->meshdef0[0].mtx, state->params->rot[0]);
    rotateMat34Y(state->mesh->meshdef0[0].mtx, state->params->rot[1]);
    rotateMat34Z(state->mesh->meshdef0[0].mtx, state->params->rot[2]);
    translateMat34(state->mesh->meshdef0[0].mtx, state->frame[0][0], state->frame[0][1], state->frame[0][2]);
    linkNpcIntoChain(gNpcCategoryHeads[10], self);
    return 1;
}
#include "fp_asm_helpers.h"

extern s32 gMissionDifficulty;
extern u32 gMissionMode;
s32 getCutsceneDestroyedModel(char *, char *, s32, u8);

/* The message argument of updateDestructionDebrisNpc. */
union DestructionDebrisMsg {
    struct DebrisParams tmpl;  /* 1: spawn */
    f32 dt;                    /* 3: tick */
    void *render;              /* 4: draw */
    struct DebrisHitMsg hit;   /* 5: hit */
    struct DebrisSetMsg set;   /* 9: set */
    struct DebrisInfoMsg info; /* 11: report type and health */
};

s32 updateDestructionDebrisNpc(struct NpcContext *self, u16 msg, void *payload) {
    union DestructionDebrisMsg *arg = payload;
    struct DebrisState *ctx;
    struct DebrisVec3 hitpos;
    struct DebrisVec3 spawnPos;
    struct DebrisVec3 dir;
    struct DebrisVec3 pos;
    Mat4x3 frameCopy;
    s32 i;

    ctx = self->ctx;
    switch (msg) {
    case 1:
        {
            f32 maxScale;
            u8 alreadyDestroyed;

            self->frame = ctx;
            ctx->params = &arg->tmpl;
            ctx->frame[0][0] = arg->tmpl.pos[0];
            ctx->frame[0][1] = arg->tmpl.pos[1];
            ctx->frame[0][2] = arg->tmpl.pos[2];
            setFrameFromEulerAngles(ctx->frame, arg->tmpl.rot[0], arg->tmpl.rot[1], arg->tmpl.rot[2]);
            ctx->outOfRange = 0;
            ctx->destroyed = 0;
            ctx->frame[3][0] = ctx->frame[3][1] = ctx->frame[3][2] = 0.0f;
            ctx->mesh = instantiateHobObjectByName((char *)(uintptr_t)arg->tmpl.name);
            if (ctx->params->scale[1] > ctx->params->scale[0]) {
                if (ctx->params->scale[2] < ctx->params->scale[1]) {
                    ctx->mesh->flags |= 0x400;
                    maxScale = ctx->params->scale[1];
                } else {
                    ctx->mesh->flags |= 0x800;
                    maxScale = ctx->params->scale[2];
                }
            } else if (ctx->params->scale[0] < ctx->params->scale[2]) {
                ctx->mesh->flags |= 0x800;
                maxScale = ctx->params->scale[2];
            } else {
                maxScale = ctx->params->scale[0];
            }
            ctx->radius = ctx->mesh->object_entry->afloat_list[2] * maxScale;
            if (gCinematicActive != 0) {
                alreadyDestroyed = getCutsceneDestroyedModel((char *)(uintptr_t)arg->tmpl.name, NULL, (s32)arg->tmpl.pos, ctx->params->variant);
            } else {
                alreadyDestroyed = *(gMissionDifficulty + ctx->params->u6C.health) <= 0;
            }
            if (alreadyDestroyed == 0) {
                buildMat34FromFrameScaled3(ctx->mesh->meshdef0[0].mtx, ctx->frame, arg->tmpl.scale);
                ctx->slot40 = linkNpcIntoChain(gNpcCategoryHeads[arg->tmpl.detailLevel == 1 ? 6 : 8], self);
                if (arg->tmpl.noSecondSlot == 0) {
                    ctx->slot3E = linkNpcIntoChain(
                        gNpcCategoryHeads[arg->tmpl.detailLevel == 1 ? 0x13 : arg->tmpl.detailLevel == 0 ? 0x14 : 0x15], self);
                } else {
                    ctx->slot3E = 0xFFFF;
                    self->flags |= 0x100;
                }
                if (arg->tmpl.wantsFourthSlot != 0) {
                    ctx->slot42 = linkNpcIntoChain(gNpcCategoryHeads[arg->tmpl.detailLevel == 1 ? 0xD : 0xC], self);
                } else {
                    ctx->slot42 = 0xFFFF;
                }
                ctx->slot3C = linkNpcIntoChain(gNpcCategoryHeads[0xE], self);
                self->mesh = (u32)ctx->mesh;
                ctx->mesh->flags |= 0x20;
            } else {
                attachDebrisModelVariant(self, ctx);
            }
            createMeshGlows(&ctx->glows, (void *)ctx->mesh);
            ctx->visible = 1;
        }
        break;
    case 2:
        ctx->params->unk06 = 0xFFFF;
        if (ctx->destroyed == 0) {
            insertDatItemIntoGrid(ctx->params, ctx->params->pos);
        }
        releaseMeshGlows(&ctx->glows, ctx->mesh);
        if (ctx->mesh != NULL) {
            releaseMeshInstance(ctx->mesh);
        }
        return 1;
    case 3:
        if (isNpcWithinActiveReferenceRange(ctx->frame[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->visible != 0 && ctx->glows.glowType != 0xFF) {
            advanceMeshGlowBlink(&ctx->glows, ctx->mesh, arg->dt);
        }
        return 1;
    case 4:
        ctx->visible = submitMeshInstanceIfVisible(arg->render, ctx->mesh, ctx->frame[0], ctx->radius);
        if (ctx->visible != 0 && ctx->glows.glowType != 0xFF) {
            queueMeshGlowsForDraw(&ctx->glows, (void *)ctx->mesh, (void *)arg);
        }
        return 1;
    case 5:
        {
            struct DebrisHitMsg *hit = &arg->hit;
            s32 *health = ctx->params->u6C.health;

            if (*(gMissionDifficulty + health) > 0) {
                if (ctx->params->ignoresPlayer0 == 0 || hit->owner != getPlayerNpcSlot(0)) {
                    *(gMissionDifficulty + health) -= hit->damage;
                }
                if (hit->proj != NULL) {
                    struct DebrisProjectile *proj = hit->proj;
                    u8 spawned = 0;

                    if (gCinematicActive == 0 && gMissionMode == 0) {
                        vec3ExtrapolateFirstOrder(proj->pos.v, 0, hitpos.v, 0.2f);
                    } else {
                        hitpos = proj->pos;
                    }
                    switch (hit->kind) {
                    case 12:
                        spawnRandomParticleWithParent(hitpos.v, 0xFFFF, 0.4f, 0);
                        break;
                    case 10:
                    case 11:
                    case 13:
                    case 14:
                        spawnExplosionSprite(hitpos.v, 0.6f);
                        spawned = 1;
                        break;
                    default:
                        spawnExplosionSprite(hitpos.v, 0.2f);
                        spawned = 1;
                        spawnCameraConeSparkBurst(hitpos.v, 0.05f, 0.2f);
                    case 8:
                    case 9:
                        break;
                    }
                    if (spawned != 0 && (s16)((s16)rand() % 100) < 5) {
                        f32 a;
                        f32 b;

                        buildRandomCameraFacingOrientation(NULL, dir.v, 0.0f, 0x14, 5, 1);
                        scaleVec3ByRandomRange(dir.v, -0.7f, -1.5f);
                        a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f);
                        a += 12.0f;
                        b = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.0078125f);
                        b += 0.6f;
                        spawnDebris1Npc(hitpos.v, dir.v, a, b,
                                        fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
                    }
                }
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame[3], 24.0f, 0.8f, 0, 0xC, 0x7F, 0x50);
                if (*(gMissionDifficulty + health) <= 0) {
                    f32 meshRadius;
                    f32 power;
                    f32 clampedPower;
                    f32 halfPower;
                    f32 burstSize;
                    f32 k;
                    s32 debrisCount;

                    meshRadius = sqrtfAsm(ctx->mesh->object_entry->afloat_list[3]);
                    transformMeshPartIntoWorld(ctx->mesh, pos.v);
                    spawnExplosionSprite(pos.v, meshRadius);
                    power = 1.0f;
                    if (hit->proj != NULL) {
                        power = hit->proj->power;
                    }
                    if (power > 3.0f) {
                        zmemcpy(frameCopy, ctx->frame, sizeof(Mat4x3));
                        getNpcModelExtentAndCenter(self->slot, frameCopy[3], NULL);
                        spawnShockwaveAtFrame(2, frameCopy, 0, 0.8f, 1.0f, 0.4f);
                    }
                    if (power > 6.0f) {
                        power = 6.0f;
                    }
                    clampedPower = power > 3.0f ? 3.0f : power < 1.0f ? 1.0f : power;
                    halfPower = power * 0.5f;
                    if (power < 1.0f) {
                        power = 1.0f;
                    }
                    /* needed to match: the do-while (0) loop notes raise the register priority of debrisCount and of the
                       loop'maxScale hoisted 64.0f above clampedPower (the weight of a reference grows with loop depth) */
                    do {
                        debrisCount = (s16)((s16)rand() % 3) + 4;
                        debrisCount *= power;
                        if ((gCurrentLevel == 3 || gCurrentLevel == 6 || gCurrentLevel == 9 || gCurrentLevel == 13) &&
                            gGameSettings.expansionPakPresent == 0 && debrisCount > 12) {
                            debrisCount = 12;
                        }
                        for (i = 0; i < debrisCount; i++) {
                            f32 a;
                            f32 b;

                            randomDirectionInCone(spawnPos.v, dir.v, ctx->radius * 0.5f, 0x3C, 0, 0);
                            spawnPos.v[0] += ctx->frame[0][0];
                            spawnPos.v[1] += ctx->frame[0][1];
                            spawnPos.v[2] += ctx->frame[0][2];
                            scaleVec3ByRandomRange(dir.v, 2.0f, 3.5f);
                            a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f);
                            a += 12.0f;
                            b = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.0078125f) * clampedPower + clampedPower;
                            spawnDebris1Npc(spawnPos.v, dir.v, a, b,
                                            (fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f) * halfPower);
                        }
                    } while (0);
                    burstSize = halfPower * 2.5f;
                    if (burstSize < 1.0f) {
                        burstSize = 1.0f;
                    }
                    if (burstSize > 3.0f) {
                        burstSize = 3.0f;
                    }
                    transformMeshPartIntoWorld(ctx->mesh, pos.v);
                    pos.v[1] = sampleTerrainHeightAtWorldXz(pos.v[0], pos.v[2], D_main_bss_80138058, NULL);
                    k = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f) + 1.5f;
                    spawnDestructionEffectBurst(pos.v, 0xFFFF, (gGameSettings.unlockAndSettingsFlags[1] & 1) ? burstSize / 1.5f : burstSize, clampedPower * 0.8f,
                                                clampedPower * 0.8f, k);
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame[3], 24.0f, 0.8f, 0, 0x22, 0x7F, 0x50);
                    unregisterAndFreeNpcSlot(ctx->slot3C, self);
                    unregisterAndFreeNpcSlot(ctx->slot40, self);
                    if (ctx->slot42 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot42, self);
                    }
                    if (ctx->slot3E != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot3E, self);
                    }
                    if (gCinematicActive == 0) {
                        struct DebrisParams *t = ctx->params;

                        datItemSetObjectiveBooleanCount(t->u6C.objective.args.v[2], t->u6C.objective.args.v[3],
                                                        t->u6C.objective.args.v[0], t->u6C.objective.args.v[1],
                                                        t->u6C.objective.args.v[4],
                                                        ctx->params->u6C.objective.args.v[5]);
                        tallyMidDetailObject(self);
                        setObjectFlagBit4((void *)self);
                    }
                    /* The header declares an s32 return; the target truncates it to u8. */
                    if (attachDebrisModelVariant(self, ctx) == 0) {
                        ctx->destroyed = 1;
                        if (hit->slot != 0xFFFF) {
                            destroyNpcSlotByIndex(hit->slot);
                        }
                        destroyNpcSlotByIndex(self->slot);
                        return 1;
                    }
                    releaseMeshGlows(&ctx->glows, ctx->mesh);
                }
            }
            if (hit->slot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->slot);
            }
        }
        return 1;
    case 9:
        {
            struct DebrisSetMsg *set = &arg->set;

            if (set->kind == 8 && *(gMissionDifficulty + ctx->params->u6C.health) > 0) {
                if (ctx->slot3E != 0xFFFF) {
                    unregisterAndFreeNpcSlot(ctx->slot3E, self);
                }
                if (ctx->params->noSecondSlot == 0) {
                    ctx->slot3E = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 0x17 : 0x16], self);
                }
                unregisterAndFreeNpcSlot(ctx->slot40, self);
                ctx->slot40 = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 7 : 9], self);
                if (ctx->slot42 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(ctx->slot42, self);
                    if (ctx->params->wantsFourthSlot != 0) {
                        ctx->slot42 = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 0xD : 0xC], self);
                    }
                }
                self->flags |= (3 - set->level) << 6;
            }
        }
        // original game bug, kept to match: no break, so every message 9 also runs the type query below and
        // overwrites bytes 2-7 of the sender'maxScale message (within its object; no sender reads them back).
    case 11:
        arg->info.type = 0x14;
        arg->info.health = *(gMissionDifficulty + ctx->params->u6C.health);
        return 1;
    }
    return 1;
}

/* Garbage words in the alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x3C01003F\n"
        ".word 0x01415824\n"
        ".section .text\n");
#endif

INCLUDE_ASM("asm/nonmatchings/main/craft_npc_spawning", fake_func_8006D8FC);
