#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#include "rs64_test.h"

static u32 addr32(const void *p) {
    return (u32)(uintptr_t)p;
}

static u8 *arena(int slot) {
    u8 *p = rs64_rdram_base() + 0x400000 + slot * 0x4000;
    memset(p, 0, 0x4000);
    return p;
}

static Gfx *list_begin(int slot) {
    return (Gfx *)arena(slot) + 1;
}

static void run(Gfx *commands, Rs64GfxFrame *f) {
    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(addr32(commands - 1), f);
}

static int texel(const Rs64GfxTexture *t, int x, int y, u8 r, u8 g, u8 b, u8 a) {
    const u8 *p = (const u8 *)&t->rgba[y * t->width + x];
    if (p[0] == r && p[1] == g && p[2] == b && p[3] == a) {
        return 1;
    }
    fprintf(stderr, "  texel %d,%d is %d,%d,%d,%d, expected %d,%d,%d,%d\n", x, y, p[0], p[1], p[2], p[3], r, g, b, a);
    return 0;
}

static const Rs64GfxTexture *decode(Rs64GfxFrame *f, int tile) {
    int i = rs64_gfx_texture_for_tile(f, tile);
    if (i < 0 || (u32)i >= f->texture_count) {
        return NULL;
    }
    return &f->textures[i];
}

static Gfx *load_rows(Gfx *p, const u8 *img, int fmt, int siz, int width, int height, int line, int palette) {
    int load_siz = siz == G_IM_SIZ_4b ? G_IM_SIZ_8b : siz;
    int load_width = siz == G_IM_SIZ_4b ? width / 2 : width;
    int load_bytes = load_siz == G_IM_SIZ_32b ? 4 : load_siz == G_IM_SIZ_16b ? 2 : 1;
    int pitch = load_width > 8 / load_bytes ? load_width : 8 / load_bytes;

    gDPSetTextureImage(p++, fmt, load_siz, pitch, addr32(img));
    gDPSetTile(p++, fmt, load_siz, line, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadTile(p++, G_TX_LOADTILE, 0, 0, (load_width - 1) << G_TEXTURE_IMAGE_FRAC, (height - 1) << G_TEXTURE_IMAGE_FRAC);
    gDPSetTile(p++, fmt, siz, line, 0, G_TX_RENDERTILE, palette, G_TX_CLAMP, 1, 0, G_TX_WRAP | G_TX_MIRROR, 2, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, (width - 1) << G_TEXTURE_IMAGE_FRAC, (height - 1) << G_TEXTURE_IMAGE_FRAC);
    return p;
}

static const Rs64GfxTexture *load_and_decode(Rs64GfxFrame *f, int slot, const u8 *bytes, int nbytes, int fmt, int siz,
                                             int line) {
    u8 *img = arena(slot);
    Gfx *list = list_begin(slot + 1);
    Gfx *p;

    memcpy(img, bytes, nbytes);
    p = load_rows(list, img, fmt, siz, 4, 2, line, 0);
    gSPEndDisplayList(p++);
    run(list, f);
    return decode(f, G_TX_RENDERTILE);
}

static Rs64GfxFrame frame;

TEST(decode_rgba16) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0xF8, 0x01, 0x07, 0xC1, 0x00, 0x3F, 0xFF, 0xFE,
                             0x00, 0x01, 0x84, 0x21, 0xF8, 0x00, 0x07, 0xC0};
    const Rs64GfxTexture *t = load_and_decode(f, 0, b, sizeof(b), G_IM_FMT_RGBA, G_IM_SIZ_16b, 1);

    check(t != NULL && t->width == 4 && t->height == 2, "rgba16: 4x2 texture");
    if (t == NULL) {
        return;
    }
    check(texel(t, 0, 0, 255, 0, 0, 255), "rgba16: red");
    check(texel(t, 1, 0, 0, 255, 0, 255), "rgba16: green");
    check(texel(t, 2, 0, 0, 0, 255, 255), "rgba16: blue");
    check(texel(t, 3, 0, 255, 255, 255, 0), "rgba16: white, clear");
    check(texel(t, 1, 1, 132, 132, 132, 255), "rgba16: second row grey");
    check(texel(t, 2, 1, 255, 0, 0, 0), "rgba16: second row clear red");
    check(t->clamp_t && !t->mirror_t && t->mirror_s && !t->clamp_s, "rgba16: clamp and mirror flags");
}

TEST(decode_rgba32) {
    Rs64GfxFrame *f = &frame;
    u8 b[32];
    int i;
    const Rs64GfxTexture *t;

    for (i = 0; i < 32; i++) {
        b[i] = (u8)(i * 7 + 1);
    }
    t = load_and_decode(f, 2, b, sizeof(b), G_IM_FMT_RGBA, G_IM_SIZ_32b, 1);
    check(t != NULL && t->width == 4 && t->height == 2, "rgba32: 4x2 texture");
    if (t == NULL) {
        return;
    }
    check(texel(t, 0, 0, b[0], b[1], b[2], b[3]), "rgba32: first texel");
    check(texel(t, 3, 0, b[12], b[13], b[14], b[15]), "rgba32: last texel of row 0");
    check(texel(t, 1, 1, b[20], b[21], b[22], b[23]), "rgba32: second row");
}

TEST(decode_ia16) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80,
                             0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0, 0xFF};
    const Rs64GfxTexture *t = load_and_decode(f, 4, b, sizeof(b), G_IM_FMT_IA, G_IM_SIZ_16b, 1);

    check(t != NULL, "ia16: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 0x10, 0x10, 0x10, 0x20), "ia16: first texel");
        check(texel(t, 3, 1, 0xF0, 0xF0, 0xF0, 0xFF), "ia16: last texel");
    }
}

TEST(decode_ia8) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0x3C, 0xF0, 0x0F, 0x81, 0, 0, 0, 0, 0xA5, 0x11, 0x22, 0x33, 0, 0, 0, 0};
    const Rs64GfxTexture *t = load_and_decode(f, 6, b, sizeof(b), G_IM_FMT_IA, G_IM_SIZ_8b, 1);

    check(t != NULL, "ia8: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 0x33, 0x33, 0x33, 0xCC), "ia8: first texel");
        check(texel(t, 3, 0, 0x88, 0x88, 0x88, 0x11), "ia8: fourth texel");
        check(texel(t, 0, 1, 0xAA, 0xAA, 0xAA, 0x55), "ia8: second row");
    }
}

TEST(decode_ia4) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0xE1, 0x2F, 0, 0, 0, 0, 0, 0, 0x81, 0x00, 0, 0, 0, 0, 0, 0};
    const Rs64GfxTexture *t = load_and_decode(f, 8, b, sizeof(b), G_IM_FMT_IA, G_IM_SIZ_4b, 1);

    check(t != NULL, "ia4: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 0xFF, 0xFF, 0xFF, 0), "ia4: nibble E");
        check(texel(t, 1, 0, 0, 0, 0, 0xFF), "ia4: nibble 1");
        check(texel(t, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF), "ia4: nibble F");
        check(texel(t, 0, 1, 0x92, 0x92, 0x92, 0), "ia4: second row nibble 8");
    }
}

TEST(decode_i8) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0x00, 0x40, 0x80, 0xFF, 0, 0, 0, 0, 0x12, 0x34, 0x56, 0x78, 0, 0, 0, 0};
    const Rs64GfxTexture *t = load_and_decode(f, 10, b, sizeof(b), G_IM_FMT_I, G_IM_SIZ_8b, 1);

    check(t != NULL, "i8: decoded");
    if (t != NULL) {
        check(texel(t, 1, 0, 0x40, 0x40, 0x40, 0x40), "i8: first row");
        check(texel(t, 3, 1, 0x78, 0x78, 0x78, 0x78), "i8: second row");
    }
}

TEST(decode_i4) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0x8F, 0x01, 0, 0, 0, 0, 0, 0, 0x5A, 0xC3, 0, 0, 0, 0, 0, 0};
    const Rs64GfxTexture *t = load_and_decode(f, 12, b, sizeof(b), G_IM_FMT_I, G_IM_SIZ_4b, 1);

    check(t != NULL, "i4: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 136, 136, 136, 136), "i4: nibble 8");
        check(texel(t, 1, 0, 255, 255, 255, 255), "i4: nibble F");
        check(texel(t, 2, 0, 0, 0, 0, 0), "i4: nibble 0");
        check(texel(t, 1, 1, 0xAA, 0xAA, 0xAA, 0xAA), "i4: second row nibble A");
    }
}

static Gfx *load_tlut(Gfx *p, const u8 *pal, int count, int tmem) {
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(pal));
    gDPSetTile(p++, 0, 0, 0, tmem, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadTLUTCmd(p++, G_TX_LOADTILE, count - 1);
    return p;
}

TEST(decode_ci8) {
    Rs64GfxFrame *f = &frame;
    u8 *pal = arena(14);
    u8 *img = arena(15);
    Gfx *list = list_begin(16);
    Gfx *p = list;
    const Rs64GfxTexture *t;
    static const u8 idx[16] = {0, 1, 2, 255, 0, 0, 0, 0, 255, 2, 1, 0, 0, 0, 0, 0};

    pal[0] = 0xF8;
    pal[1] = 0x01;
    pal[2] = 0x07;
    pal[3] = 0xC1;
    pal[4] = 0x00;
    pal[5] = 0x3F;
    pal[510] = 0xFF;
    pal[511] = 0xFE;
    memcpy(img, idx, sizeof(idx));
    gDPSetTextureLUT(p++, G_TT_RGBA16);
    p = load_tlut(p, pal, 256, 256);
    p = load_rows(p, img, G_IM_FMT_CI, G_IM_SIZ_8b, 4, 2, 1, 0);
    gSPEndDisplayList(p++);
    run(list, f);
    t = decode(f, G_TX_RENDERTILE);
    check(t != NULL, "ci8: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 255, 0, 0, 255), "ci8: entry 0");
        check(texel(t, 2, 0, 0, 0, 255, 255), "ci8: entry 2");
        check(texel(t, 3, 0, 255, 255, 255, 0), "ci8: entry 255");
        check(texel(t, 1, 1, 0, 0, 255, 255), "ci8: second row");
    }
}

TEST(decode_ci4) {
    Rs64GfxFrame *f = &frame;
    u8 *pal = arena(17);
    u8 *img = arena(18);
    Gfx *list = list_begin(19);
    Gfx *p = list;
    const Rs64GfxTexture *t;
    static const u8 idx[16] = {0x01, 0x2F, 0, 0, 0, 0, 0, 0, 0xF0, 0x00, 0, 0, 0, 0, 0, 0};

    pal[2 * 16 + 0] = 0xF8;
    pal[2 * 16 + 1] = 0x01;
    pal[2 * 17 + 0] = 0x07;
    pal[2 * 17 + 1] = 0xC1;
    pal[2 * 18 + 0] = 0x00;
    pal[2 * 18 + 1] = 0x3F;
    pal[2 * 31 + 0] = 0xFF;
    pal[2 * 31 + 1] = 0xFF;
    memcpy(img, idx, sizeof(idx));
    gDPSetTextureLUT(p++, G_TT_RGBA16);
    p = load_tlut(p, pal, 32, 256);
    p = load_rows(p, img, G_IM_FMT_CI, G_IM_SIZ_4b, 4, 2, 1, 1);
    gSPEndDisplayList(p++);
    run(list, f);
    t = decode(f, G_TX_RENDERTILE);
    check(t != NULL, "ci4: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 255, 0, 0, 255), "ci4: palette 1 entry 0");
        check(texel(t, 1, 0, 0, 255, 0, 255), "ci4: palette 1 entry 1");
        check(texel(t, 2, 0, 0, 0, 255, 255), "ci4: palette 1 entry 2");
        check(texel(t, 3, 0, 255, 255, 255, 255), "ci4: palette 1 entry 15");
        check(texel(t, 0, 1, 255, 255, 255, 255), "ci4: second row");
    }
}

TEST(decode_ci8_ia16_tlut) {
    Rs64GfxFrame *f = &frame;
    u8 *pal = arena(20);
    u8 *img = arena(21);
    Gfx *list = list_begin(22);
    Gfx *p = list;
    const Rs64GfxTexture *t;
    static const u8 idx[16] = {1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};

    pal[0] = 0x20;
    pal[1] = 0x40;
    pal[2] = 0xC0;
    pal[3] = 0x80;
    memcpy(img, idx, sizeof(idx));
    gDPSetTextureLUT(p++, G_TT_IA16);
    p = load_tlut(p, pal, 2, 256);
    p = load_rows(p, img, G_IM_FMT_CI, G_IM_SIZ_8b, 4, 2, 1, 0);
    gSPEndDisplayList(p++);
    run(list, f);
    t = decode(f, G_TX_RENDERTILE);
    check(t != NULL, "ci8 ia16: decoded");
    if (t != NULL) {
        check(texel(t, 0, 0, 0xC0, 0xC0, 0xC0, 0x80), "ci8 ia16: entry 1");
        check(texel(t, 1, 0, 0x20, 0x20, 0x20, 0x40), "ci8 ia16: entry 0");
    }
}

TEST(loadtile_odd_row_swap) {
    Rs64GfxFrame *f = &frame;
    u8 *img = arena(23);
    Gfx *list = list_begin(24);
    Gfx *p = list;
    const Rs64GfxTexture *t;
    const u8 *tmem;
    int i;

    for (i = 0; i < 16; i++) {
        img[i] = (u8)(0x10 + i);
    }
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(img));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, CALC_DXT(4, G_IM_SIZ_16b_BYTES));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_RENDERTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 3 << G_TEXTURE_IMAGE_FRAC, 1 << G_TEXTURE_IMAGE_FRAC);
    gSPEndDisplayList(p++);
    run(list, f);

    tmem = rs64_gfx_tmem();
    check(memcmp(tmem, img, 8) == 0, "swap: row 0 stored as is");
    check(memcmp(tmem + 8, img + 12, 4) == 0 && memcmp(tmem + 12, img + 8, 4) == 0, "swap: row 1 halves swapped");
    t = decode(f, G_TX_RENDERTILE);
    check(t != NULL, "swap: decoded");
    if (t != NULL) {
        u16 v = (u16)((img[8 + 2] << 8) | img[8 + 3]);
        u8 r = (u8)((((v >> 11) & 31) << 3) | (((v >> 11) & 31) >> 2));
        check(((const u8 *)&t->rgba[4 + 1])[0] == r, "swap: row 1 texel 1 decodes from its own bytes");
    }
}

TEST(oversized_load_clamped) {
    Rs64GfxFrame *f = &frame;
    u8 *img = rs64_rdram_base() + 0x600000;
    Gfx *list = list_begin(25);
    Gfx *p = list;
    const u8 *tmem;
    const Rs64GfxTexture *t;
    int i;
    int all = 1;

    memset(img, 0xAB, 0x2000);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(img));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 0xFFF, 0);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, 0x1F0, G_TX_RENDERTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 63 << G_TEXTURE_IMAGE_FRAC, 63 << G_TEXTURE_IMAGE_FRAC);
    gSPEndDisplayList(p++);
    run(list, f);

    tmem = rs64_gfx_tmem();
    for (i = 0; i < 4096; i++) {
        all &= tmem[i] == 0xAB;
    }
    check(all, "oversized: all of TMEM loaded");
    check(rs64_gfx_tmem_guard_intact(), "oversized: load leaves the guard bytes alone");
    t = decode(f, G_TX_RENDERTILE);
    check(t != NULL && t->width == 64 && t->height == 64, "oversized: tile past TMEM still decodes");
    check(rs64_gfx_tmem_guard_intact(), "oversized: decode leaves the guard bytes alone");
}

TEST(cache_hits_on_same_bytes) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0xF8, 0x01, 0x07, 0xC1, 0x00, 0x3F, 0xFF, 0xFE,
                             0x00, 0x01, 0x84, 0x21, 0xF8, 0x00, 0x07, 0xC0};
    u8 *img = arena(26);
    s16 *vtx = (s16 *)arena(27);
    u8 *col = arena(28);
    Gfx *list = list_begin(29);
    Gfx *p = list;

    memcpy(img, b, sizeof(b));
    memset(col, 0xFF, 16);
    vtx[4] = 10;
    vtx[9] = 10;
    p = load_rows(p, img, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, 2, 1, 0);
    gSPTexture(p++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, 1);
    p->words.w0 = 0x02000000 | 0xF;
    p->words.w1 = addr32(col);
    p++;
    p->words.w0 = 0x04000000 | (3 << 10) | (((3 * 8 + 0xF) & 0xFFF0) - 1);
    p->words.w1 = addr32(vtx);
    p++;
    p->words.w0 = 0xBF000000;
    p->words.w1 = (0 << 16) | (5 << 8) | 10;
    p++;
    p->words.w0 = 0;
    p->words.w1 = 0;
    p++;
    gDPSetPrimColor(p++, 0, 0, 1, 2, 3, 4);
    p = load_rows(p, img, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, 2, 1, 0);
    p->words.w0 = 0xBF000000;
    p->words.w1 = (0 << 16) | (5 << 8) | 10;
    p++;
    p->words.w0 = 0;
    p->words.w1 = 0;
    p++;
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->draw_count == 2, "cache: two draws");
    check(f->texture_count == 1, "cache: one texture for the same bytes");
    if (f->draw_count == 2) {
        check(f->draws[0].texture_count == 1 && f->draws[1].texture_count == 1, "cache: both draws are textured");
        check(f->draws[0].texture[0] == 0 && f->draws[1].texture[0] == 0, "cache: both draws use texture 0");
    }
}

TEST(decode_reused_across_frames) {
    Rs64GfxFrame *f = &frame;
    static const u8 b[16] = {0x12, 0x35, 0x56, 0x79, 0x9A, 0xBD, 0xDE, 0xF1,
                             0x0F, 0xED, 0xCB, 0xA9, 0x87, 0x65, 0x43, 0x21};
    static const u8 c[16] = {0x21, 0x43, 0x65, 0x87, 0xA9, 0xCB, 0xED, 0x0F,
                             0xF1, 0xDE, 0xBD, 0x9A, 0x79, 0x56, 0x35, 0x12};
    u32 first[8];
    u32 before;
    const Rs64GfxTexture *t = load_and_decode(f, 30, b, sizeof(b), G_IM_FMT_RGBA, G_IM_SIZ_16b, 1);

    check(t != NULL && t->width == 4 && t->height == 2, "reuse: first frame decodes 4x2");
    if (t == NULL) {
        return;
    }
    memcpy(first, t->rgba, sizeof(first));
    before = rs64_gfx_texture_decode_count();
    t = load_and_decode(f, 30, b, sizeof(b), G_IM_FMT_RGBA, G_IM_SIZ_16b, 1);
    check(rs64_gfx_texture_decode_count() == before, "reuse: the next frame does not decode the same texture again");
    check(t != NULL && t->width == 4 && t->height == 2 && memcmp(t->rgba, first, sizeof(first)) == 0,
          "reuse: the next frame gets the same texels");
    t = load_and_decode(f, 30, c, sizeof(c), G_IM_FMT_RGBA, G_IM_SIZ_16b, 1);
    check(rs64_gfx_texture_decode_count() == before + 1, "reuse: different bytes decode");
    check(t != NULL && memcmp(t->rgba, first, sizeof(first)) != 0, "reuse: different bytes give different texels");
}
