#include <stdint.h>
#include <string.h>

#include "gfx.h"
#include "../widescreen.h"

#define OP_SPRITE 0xBD
#define SPRITE_TURN 1
#define SPRITE_MIRROR_S 2
#define SPRITE_MIRROR_T 4
#define SPRITE_ST_OFFSET 0.5f
#define OP_TEXRECT 0xE4
#define OP_TEXRECTFLIP 0xE5
#define OP_FILLRECT 0xF6
#define WIDE_REACH 4096.0f

typedef struct {
    float x, y, z, w, s, t;
} Corner;

static u32 bits(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

static u32 cycle(const Rs64GfxState *s) {
    return s->draw.othermode_h & (3u << G_MDSFT_CYCLETYPE);
}

static void put(Rs64GfxVertex *v, const Corner *c, const u8 rgba[4]) {
    v->x = c->x;
    v->y = c->y;
    v->z = c->z;
    v->w = c->w;
    v->s = c->s;
    v->t = c->t;
    v->r = rgba[0];
    v->g = rgba[1];
    v->b = rgba[2];
    v->a = rgba[3];
}

static void quad(Rs64GfxFrame *f, const Rs64GfxDraw *proto, const Corner c[4], const u8 rgba[4]) {
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    Rs64GfxDraw *d = rs64_gfx_open_draw(f, proto);
    Rs64GfxVertex *v = rs64_gfx_frame_add_vertices(f, 6);
    int i;

    for (i = 0; i < 6; i++) {
        put(&v[i], &c[order[i]], rgba);
    }
    d->vertex_count += 6;
}

static void screen_quad(Rs64GfxFrame *f, const Rs64GfxDraw *proto, float x0, float y0, float x1, float y1,
                        float s0, float t0, float s1, float t1, int flip, const u8 rgba[4]) {
    Corner c[4] = {
        {x0, y0, 0, 1, s0, t0},
        {x1, y0, 0, 1, flip ? s0 : s1, flip ? t1 : t0},
        {x1, y1, 0, 1, s1, t1},
        {x0, y1, 0, 1, flip ? s1 : s0, flip ? t0 : t1},
    };
    quad(f, proto, c, rgba);
}

static void bind_tile(Rs64GfxFrame *f, const Rs64GfxState *s, Rs64GfxDraw *d, int tile) {
    int n = cycle(s) == G_CYC_2CYCLE ? 2 : 1;
    int i;

    d->texture_count = n;
    for (i = 0; i < 2; i++) {
        rs64_gfx_bind_unit(f, d, i, i < n ? (tile + i) & 7 : -1);
    }
}

static void unbind(Rs64GfxDraw *d) {
    d->texture_count = 0;
    rs64_gfx_bind_unit(NULL, d, 0, -1);
    rs64_gfx_bind_unit(NULL, d, 1, -1);
}

static void fill_colour(const Rs64GfxState *s, u8 rgba[4]) {
    u32 c = s->draw.fill_color;
    u32 v;

    if (cycle(s) != G_CYC_FILL) {
        memset(rgba, 0xFF, 4);
        return;
    }
    if (s->cimg_siz == G_IM_SIZ_32b) {
        rgba[0] = (u8)(c >> 24);
        rgba[1] = (u8)(c >> 16);
        rgba[2] = (u8)(c >> 8);
        rgba[3] = (u8)c;
        return;
    }
    v = c >> 16;
    rgba[0] = (u8)((((v >> 11) & 31) << 3) | (((v >> 11) & 31) >> 2));
    rgba[1] = (u8)((((v >> 6) & 31) << 3) | (((v >> 6) & 31) >> 2));
    rgba[2] = (u8)((((v >> 1) & 31) << 3) | (((v >> 1) & 31) >> 2));
    rgba[3] = (v & 1) ? 255 : 0;
}

static int inclusive(const Rs64GfxState *s) {
    return cycle(s) == G_CYC_FILL || cycle(s) == G_CYC_COPY;
}

static void fill_rect(Rs64GfxFrame *f, const Rs64GfxState *s, u32 w0, u32 w1) {
    Rs64GfxDraw proto = s->draw;
    float extra = inclusive(s) ? 1.0f : 0.0f;
    u8 rgba[4];
    float x0 = (float)bits(w1, 14, 10);
    float x1 = bits(w0, 14, 10) + extra;

    proto.screen_space = 1;
    proto.st_in_texels = 0;
    unbind(&proto);
    fill_colour(s, rgba);
    if (s->draw.wide && s->cimg_width != 0 && x0 <= 1.0f) {
        x0 = -WIDE_REACH;
    }
    if (s->draw.wide && s->cimg_width != 0 && x1 >= (float)s->cimg_width - 1.0f) {
        x1 = (float)s->cimg_width + WIDE_REACH;
    }
    screen_quad(f, &proto, x0, (float)bits(w1, 2, 10), x1, bits(w0, 2, 10) + extra, 0, 0, 0, 0, 0, rgba);
}

static void show_picture_sides(const Rs64GfxPictureView *p, float width, float dsdx, float *x0, float *x1, float *s0) {
    float reach = width * (rs64_widescreen_wide_scale() - 1.0f) / 2.0f;
    float left = *x0 - (*s0 + p->side) / dsdx;
    float right = *x0 + (p->tile_width - *s0 + p->side) / dsdx;

    left = left > -reach ? left : -reach;
    right = right < width + reach ? right : width + reach;
    if (p->last && *x1 >= width - 1.0f && right > *x1) {
        *x1 = right;
    }
    if (p->first && *x0 <= 0.0f && left < *x0) {
        *s0 -= (*x0 - left) * dsdx;
        *x0 = left;
    }
}

static void texture_rect(Rs64GfxFrame *f, const Rs64GfxState *s, const Gfx *cmd, int flip) {
    static const u8 white[4] = {255, 255, 255, 255};
    u32 w0 = cmd[0].words.w0;
    u32 w1 = cmd[0].words.w1;
    u32 h0 = cmd[1].words.w0;
    u32 h1 = cmd[1].words.w1;
    float extra = inclusive(s) ? 1.0f : 0.0f;
    float x0 = bits(w1, 12, 12) / 4.0f;
    float y0 = bits(w1, 0, 12) / 4.0f;
    float x1 = bits(w0, 12, 12) / 4.0f + extra;
    float y1 = bits(w0, 0, 12) / 4.0f + extra;
    float s0 = (s16)bits(h0, 16, 16) / 32.0f;
    float t0 = (s16)bits(h0, 0, 16) / 32.0f;
    float dsdx = (s16)bits(h1, 16, 16) / 1024.0f;
    float dtdy = (s16)bits(h1, 0, 16) / 1024.0f;
    Rs64GfxDraw proto = s->draw;
    Rs64GfxPictureView picture;
    int tile = (int)bits(w1, 24, 3);
    float span_s;
    float span_t;

    if (cycle(s) == G_CYC_COPY) {
        dsdx /= 4.0f;
    }
    if (s->draw.stretch && x0 < 1.0f) {
        x0 = 0.0f;
    }
    bind_tile(f, s, &proto, tile);
    if (!flip && dsdx > 0.0f && rs64_widescreen_wide_scale() > 1.0f &&
        rs64_gfx_picture_view(f, tile, proto.texture[0], &picture)) {
        proto.wide = 1;
        show_picture_sides(&picture, (float)s->cimg_width, dsdx, &x0, &x1, &s0);
    }
    span_s = (flip ? y1 - y0 : x1 - x0) * dsdx;
    span_t = (flip ? x1 - x0 : y1 - y0) * dtdy;
    proto.screen_space = 1;
    proto.st_in_texels = 1;
    screen_quad(f, &proto, x0, y0, x1, y1, s0, t0, s0 + span_s, t0 + span_t, flip, white);
}

static void sprite_registers(Rs64GfxState *s, u32 colour, u32 fog, const float c[4]) {
    s->draw.prim_color = colour;
    s->draw.prim_lod_min = 0;
    s->draw.prim_lod_frac = 0;
    if (s->draw.geometry_mode & G_FOG) {
        s->draw.fog_color = (fog & 0xFFFFFF00) | rs64_gfx_fog_alpha(s, c[2], c[3]);
    }
    s->draw_clean = 0;
}

static void sprite(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    u32 w0 = cmd[0].words.w0;
    u32 colour = cmd[0].words.w1;
    u32 size = cmd[1].words.w1;
    u32 lut = cmd[2].words.w0;
    float c[4];
    float sx;
    float sy;
    float hw;
    float hh;
    int turn = (w0 & SPRITE_TURN) != 0;
    float width = bits(lut, 16, 16) / 32.0f;
    float height = bits(lut, 0, 16) / 32.0f;
    float s0 = (w0 & SPRITE_MIRROR_S ? width : 0.0f) - SPRITE_ST_OFFSET;
    float t0 = (w0 & SPRITE_MIRROR_T ? height : 0.0f) - SPRITE_ST_OFFSET;
    float s1 = (w0 & SPRITE_MIRROR_S ? 0.0f : width) - SPRITE_ST_OFFSET;
    float t1 = (w0 & SPRITE_MIRROR_T ? 0.0f : height) - SPRITE_ST_OFFSET;
    u8 rgba[4] = {(u8)(colour >> 24), (u8)(colour >> 16), (u8)(colour >> 8), (u8)colour};
    Rs64GfxDraw proto;

    if (bits(w0, 8, 8) % 5 != 0 || !rs64_gfx_slot_clip((int)(bits(w0, 8, 8) / 5), c)) {
        rs64_gfx_error(f, "sprite uses a vertex slot that is not loaded", OP_SPRITE, w0);
        return;
    }
    rs64_gfx_projection_scale(&sx, &sy);
    hw = bits(size, turn ? 0 : 16, 16) / 2.0f * sx;
    hh = bits(size, turn ? 16 : 0, 16) / 2.0f * sy;
    sprite_registers(s, colour, cmd[1].words.w0, c);
    rs64_gfx_bind_textures(f, s);
    proto = s->draw;
    proto.st_in_texels = 1;
    {
        Corner q[4] = {
            {c[0] - hw, c[1] - hh, c[2], c[3], s0, t0},
            {c[0] + hw, c[1] - hh, c[2], c[3], turn ? s0 : s1, turn ? t1 : t0},
            {c[0] + hw, c[1] + hh, c[2], c[3], s1, t1},
            {c[0] - hw, c[1] + hh, c[2], c[3], turn ? s1 : s0, turn ? t0 : t1},
        };
        quad(f, &proto, q, rgba);
    }
}

int rs64_gfx_rect_command(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    u32 w0 = cmd->words.w0;
    u32 op = w0 >> 24;

    switch (op) {
        case OP_FILLRECT:
            fill_rect(f, s, w0, cmd->words.w1);
            return 1;
        case OP_TEXRECT:
        case OP_TEXRECTFLIP:
            if (!rs64_gfx_inline_fits(f, cmd, 2, op)) {
                return 1;
            }
            texture_rect(f, s, cmd, op == OP_TEXRECTFLIP);
            return 2;
        case OP_SPRITE:
            if (!rs64_gfx_inline_fits(f, cmd, 3, op)) {
                return 1;
            }
            sprite(f, s, cmd);
            return 3;
        default:
            return 0;
    }
}
