// Small sprite effects spawned as NPCs (category 10): randomly scaled explosion flashes, ion explosions and smoke
// puffs. Each one is a ColorFxCtx (a sprite node with position, colour, size and animation frame) that the NPC
// message 4 links into the view's sprite bucket. Entry points: loadExplosionTextures (loads the explosion, ion and
// smoke frames and builds the per-level smoke colour ramps), spawnExplosionSprite,
// spawnRandomScaleColoredEffectFromCaller and spawnSmokePuff.
#include "rs64_native.h"
#include <stddef.h>
#include "common.h"
#include "PR/ultratypes.h"

u8 *gExplosionTextures;
u16 gExplosionHiTextures[20];
u16 gIonExplosionTextures[6];
u16 gSmokeExplosionTextures[2];
u16 gIonExplosion2Textures[8];

#include "game_settings.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"

#include "main/random_effect_npcs.h"
#include "main/npc_slots.h"
#include "levels.h"
#include "main/main_heap.h"
#include "main/lookup_tables_asset_load.h"
#include "main/math_vec_trig.h"
#include "main/asset_subchunk_loading.h"
#include "main/random_numbers.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"

#include "fp_asm_helpers.h"

typedef struct {
    f32 x, y, z;
} ColorFxVec3;

typedef struct ColorFxCtx {
    struct ColorFxCtx *next;
    struct ColorFxCtx *prev;
    s16 relX; /* position minus the view origin, in 1/256 units */
    s16 relY;
    s16 relZ;
    u8 padE[2];
    u16 flags;
    u16 textureId;
    u8 pad14[8];
    u32 f1C;
    f32 scaleX;
    f32 scaleY;
    u8 pad28[4];
    u8 r;
    u8 g;
    u8 b;
    u8 a;
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 frame; /* animation frame, 20 per second */
    f32 age;   /* seconds since spawn */
    f32 alpha;
    f32 size;
    f32 sizeRate; /* size change per second */
    u8 variant;   /* 0: ion explosion frames, 1: second ion explosion frames */
} ColorFxCtx;

typedef struct {
    f32 *pos;
    u8 *color;
    f32 scale;
    f32 finalScale;
    u8 variant;
} ColorFxParams;

typedef struct {
    void *view;
    void *pad4[5];
    f32 originX;
    f32 originY;
    f32 originZ;
    u8 pad24[0x24];
    struct {
        u8 pad[offsetof(struct meshdef1, facegroup_pointer)];
        ColorFxCtx *head;
    } *bucket;
} ColorFxUpdate;

typedef struct {
    f32 *pos;
    u8 pad4[4];
    f32 scale;
} ScaledEffectParams;

typedef struct {
    f32 *pos;
    f32 scale;
    u8 *color;
} MinimalEffectParams;


// Matching trick: reading the byte through a struct member makes gcc 2.8 treat the load as in-struct (MEM_IN_STRUCT),
// so it is not scheduled above the preceding u16 store through the NPC context.

s32 randomlyScaledEffectNpcHandler(struct NpcContext *npc, u16 cmd, void *arg) {
    ColorFxCtx *fx = (ColorFxCtx *)npc->ctx;

    switch (cmd) {
    case 1: {
        ScaledEffectParams *params = arg;
        f32 scale;

        fx->flags = 0x100;
        fx->flags |= rand() & 0x1C00;
        scale = (((f32)(rand() & 0xFF) / 255.0f) + 2.5f) * (params->scale * 0.25f);
        fx->scaleX = fx->scaleY = scale;
        *(ColorFxVec3 *)&fx->posX = *(ColorFxVec3 *)params->pos;
        fx->frame = 0.0f;
        linkNpcIntoChain(gNpcCategoryHeads[10], npc);
        return 1;
    }
    case 2:
        break;
    case 3: {
        f32 *dt = arg;

        fx->frame = fx->frame + *dt * 20.0f;
        if ((s32)fx->frame >= 0x14) {
            destroyNpcSlotByIndex(npc->slot);
        }
        break;
    }
    case 4: {
        ColorFxUpdate *vis = arg;

        if (isSphereInViewFrustum((void *)vis->view, 0, &fx->posX, 1.0f, 0)) {
            u16 *frames = (u16 *)gExplosionTextures;
            fx->textureId = frames[(s32)fx->frame];
            if (gGameSettings.expansionPakPresent != 0) {
                f32 frame = fx->frame;
                s32 frameIndex = (s32)frame;
                if (frameIndex < 0x13 && frame - (f32)frameIndex > 0.5f) {
                    fx->textureId = gExplosionHiTextures[frameIndex];
                }
            }
            fx->relX = (s32)((fx->posX - vis->originX) * 256.0f);
            fx->relY = (s32)((fx->posY - vis->originY) * 256.0f);
            fx->relZ = (s32)((fx->posZ - vis->originZ) * 256.0f);
            fx->next = vis->bucket->head;
            if (fx->next != 0) {
                fx->next->prev = fx;
            }
            fx->prev = 0;
            vis->bucket->head = fx;
        }
        break;
    }
    }
    return 1;
}

s32 ionExplosionNpcHandler(struct NpcContext *npc, u16 cmd, void *arg) {
    ColorFxCtx *fx = (ColorFxCtx *)npc->ctx;

    switch (cmd) {
    case 1: {
        ColorFxParams *params = arg;
        f32 scale;

        fx->flags = 0x300;
        fx->flags |= rand() & 0x1C00;
        fx->b = 0xFF;
        fx->g = 0xFF;
        fx->r = 0xFF;
        fx->a = 0xFF;
        fx->alpha = 255.0f;
        fx->variant = params->variant;
        switch (fx->variant) {
        case 0:
        default:
            fx->textureId = gIonExplosionTextures[0];
            break;
        case 1:
            fx->textureId = gIonExplosion2Textures[0];
            break;
        }
        scale = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.00390625f) + 0.625f) * params->scale;
        fx->size = scale;
        fx->sizeRate = params->finalScale * 0.875f - fx->size;
        fx->scaleX = fx->scaleY = fx->size;
        if (params->color != 0) {
            fx->r = params->color[0];
            fx->g = params->color[1];
            fx->b = params->color[2];
        }
        *(ColorFxVec3 *)&fx->posX = *(ColorFxVec3 *)params->pos;
        fx->frame = 0.0f;
        fx->age = 0.0f;
        linkNpcIntoChain(gNpcCategoryHeads[10], npc);
        return 1;
    }
    case 2:
        break;
    case 3: {
        f32 *dt = arg;

        fx->age = fx->age + *dt;

        switch (fx->variant) {
        case 0:
        default:
            fx->frame = fx->frame + *dt * 20.0f;
            fx->size = fx->size + fx->sizeRate * *dt;
            fx->scaleX = fx->scaleY = fx->size;
            if (fx->age >= 0.5f) {
                fx->alpha = fx->alpha - *dt * 512.0f;
                if (fx->alpha > 0.0f) {
                    fx->a = (u32)fx->alpha;
                } else {
                    destroyNpcSlotByIndex(npc->slot);
                    return 1;
                }
            }
            break;
        case 1:
            fx->frame = 2.0f * (fx->age * 8.0f);
            fx->alpha = 255.0f - 2.0f * (fx->age * 255.0f);
            fx->size = fx->size + 2.0f * (fx->sizeRate * *dt);
            fx->scaleX = fx->scaleY = fx->size;
            if (fx->age <= 0.5f) {
                fx->a = (u32)fx->alpha;
            } else {
                destroyNpcSlotByIndex(npc->slot);
                return 1;
            }
            break;
        }
        break;
    }
    case 4: {
        ColorFxUpdate *vis = arg;

        if (isSphereInViewFrustum((void *)vis->view, 0, &fx->posX, 1.0f, 0)) {
            switch (fx->variant) {
            case 0:
            default: {
                u16 *frames = gIonExplosionTextures;
                fx->textureId = frames[(s32)fx->frame % 6];
                break;
            }
            case 1: {
                u16 *frames = gIonExplosion2Textures;
                fx->textureId = frames[(s32)fx->frame % 8];
                break;
            }
            }
            fx->relX = (s32)((fx->posX - vis->originX) * 256.0f);
            fx->relY = (s32)((fx->posY - vis->originY) * 256.0f);
            fx->relZ = (s32)((fx->posZ - vis->originZ) * 256.0f);
            fx->next = vis->bucket->head;
            if (fx->next != 0) {
                fx->next->prev = fx;
            }
            fx->prev = 0;
            vis->bucket->head = fx;
        }
        break;
    }
    }
    return 1;
}

s32 smokePuffNpcHandler(struct NpcContext *npc, u16 cmd, void *arg) {
    ColorFxCtx *fx = (ColorFxCtx *)npc->ctx;

    switch (cmd) {
    case 1: {
        MinimalEffectParams *params = arg;
        f32 scale;

        fx->flags = 0x300;
        fx->flags |= rand() & 0x1C00;
        fx->f1C = 0;
        fx->r = params->color[0];
        fx->g = params->color[1];
        fx->b = params->color[2];
        fx->alpha = (f32)params->color[3];
        fx->a = (u32)fx->alpha;
        fx->textureId = gSmokeExplosionTextures[0];
        scale = (((f32)(rand() & 0xFF) / 255.0f) + 2.5f) * (params->scale * 0.25f);
        fx->scaleX = fx->scaleY = scale;
        *(ColorFxVec3 *)&fx->posX = *(ColorFxVec3 *)params->pos;
        fx->frame = 0.0f;
        fx->age = 0.0f;
        linkNpcIntoChain(gNpcCategoryHeads[10], npc);
        return 1;
    }
    case 2:
        break;
    case 3: {
        f32 *dt = arg;

        fx->age = fx->age + *dt;
        fx->alpha = fx->alpha - *dt * 512.0f;
        fx->scaleX = fx->scaleX * 1.1f;
        fx->scaleY = fx->scaleY * 1.1f;
        fx->posY = fx->posY - *dt;
        if (fx->alpha > 0.0f) {
            fx->a = (u32)fx->alpha;
        } else {
            destroyNpcSlotByIndex(npc->slot);
        }
        break;
    }
    case 4: {
        ColorFxUpdate *vis = arg;

        if (isSphereInViewFrustum((void *)vis->view, 0, &fx->posX, 1.0f, 0)) {
            fx->relX = (s32)((fx->posX - vis->originX) * 256.0f);
            fx->relY = (s32)((fx->posY - vis->originY) * 256.0f);
            fx->relZ = (s32)((fx->posZ - vis->originZ) * 256.0f);
            fx->next = vis->bucket->head;
            if (fx->next != 0) {
                fx->next->prev = fx;
            }
            fx->prev = 0;
            vis->bucket->head = fx;
        }
        break;
    }
    }
    return 1;
}

extern s32 isCraftAvailableByIdx(s32);

void loadExplosionTextures(void) {
    u8 *palette;
    s32 i;
    u8 blue;

    if (gExplosionTextures == NULL) {
        gExplosionTextures = rs64_low_alloc(0x28);
    }
    if (gGameSettings.expansionPakPresent == 0) {
        loadAssetAndIterateSubchunks("explo2_IMGS", "explo_tex", (u16 *)gExplosionTextures, 0, isCraftAvailableByIdx(5) ? 0 : 3);
    } else {
        loadAssetAndIterateSubchunks("explo2_IMGS", "explo_tex", (u16 *)gExplosionTextures, 0, 0);
        loadAssetAndIterateSubchunks("explo2hi_IMGS", "explh_tex", gExplosionHiTextures, 0, 0);
    }
    loadAssetAndIterateSubchunks("ionexp_IMGS", "iexplo_tx", gIonExplosionTextures, 0, 0);
    loadAssetAndIterateSubchunks("ionex2_IMGS", "iexpl2_tx", gIonExplosion2Textures, 0, 0);
    loadAssetAndIterateSubchunks("smkexp_IMGS", "sexplo_tx", gSmokeExplosionTextures, 0, 0);
    palette = load_asset("smkexp_PAL");
    for (i = 0; i < 16; i++) {
        gSmokeColorRamp[i][0] = palette[gCurrentLevel * 4 + 0];
        gSmokeColorRamp[i][1] = palette[gCurrentLevel * 4 + 1];
        blue = palette[gCurrentLevel * 4 + 2];
        gSmokeColorRamp[i][3] = -1 - i * 16;
        gSmokeColorRamp[i][2] = blue;
        gSmokeColorRampAlt[i][0] = palette[gCurrentLevel * 4 + 0x80];
        gSmokeColorRampAlt[i][1] = palette[gCurrentLevel * 4 + 0x81];
        blue = palette[gCurrentLevel * 4 + 0x82];
        gSmokeColorRampAlt[i][3] = -1 - i * 16;
        gSmokeColorRampAlt[i][2] = blue;
    }
    rs_free(palette);
}

struct UnkScaledEffectTemplate {
    void *pos;
    s32 unk4;
    f32 scale;
    f32 unkC;
    u8 pad10[8];
};

s32 randomlyScaledEffectNpcHandler(struct NpcContext *, u16, void *);

void spawnRandomScaleEffectDefault(void *pos) {
    struct UnkScaledEffectTemplate tmpl;

    tmpl.pos = pos;
    tmpl.scale = 1.0f;
    spawnNpcOfType(randomlyScaledEffectNpcHandler, &tmpl, 1, 10);
}

void spawnExplosionSprite(void *pos, f32 scale) {
    struct UnkScaledEffectTemplate tmpl;

    tmpl.pos = pos;
    tmpl.scale = scale;
    tmpl.unkC = scale;
    spawnNpcOfType(randomlyScaledEffectNpcHandler, &tmpl, 1, 10);
}


struct UnkColoredEffectTemplateF {
    f32 *pos;
    u8 *color;
    f32 scale;
    f32 finalScale;
    u8 variant;
    u8 pad11[7];
};

void spawnRandomScaleColoredEffectAltVariant(f32 *pos, f32 scale) {
    struct UnkColoredEffectTemplateF tmpl;

    tmpl.pos = pos;
    tmpl.variant = 0;
    tmpl.color = NULL;
    tmpl.scale = scale * 0.4f;
    tmpl.finalScale = scale * 0.85f;
    spawnNpcOfType(ionExplosionNpcHandler, &tmpl, 1, 10);
}

struct UnkColoredEffectTemplate {
    void *pos;
    u8 *color;
    f32 scale;
    f32 finalScale;
    u8 variant;
    u8 pad11[7];
};

void spawnRandomScaleColoredEffectFromCaller(void *pos, f32 scale, f32 finalScale, u8 *color) {
    struct UnkColoredEffectTemplate tmpl;

    tmpl.pos = pos;
    tmpl.scale = scale;
    tmpl.finalScale = finalScale;
    tmpl.color = color;
    tmpl.variant = 1;
    spawnNpcOfType(ionExplosionNpcHandler, &tmpl, 1, 10);
}

struct UnkMinimalRandomTemplate {
    f32 *pos;
    f32 scale;
    void *color;
    u8 padC[4];
};

s32 smokePuffNpcHandler(struct NpcContext *, u16, void *);

void spawnSmokePuff(f32 *pos, f32 scale, void *color) {
    struct UnkMinimalRandomTemplate tmpl;

    tmpl.pos = pos;
    tmpl.scale = scale;
    tmpl.color = color;
    spawnNpcOfType(smokePuffNpcHandler, &tmpl, 1, 10);
}

INCLUDE_ASM("asm/nonmatchings/main/random_effect_npcs", fake_func_800613B8);

INCLUDE_RODATA("asm/nonmatchings/main/random_effect_npcs", strLoTx);

INCLUDE_RODATA("asm/nonmatchings/main/random_effect_npcs", junk_8003B40C);
