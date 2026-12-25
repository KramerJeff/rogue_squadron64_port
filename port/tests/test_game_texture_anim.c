#include "main/animation_phase_pools.c"

#include "rs64_test.h"

#define FRAME_SIZE 64

static u8 asset[64] __attribute__((aligned(16)));
static u8 texture[FRAME_SIZE];
static u8 uploaded[FRAME_SIZE];
static s32 framesDecoded;

void *rs_malloc(u32 size, u16 tag) {
    static u8 heap[0x1000] __attribute__((aligned(16)));
    static u32 used;
    void *p = &heap[used];

    used += (size + 15) & ~15u;
    checkf(used <= sizeof(heap), "the test heap is full");
    return p;
}

void rs_free(void *p) {
}

void zmemcpy(void *d, void *s, u32 n) {
    __builtin_memcpy(d, s, n);
}

u16 findTextureByName(char *name) {
    return 1;
}

s32 fillTextureDescriptorNoCopy(u16 idx, struct TextureDescriptor *desc) {
    struct AnimTextureDesc *d = (struct AnimTextureDesc *)desc;

    d->id = 1;
    d->size = FRAME_SIZE;
    d->data = texture;
    return 1;
}

s32 get_asset_size_extra(s32 slot, char *name) {
    return sizeof(asset);
}

s32 get_asset_size_simple(s32 slot, char *name) {
    return sizeof(asset);
}

s32 findAssetAcrossSegments(OSId id, struct ServiceMessage *reply, s32 slot, char *name, u16 tag) {
    return 1;
}

u8 setupAssetDma(OSId id, struct ServiceMessage *reply, void *handle, u32 offset, u32 size, void *dest) {
    return 1;
}

s32 teardownAssetDma(OSId id, void *handle) {
    return 1;
}

void *rs64_image_file_replace(void *file, unsigned int size, unsigned int *native_size) {
    *(s32 *)&asset[0] = 28;
    *(s32 *)&asset[32] = 28;
    *native_size = sizeof(asset);
    return asset;
}

s32 loadAndDecodeTexture(struct TextureDescriptor *desc, u8 **buf, u8 *pixels, u8 *pal) {
    __builtin_memset(*buf, 0x11 * ++framesDecoded, FRAME_SIZE);
    return 1;
}

u8 *getTextureDataByMaterialId(u16 id) {
    return texture;
}

s32 uploadTextureDescriptorData(struct TextureDescriptor *desc, u8 *data) {
    __builtin_memcpy(uploaded, data, FRAME_SIZE);
    return 1;
}

static void checkUploaded(u8 want) {
    s32 bad = 0;
    s32 i;

    for (i = 0; i < FRAME_SIZE; i++) {
        bad += uploaded[i] != want;
    }
    checkf(bad == 0, "%d bytes of the frame filled with 0x%02x are wrong", bad, want);
}

TEST(every_frame_is_uploaded_whole) {
    u16 slot;

    allocAnimationPhasePool(1);
    slot = loadAnimatedTextureFrames("texture", "frames");
    checkf(gAnimationPhasePool[slot].frameCount == 2, "%d frames, want 2", gAnimationPhasePool[slot].frameCount);
    setPoolEntryPhaseAndMarkActive(slot, 1.0f, 0);
    tickAnimatedTextures(1.0f);
    checkUploaded(0x22);
    tickAnimatedTextures(1.0f);
    checkUploaded(0x11);
}
