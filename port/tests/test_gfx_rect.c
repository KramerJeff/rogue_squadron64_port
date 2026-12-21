#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#include "rs64_test.h"

static int near(float a, float b) {
    return fabsf(a - b) < 0.01f;
}

static u32 addr32(const void *p) {
    return (u32)(uintptr_t)p;
}

static u8 *arena(int slot) {
    u8 *p = rs64_rdram_base() + 0x800000 + slot * 0x2000;
    memset(p, 0, 0x2000);
    return p;
}

static Gfx *list_begin(int slot) {
    return (Gfx *)arena(slot) + 1;
}

static void run(Gfx *commands, Rs64GfxFrame *f) {
    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(addr32(commands - 1), f);
}

static void bounds(const Rs64GfxFrame *f, const Rs64GfxDraw *d, float *x0, float *y0, float *x1, float *y1) {
    u32 i;
    *x0 = *y0 = 1e9f;
    *x1 = *y1 = -1e9f;
    for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i++) {
        const Rs64GfxVertex *v = &f->vertices[i];
        *x0 = fminf(*x0, v->x);
        *y0 = fminf(*y0, v->y);
        *x1 = fmaxf(*x1, v->x);
        *y1 = fmaxf(*y1, v->y);
    }
}

static const Rs64GfxVertex *corner(const Rs64GfxFrame *f, const Rs64GfxDraw *d, float x, float y) {
    u32 i;
    for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i++) {
        if (near(f->vertices[i].x, x) && near(f->vertices[i].y, y)) {
            return &f->vertices[i];
        }
    }
    return NULL;
}

static Gfx *small_texture(Gfx *p, int slot) {
    u8 *img = arena(slot);
    memset(img, 0xFF, 64);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, addr32(img));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadTile(p++, G_TX_LOADTILE, 0, 0, 3 << G_TEXTURE_IMAGE_FRAC, 3 << G_TEXTURE_IMAGE_FRAC);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_RENDERTILE, 0, 0, 2, 0, 0, 2, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 3 << G_TEXTURE_IMAGE_FRAC, 3 << G_TEXTURE_IMAGE_FRAC);
    return p;
}

static Rs64GfxFrame frame;

TEST(fill_rect_in_fill_mode) {
    Rs64GfxFrame *f = &frame;
    Gfx *list = list_begin(0);
    Gfx *p = list;
    const Rs64GfxDraw *d;
    float x0, y0, x1, y1;
    const Rs64GfxVertex *v;

    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 320, 0x10200000);
    gDPSetCycleType(p++, G_CYC_FILL);
    gDPSetFillColor(p++, 0xF801F801);
    gDPFillRectangle(p++, 10, 20, 30, 40);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "fill: no errors");
    check(f->draw_count == 1, "fill: one draw");
    if (f->draw_count != 1) {
        return;
    }
    d = &f->draws[0];
    check(d->screen_space && d->texture_count == 0 && d->vertex_count == 6, "fill: untextured screen-space quad");
    check(d->cimg == 0x10200000, "fill: draw records its colour image");
    bounds(f, d, &x0, &y0, &x1, &y1);
    check(near(x0, 10) && near(y0, 20) && near(x1, 31) && near(y1, 41), "fill: covers x 10..31, y 20..41");
    v = &f->vertices[d->first_vertex];
    check(v->r == 255 && v->g == 0 && v->b == 0 && v->a == 255 && near(v->w, 1), "fill: red, w = 1");
}

TEST(texrect_coordinates) {
    Rs64GfxFrame *f = &frame;
    Gfx *list = list_begin(1);
    Gfx *p = list;
    const Rs64GfxDraw *d;
    const Rs64GfxVertex *tl, *br;

    gDPSetCycleType(p++, G_CYC_1CYCLE);
    p = small_texture(p, 2);
    gDPTextureRectangle(p, 40 << 2, 8 << 2, 56 << 2, 12 << 2, G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
    p += 2;
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "texrect: no errors");
    check(f->draw_count == 1, "texrect: one draw");
    if (f->draw_count != 1) {
        return;
    }
    d = &f->draws[0];
    check(d->screen_space && d->st_in_texels && d->texture_count == 1 && d->texture[0] == 0, "texrect: textured");
    tl = corner(f, d, 40, 8);
    br = corner(f, d, 56, 12);
    check(tl != NULL && br != NULL, "texrect: corners at 40,8 and 56,12 (one-cycle is exclusive)");
    if (tl != NULL && br != NULL) {
        check(near(tl->s, 0) && near(tl->t, 0), "texrect: texel 0 at top-left");
        check(near(br->s, 16) && near(br->t, 4), "texrect: one texel per pixel to the far edges");
    }
}

TEST(copy_mode_dsdx) {
    Rs64GfxFrame *f = &frame;
    Gfx *list = list_begin(3);
    Gfx *p = list;
    const Rs64GfxDraw *d;
    const Rs64GfxVertex *br;

    gDPSetCycleType(p++, G_CYC_COPY);
    p = small_texture(p, 4);
    gDPTextureRectangle(p, 0, 0, 7 << 2, 3 << 2, G_TX_RENDERTILE, 2 << 5, 0, 4 << 10, 1 << 10);
    p += 2;
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->draw_count == 1, "copy: one draw");
    if (f->draw_count != 1) {
        return;
    }
    d = &f->draws[0];
    br = corner(f, d, 8, 4);
    check(br != NULL, "copy: copy mode is inclusive");
    check(br != NULL && near(br->s, 2 + 8) && near(br->t, 4), "copy: dsdx 4 steps one texel per pixel");
}

TEST(texrect_flip_swaps_axes) {
    Rs64GfxFrame *f = &frame;
    Gfx *list = list_begin(5);
    Gfx *p = list;
    const Rs64GfxDraw *d;
    const Rs64GfxVertex *tr;

    gDPSetCycleType(p++, G_CYC_1CYCLE);
    p = small_texture(p, 6);
    gDPTextureRectangleFlip(p, 0, 0, 8 << 2, 2 << 2, G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
    p += 2;
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->draw_count == 1, "flip: one draw");
    if (f->draw_count != 1) {
        return;
    }
    d = &f->draws[0];
    tr = corner(f, d, 8, 0);
    check(tr != NULL && near(tr->s, 0) && near(tr->t, 8), "flip: x steps t");
}

TEST(f5_texrect_from_vertex) {
    Rs64GfxFrame *f = &frame;
    Gfx *list = list_begin(7);
    s16 *vtx = (s16 *)arena(8);
    Gfx *p = list;
    const Rs64GfxDraw *d;
    float x0, y0, x1, y1;
    const Rs64GfxVertex *v;

    vtx[0] = 100;
    vtx[1] = 50;
    vtx[2] = 0;
    p = small_texture(p, 9);
    gSPTexture(p++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, 1);
    p->words.w0 = 0x04000000 | (1 << 10) | (((8 + 0xF) & 0xFFF0) - 1);
    p->words.w1 = addr32(vtx);
    p++;
    p->words.w0 = 0xBD000000 | (0 << 8);
    p->words.w1 = 0xFF8040FF;
    p++;
    p->words.w0 = 0x10203000;
    p->words.w1 = (512u << 16) | 256u;
    p++;
    p->words.w0 = (32u << 21) | ((16u << 5) & 0xFFE0);
    p->words.w1 = 0;
    p++;
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "sprite: no errors");
    check(f->draw_count == 1, "sprite: one draw");
    if (f->draw_count != 1) {
        return;
    }
    d = &f->draws[0];
    check(d->vertex_count == 6 && d->st_in_texels && d->texture_count == 1, "sprite: textured quad");
    bounds(f, d, &x0, &y0, &x1, &y1);
    check(near((x0 + x1) / 2, 100) && near((y0 + y1) / 2, 50), "sprite: centred on the vertex");
    check(near(x1 - x0, 512) && near(y1 - y0, 256), "sprite: width and height as given");
    v = &f->vertices[d->first_vertex];
    check(v->r == 0xFF && v->g == 0x80 && v->b == 0x40 && v->a == 0xFF, "sprite: colour from the command");
    v = corner(f, d, 100 - 256, 50 - 128);
    check(v != NULL && near(v->s, 0) && near(v->t, 0), "sprite: top-left is texel 0");
    v = corner(f, d, 100 + 256, 50 + 128);
    check(v != NULL && near(v->s, 32) && near(v->t, 16), "sprite: bottom-right is the texture size");
}
