// Two kinds of texture animation. The animation phase pool (allocAnimationPhasePool, loadAnimatedTextureFrames,
// tickAnimatedTextures) holds textures whose frames all come from one asset; each frame is uploaded
// in turn as an 8.8 fixed-point phase advances at a set rate. The 8 texture anim slots (registerTextureAnimSlot,
// tickTextureAnimSlots) cycle a run of entries in a texture's TLUT (palette cycling).
#include "textures.h"
#include "common.h"

#include "main/animation_phase_pools.h"
#include "main/main_heap.h"
#include "main/asset_dma_manifest.h"
#include "main/192E0.h"
#include "main/asset_subchunk_loading.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/texture_loader.h"

char *gCutsceneCameraItemName = NULL;
f32 gIdentityMat4x3[12] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
u32 gZeroVector[3] = { 0, 0, 0 };

/* Same layout as struct TextureDescriptor in main/texture_loader.c. */
struct AnimTextureDesc {
    u16 id;
    u8 ownsData;
    u8 pad03;
    u16 format;
    u8 unk06[4];
    u8 pad0A[2];
    u32 size;
    u8 *data;
}; // size 0x14

struct AnimTexturePoolEntry {
    struct AnimTextureDesc *frames; /* the descriptor, followed by frameCount frames of desc.size bytes */
    s16 frameCount;
    u16 flags;  /* 0x8000 slot in use, 0x4000 running */
    u32 phase;  /* frame position, 8.8 fixed point */
    u32 rate;   /* frames per second, 8.8 fixed point */
};

s32 gAnimationPhasePoolCount;
struct AnimTexturePoolEntry *gAnimationPhasePool;
u8 D_main_bss_80137C88[8];


void tickAnimatedTextures(f32 dt) {
    s32 n;
    struct AnimTexturePoolEntry *e;
    s32 i;
    u16 idx;

    n = gAnimationPhasePoolCount;
    e = gAnimationPhasePool;
    for (i = n; i > 0; i--, e++) {
        if (e->flags & 0x4000) {
            idx = e->phase >> 8;
            e->phase = e->phase + e->rate * dt;
            if (idx != (e->phase >> 8)) {
                idx = (e->phase >> 8) % e->frameCount;
                e->frames->data = getTextureDataByMaterialId(e->frames->id);
                uploadTextureDescriptorData((struct TextureDescriptor *)e->frames, (u8 *)e->frames + sizeof(struct AnimTextureDesc) + e->frames->size * idx);
            }
        }
    }
}

u16 loadAnimatedTextureFrames(char *name, char *assetName) {
    struct AnimTextureDesc desc;
    u8 *dst;
    u16 idx;
    u16 slot;
    struct AnimTexturePoolEntry *e;
    u8 *file;
    u8 *p;
    s32 size;
    s32 h;
    s32 i;
    u8 *pal;

    idx = findTextureByName(name);
    if (idx == 0xFFFF) {
        return 0xFFFF;
    }
    if (!(u8)fillTextureDescriptorNoCopy(idx, (struct TextureDescriptor *)&desc)) {
        return 0xFFFF;
    }
    for (slot = 0; slot < gAnimationPhasePoolCount; slot++) {
        if (!(gAnimationPhasePool[slot].flags & 0x8000)) {
            break;
        }
    }
    if (slot >= gAnimationPhasePoolCount) {
        return 0xFFFF;
    }
    e = &gAnimationPhasePool[slot];
    e->flags = 0x8000;
    e->rate = 0;
    e->phase = 0;
    file = rs_malloc(get_asset_size_extra(gDataManifestSlot, assetName), 0);
    size = get_asset_size_simple(gDataManifestSlot, assetName);
    p = file;
    h = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, assetName, 0);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *)h, 0, size, file);
    teardownAssetDma(gMainLoopWorkerId, (void *)h);
    file = rs64_image_file_replace(file, size, (u32 *)&size);
    p = file;
    e->frameCount = 0;
    while ((u32)(file + size - p) > 0x10) {
        p = (u8 *)(((uintptr_t)p + *(s32 *)p + 7) & ~(uintptr_t)3);
        e->frameCount++;
    }
    e->frames = rs_malloc(e->frameCount * desc.size + sizeof(struct AnimTextureDesc), 0);
    p = file;
    zmemcpy(e->frames, &desc, sizeof(struct AnimTextureDesc));
    for (i = 0; i < e->frameCount; i++) {
        pal = ((struct full_image_header *)p)->ent.plte_offset;
        dst = (u8 *)e->frames + (desc.size * i + sizeof(struct AnimTextureDesc));
        loadAndDecodeTexture((struct TextureDescriptor *)e->frames, &dst, (u8 *)&((struct full_image_header *)p)->ent, pal);
        p = (u8 *)(((uintptr_t)p + *(s32 *)p + 7) & ~(uintptr_t)3);
    }
    rs_free(file);
    return slot;
}

void allocAnimationPhasePool(s32 count) {
    s32 i;

    gAnimationPhasePoolCount = count;
    gAnimationPhasePool = rs_malloc(count * 28, 0);
    for (i = 0; i < count; i++) {
        gAnimationPhasePool[i].flags = 0;
    }
}

void freeAnimationPhasePool(void) {
    s32 i;

    for (i = 0; i < gAnimationPhasePoolCount; i++) {
        if (gAnimationPhasePool[i].flags & 0x8000) {
            rs_free(gAnimationPhasePool[i].frames);
        }
    }
    rs_free(gAnimationPhasePool);
}

void setPoolEntryPhaseAndMarkActive(u16 idx, f32 phase, s32 flags) {
    if (idx < gAnimationPhasePoolCount) {
        gAnimationPhasePool[idx].rate = phase * 256.0f;
        gAnimationPhasePool[idx].flags = flags | 0xC000;
    }
}

void setPoolEntryPhase(u16 idx, f32 phase) {
    if (idx < gAnimationPhasePoolCount) {
        gAnimationPhasePool[idx].rate = phase * 256.0f;
    }
}

u32 getPoolEntryFrameIndex(u16 idx) {
    return (gAnimationPhasePool[idx].phase >> 8) % gAnimationPhasePool[idx].frameCount;
}

f32 getPoolEntryPhase(u16 idx) {
    u32 whole;

    if (idx >= gAnimationPhasePoolCount || gAnimationPhasePool[idx].frameCount == 0) {
        return 0.0f;
    }
    whole = (u32)gAnimationPhasePool[idx].frameCount << 8;
    return (f32)(gAnimationPhasePool[idx].phase % whole) / (f32)whole;
}

struct PaletteCycleSlot {
    u16 tlut;       /* gTextureTluts index of the texture's palette */
    u8 firstEntry;  /* the run of palette entries that rotates */
    u8 entryCount;
    u16 mode;       /* 0: slot free; bit 0 picks the rotation direction */
    u16 rate;       /* entries per second, 8.8 fixed point */
    u16 phase;      /* 8.8 fixed point; one rotation each time it passes 0x100 */
};

struct PaletteCycleSlot gTextureAnimSlots[8];

void resetTextureAnimSlots(void) {
    s32 i;

    for (i = 7; i >= 0; i--) {
        gTextureAnimSlots[i].mode = 0;
    }
}

s32 registerTextureAnimSlot(char *textureName, u8 firstEntry, u8 entryCount, f32 rate, u16 mode) {
    f32 v;
    u16 tex;
    u16 tlut;
    struct PaletteCycleSlot *s;
    s32 i;

    i = 0;
    s = gTextureAnimSlots;
    for (; i < 8; i++, s++) {
        if (s->mode != 0) {
            continue;
        }
        tex = findTextureByName(textureName);
        if (tex == 0xFFFF) {
            continue;
        }
        tlut = getMaterialTlutSlot(tex);
        if (tlut != 0xFFFF) {
            v = rate * 256.0f;
            s->tlut = tlut;
            s->firstEntry = firstEntry;
            s->entryCount = entryCount;
            s->rate = (u32)v;
            s->phase = 0;
            s->mode = mode;
            return i & 0xFFFF;
        }
    }
    return 0xFFFF;
}

void tickTextureAnimSlots(f32 dt) {
    s32 i;
    f32 v;
    u32 val;
    struct PaletteCycleSlot *s;

    i = 0;
    s = gTextureAnimSlots;
    do {
        if (s->mode != 0) {
            v = (f32)s->phase + dt * (f32)s->rate;
            val = (u32)v;
            s->phase = val;
            if (val & 0xFF00) {
                do {
                    s->phase -= 0x100;
                    rotateTlutEntries(s->tlut, s->firstEntry, s->entryCount, (s->mode & 1) ? 1 : -1);
                } while (s->phase & 0xFF00);
            }
        }
        i++;
        s++;
    } while (i < 8);
}

/* Alignment padding words at the end of this file's rodata. */
const u32 rodata_junk_55250[] = {
    0x025E1821,
    0x8FAF05A4,
};
