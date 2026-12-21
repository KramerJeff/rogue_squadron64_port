#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "quads.h"

void rs64_quads_begin(Rs64Quads *b, Rs64GfxFrame *f, int width, int height, float opacity) {
    u32 i;

    for (i = 0; i < f->texture_count; i++) {
        free(f->textures[i].rgba);
        f->textures[i].rgba = NULL;
    }
    f->vertex_count = 0;
    f->draw_count = 0;
    f->texture_count = 0;
    f->cimg = 0;
    f->width = (u32)width;
    f->height = (u32)height;
    f->commands = 0;
    f->unknown = 0;
    f->errors = 0;
    f->lit_reported = 0;
    memset(&f->vi, 0, sizeof(f->vi));
    b->f = f;
    b->opacity = opacity;
}

u64 rs64_quads_key(const u32 *rgba, int w, int h) {
    return rs64_hash_bytes(((u64)w << 32) ^ (u64)h, rgba, (size_t)w * h * 4);
}

int rs64_quads_texture(Rs64GfxFrame *f, u32 *rgba, int w, int h, int wrap, u64 key) {
    Rs64GfxTexture *t;

    if (f->texture_count == f->texture_cap) {
        u32 cap = f->texture_cap ? f->texture_cap * 2 : 32;
        Rs64GfxTexture *p = realloc(f->textures, cap * sizeof(*p));
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for 2D textures\n");
            abort();
        }
        f->textures = p;
        f->texture_cap = cap;
    }
    t = &f->textures[f->texture_count];
    memset(t, 0, sizeof(*t));
    t->width = (u16)w;
    t->height = (u16)h;
    t->clamp_s = t->clamp_t = (u8)!wrap;
    t->nearest = 1;
    t->rgba = rgba;
    t->key = key;
    return (int)f->texture_count++;
}

Rs64GfxDraw *rs64_quads_draw(Rs64Quads *b, int texture) {
    static const Gfx shade = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    static const Gfx modulate = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    const Gfx *cc = texture >= 0 ? &modulate : &shade;
    Rs64GfxDraw *d = rs64_gfx_frame_add_draw(b->f);

    memset(d, 0, sizeof(*d));
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = G_RM_XLU_SURF | G_RM_XLU_SURF2;
    d->combine_hi = cc->words.w0 & 0xFFFFFF;
    d->combine_lo = cc->words.w1;
    d->texture_count = texture >= 0 ? 1 : 0;
    d->texture[0] = texture;
    d->texture[1] = -1;
    d->screen_space = 1;
    d->st_in_texels = 1;
    d->first_vertex = b->f->vertex_count;
    return d;
}

void rs64_quads_vertex(Rs64Quads *b, Rs64GfxDraw *d, float x, float y, float s, float t, u32 c) {
    Rs64GfxVertex *v = rs64_gfx_frame_add_vertices(b->f, 1);
    float a = (float)(c >> 24) * b->opacity;

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1.0f;
    v->s = s;
    v->t = t;
    v->r = (u8)c;
    v->g = (u8)(c >> 8);
    v->b = (u8)(c >> 16);
    v->a = (u8)(a < 0.0f ? 0.0f : a > 255.0f ? 255.0f : a);
    d->vertex_count++;
}

void rs64_quads_quad(Rs64Quads *b, Rs64GfxDraw *d, float x0, float y0, float x1, float y1, float s0, float t0, float s1,
                     float t1, u32 c) {
    rs64_quads_vertex(b, d, x0, y0, s0, t0, c);
    rs64_quads_vertex(b, d, x1, y0, s1, t0, c);
    rs64_quads_vertex(b, d, x1, y1, s1, t1, c);
    rs64_quads_vertex(b, d, x0, y0, s0, t0, c);
    rs64_quads_vertex(b, d, x1, y1, s1, t1, c);
    rs64_quads_vertex(b, d, x0, y1, s0, t1, c);
}

void rs64_quads_rect(Rs64Quads *b, float x0, float y0, float x1, float y1, u32 c) {
    rs64_quads_quad(b, rs64_quads_draw(b, -1), x0, y0, x1, y1, 0, 0, 0, 0, c);
}

void rs64_quads_image(Rs64Quads *b, int texture, float x0, float y0, float x1, float y1, u32 c) {
    const Rs64GfxTexture *t = &b->f->textures[texture];
    rs64_quads_quad(b, rs64_quads_draw(b, texture), x0, y0, x1, y1, 0, 0, t->width, t->height, c);
}
