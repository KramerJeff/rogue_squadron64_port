#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u16 *packTlutEntriesRgba5551(u16 *dst, u16 flags, u8 *src, s16 count, u8 *trans);
u8 *parseImageFile(u8 *dst, u16 fmt, u16 w, u16 h, u8 levels, u8 *pixels, void *trans);

#include "rs64_test.h"

void initTextureLUTAndAllocBuffers(u16 textureSlots, u16 tlutSlots);
u16 loadTextureToMemory(void *pixels, void *plte, u16 width, u16 height, u16 fmt, u8 levels, u8 lod, u16 slot, void *trans,
                        char *name);
void freeTextureDataSlot(u16 slot);

u8 *gTextureArenaStart;
u8 *gTextureArenaEnd;
u8 *gTextureArenaNext;
u8 *gTlutArenaLow;
static int name_clears;

RS64_ZERO_STUB(rs64_gfx_commit_pending_asset_tag);
RS64_ZERO_STUB(rs64_gfx_set_pending_asset_key);
RS64_ZERO_STUB(rs64_gfx_on_texture_arena_free);

u8 *swizzleTextureRowsToTmem(u8 *dst, u8 *src, u32 width, u32 stride, u32 height) {
    (void)src;
    (void)width;
    return dst + stride / 2 * height;
}

s32 rs_strncmp(const char *a, const char *b, u32 n) {
    return strncmp(a, b, n);
}

char *rs_strncpy(char *to, const char *from, u32 n) {
    return strncpy(to, from, n);
}

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size + 16);
}

void rs64_gfx_clear_texture_tags(void) {
    name_clears++;
}

TEST(emptying_texture_memory_forgets_the_pack_names) {
    initTextureLUTAndAllocBuffers(4, 4);
    check(name_clears == 1, "a level change clears the names of the textures it drops");
}

TEST(rgba16_texels_in_n64_order) {
    u8 src[4] = {0x40, 0x01, 0x00, 0x20};
    u8 *levels[1] = {src};
    u8 dst[8];
    memset(dst, 0xAA, sizeof(dst));
    parseImageFile(dst, 2, 2, 1, 1, (u8 *)levels, NULL);
    check(dst[0] == 0x80 && dst[1] == 0x03, "rgba16_texels_in_n64_order: first texel is 80 03");
    check(dst[2] == 0x00 && dst[3] == 0x41, "rgba16_texels_in_n64_order: second texel is 00 41");
}

TEST(keyed_rgba16_texels_in_n64_order) {
    u8 src[4] = {0x40, 0x01, 0x00, 0x00};
    u8 *levels[1] = {src};
    u8 key[4] = {0, 0, 0, 0};
    u8 dst[8];
    memset(dst, 0xAA, sizeof(dst));
    parseImageFile(dst, 0x4002, 2, 1, 1, (u8 *)levels, key);
    check(dst[0] == 0x80 && dst[1] == 0x03, "keyed_rgba16_texels_in_n64_order: opaque texel is 80 03");
    check(dst[2] == 0x00 && dst[3] == 0x00, "keyed_rgba16_texels_in_n64_order: key texel is clear");
}

TEST(alpha_rgba16_texels_in_n64_order) {
    u8 src[4] = {0xC0, 0x01, 0x40, 0x02};
    u8 *levels[1] = {src};
    u8 dst[8];
    memset(dst, 0xAA, sizeof(dst));
    parseImageFile(dst, 0x8002, 2, 1, 1, (u8 *)levels, NULL);
    check(dst[0] == 0x80 && dst[1] == 0x03, "alpha_rgba16_texels_in_n64_order: first texel is 80 03");
    check(dst[2] == 0x80 && dst[3] == 0x04, "alpha_rgba16_texels_in_n64_order: second texel is 80 04");
}

TEST(opaque_palette_in_n64_order) {
    u8 src[6] = {0xF8, 0xF8, 0xE0, 0x00, 0x00, 0xF8};
    u16 out[2];
    u8 bytes[4];
    u16 *end = packTlutEntriesRgba5551(out, 0, src, 2, NULL);
    memcpy(bytes, out, 4);
    check(end == out + 2, "opaque_palette_in_n64_order: returns the end");
    check(bytes[0] == 0xFF && bytes[1] == 0xF9, "opaque_palette_in_n64_order: near white is FF F9");
    check(bytes[2] == 0x00 && bytes[3] == 0x3F, "opaque_palette_in_n64_order: blue is 00 3F");
}

TEST(alpha_palette_in_n64_order) {
    u8 src[8] = {0xF8, 0x00, 0x00, 0xFF, 0x00, 0xF8, 0x00, 0x00};
    u16 out[2];
    u8 bytes[4];
    packTlutEntriesRgba5551(out, 0x8000, src, 2, NULL);
    memcpy(bytes, out, 4);
    check(bytes[0] == 0xF8 && bytes[1] == 0x01, "alpha_palette_in_n64_order: opaque red is F8 01");
    check(bytes[2] == 0x07 && bytes[3] == 0xC0, "alpha_palette_in_n64_order: clear green is 07 C0");
}

TEST(keyed_palette_in_n64_order) {
    u8 src[6] = {0x08, 0x08, 0x08, 0xF8, 0xF8, 0xF8};
    u8 key[3] = {0x08, 0x08, 0x08};
    u16 out[2];
    u8 bytes[4];
    packTlutEntriesRgba5551(out, 0x4000, src, 2, key);
    memcpy(bytes, out, 4);
    check(bytes[0] == 0x08 && bytes[1] == 0x42, "keyed_palette_in_n64_order: key colour is clear");
    check(bytes[2] == 0xFF && bytes[3] == 0xFF, "keyed_palette_in_n64_order: white is FF FF");
}

static u8 texture_arena[0x4000] __attribute__((aligned(16)));

TEST(freeing_a_texture_gives_back_its_own_palette) {
    static u8 pixels[64 * 64];
    static u8 palette[0x300];
    u8 *levels[1] = {pixels};
    u8 *low;
    u16 small;

    gTextureArenaStart = texture_arena;
    gTextureArenaEnd = texture_arena + sizeof(texture_arena);
    initTextureLUTAndAllocBuffers(4, 4);
    small = loadTextureToMemory(levels, palette, 16, 16, 0, 1, 0, 0xFFFF, NULL, "small");
    loadTextureToMemory(levels, palette, 16, 16, 1, 1, 0, 0xFFFF, NULL, "large");
    low = gTlutArenaLow;
    check(gTextureArenaEnd - low == 0x220, "a palette of 16 and one of 256 colours are held");
    freeTextureDataSlot(small);
    checkf(gTlutArenaLow - low == 0x20, "%d bytes of palette given back, want 32", (int)(gTlutArenaLow - low));
}
