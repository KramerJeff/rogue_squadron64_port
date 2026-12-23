#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/perf.h"

#define SIZE 64

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];
static u8 *direct;
static u8 *indexed;
static u8 *palette;
static Gfx *list;

FX_ARENA(0x500000, 0x4000)

static Gfx *rect(Gfx *p, int x0, int x1) {
    gDPTextureRectangle(p, x0 << 2, 0, x1 << 2, SIZE << 2, G_TX_RENDERTILE, 0, 0, 1 << 8, 1 << 7);
    return p + 2;
}

static void build(void) {
    Gfx *p;
    int i;

    direct = arena(0);
    indexed = arena(1);
    palette = arena(2);
    list = (Gfx *)arena(3) + 1;
    for (i = 0; i < 64; i++) {
        put16(direct + i * 2, 0xF801);
    }
    for (i = 0; i < 64; i++) {
        indexed[i] = 0x11;
    }
    put16(palette + 16 * 2, 0x003F);
    put16(palette + 17 * 2, 0x07C1);
    p = list;
    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SIZE, 0x10200000);
    gDPSetScissor(p++, G_SC_NON_INTERLACE, 0, 0, SIZE, SIZE);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    gDPSetTextureFilter(p++, G_TF_POINT);
    gDPSetRenderMode(p++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(p++, G_CC_DECALRGBA, G_CC_DECALRGBA);
    gDPSetTextureLUT(p++, G_TT_NONE);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(direct));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 63, CALC_DXT(8, G_IM_SIZ_16b_BYTES));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 7 << G_TEXTURE_IMAGE_FRAC);
    p = rect(p, 0, SIZE / 2);
    gDPSetTextureLUT(p++, G_TT_RGBA16);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(palette));
    gDPSetTile(p++, 0, 0, 0, 256, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadTLUTCmd(p++, G_TX_LOADTILE, 31);
    gDPSetTextureImage(p++, G_IM_FMT_CI, G_IM_SIZ_16b, 1, addr32(indexed));
    gDPSetTile(p++, G_IM_FMT_CI, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 31, CALC_DXT(4, G_IM_SIZ_16b_BYTES));
    gDPSetTile(p++, G_IM_FMT_CI, G_IM_SIZ_4b, 1, 0, G_TX_RENDERTILE, 1, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 7 << G_TEXTURE_IMAGE_FRAC);
    p = rect(p, SIZE / 2, SIZE);
    gSPEndDisplayList(p++);
}

static const struct Rs64PerfFrame *frame_counts(void) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list - 1), &frame);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
    rs64_perf_frame_end();
    return rs64_perf_last();
}

static int pixel_is(int x, int y, int r, int g, int b) {
    const u8 *p = &pixels[(y * SIZE + x) * 4];
    if (abs(p[0] - r) <= 8 && abs(p[1] - g) <= 8 && abs(p[2] - b) <= 8) {
        return 1;
    }
    fprintf(stderr, "  pixel %d,%d is %d,%d,%d, expected %d,%d,%d\n", x, y, p[0], p[1], p[2], r, g, b);
    return 0;
}

static unsigned long long count(const struct Rs64PerfFrame *c, enum Rs64PerfCounter n) {
    return c->counter[n];
}

TEST(identical_frame_does_no_texture_work) {
    const struct Rs64PerfFrame *c;

    c = frame_counts();
    check(frame.draw_count == 2 && frame.texture_count == 2, "first frame: two textured draws");
    check(count(c, RS64_PERF_TEX_DECODES) == 2, "first frame: two decodes");
    check(count(c, RS64_PERF_TEX_UPLOADS) == 2, "first frame: two uploads");
    check(pixel_is(12, 20, 255, 0, 0), "first frame: direct texture is red");
    check(pixel_is(44, 20, 0, 255, 0), "first frame: indexed texture uses palette entry 17");
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_DECODES) == 0, "second frame: no decodes");
    check(count(c, RS64_PERF_TEX_UPLOADS) == 0, "second frame: no uploads");
    check(count(c, RS64_PERF_TMEM_HASHES) == 0, "second frame: no TMEM hashes");
    check(pixel_is(12, 20, 255, 0, 0) && pixel_is(44, 20, 0, 255, 0), "second frame: same picture");
}

TEST(rewritten_texel_shows_the_same_frame) {
    const struct Rs64PerfFrame *c;

    put16(direct + (2 * 8 + 3) * 2, 0x003F);
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_DECODES) == 1, "texel rewrite: exactly one decode");
    check(count(c, RS64_PERF_TEX_UPLOADS) == 1, "texel rewrite: exactly one upload");
    check(pixel_is(3 * 4 + 1, 2 * 8 + 3, 0, 0, 255), "texel rewrite: the new texel shows");
    check(pixel_is(2 * 4 + 1, 2 * 8 + 3, 255, 0, 0), "texel rewrite: its neighbour is unchanged");
    check(pixel_is(44, 20, 0, 255, 0), "texel rewrite: the other texture is unchanged");
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_DECODES) == 0 && count(c, RS64_PERF_TEX_UPLOADS) == 0 &&
              count(c, RS64_PERF_TMEM_HASHES) == 0,
          "texel rewrite: the frame after does no texture work");
}

TEST(rewritten_palette_shows_the_same_frame) {
    const struct Rs64PerfFrame *c;

    put16(palette + 17 * 2, 0xFFFF);
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_DECODES) == 1, "palette rewrite: exactly one decode");
    check(pixel_is(44, 20, 255, 255, 255), "palette rewrite: the new colour shows");
    check(pixel_is(3 * 4 + 1, 2 * 8 + 3, 0, 0, 255), "palette rewrite: the direct texture is unchanged");
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_DECODES) == 0 && count(c, RS64_PERF_TEX_UPLOADS) == 0 &&
              count(c, RS64_PERF_TMEM_HASHES) == 0,
          "palette rewrite: the frame after does no texture work");
}

static void ground_list(void) {
    Gfx *p = list = (Gfx *)arena(4) + 1;
    u32 words[] = {0x03800000, 0, (8 << 16) | 8, 0, ((SIZE * 2) << 16) | (SIZE * 2), 0,
                   0x05000200, 0, (2 << 16) | 2, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 7 << 5, 0xFFFFFFFF, 0xFFFF0002};
    u32 i;

    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, SIZE, 0x10200000);
    gDPSetScissor(p++, G_SC_NON_INTERLACE, 0, 0, SIZE, SIZE);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    gDPSetTextureFilter(p++, G_TF_BILERP);
    gDPSetRenderMode(p++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(p++, G_CC_DECALRGBA, G_CC_DECALRGBA);
    gDPSetTextureLUT(p++, G_TT_NONE);
    gSPTexture(p++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(direct));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 63, CALC_DXT(8, G_IM_SIZ_16b_BYTES));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 7 << G_TEXTURE_IMAGE_FRAC);
    for (i = 0; i < sizeof(words) / sizeof(words[0]); i += 2, p++) {
        p->words.w0 = words[i];
        p->words.w1 = words[i + 1];
    }
    gSPEndDisplayList(p++);
}

static void rewrite(int even, int odd) {
    int i;

    for (i = 0; i < 64; i++) {
        put16(direct + i * 2, (uint16_t)((i + i / 8) % 2 ? odd : even));
    }
}

TEST(rewritten_ground_shows_no_old_mips) {
    const struct Rs64PerfFrame *c;
    static u8 off[sizeof(pixels)];

    rewrite(0xF801, 0x07C1);
    ground_list();
    frame_counts();
    memcpy(off, pixels, sizeof(off));
    check(frame.draw_count == 1 && frame.draws[0].terrain, "ground: one terrain draw");
    rs64_gles_set_sharp_textures(1);
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_UPLOADS) == 1 && count(c, RS64_PERF_TEX_DECODES) == 0, "ground: mips made from the decoded texels");
    check(memcmp(off, pixels, sizeof(off)) != 0, "ground: another picture than without them");
    check(pixel_is(32, 32, 128, 128, 0), "ground: far away, red and green mix");
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_UPLOADS) == 0, "ground: the next frame uploads nothing");
    rewrite(0x003F, 0x07C1);
    c = frame_counts();
    check(count(c, RS64_PERF_TEX_UPLOADS) == 1, "ground: rewritten, one upload");
    check(pixel_is(32, 32, 0, 128, 128), "ground: the new texels mix, with no red left");
    rs64_gles_set_sharp_textures(0);
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r == 77) {
        fprintf(stderr, "no EGL display; skipping\n");
        return 77;
    }
    if (r != 0) {
        fprintf(stderr, "FAIL offscreen init returned %d\n", r);
        return 1;
    }
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    build();
    return rs64_test_run();
}
