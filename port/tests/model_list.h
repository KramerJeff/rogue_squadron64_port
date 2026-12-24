#ifndef MODEL_LIST_H
#define MODEL_LIST_H

#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"
#include "../src/gfx/static_model.h"
#include "fixtures.h"

FX_ARENA(0x200000, 0x1000)

static const float ahead_matrix[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
static const float lens_matrix[4][4] = {{1.7f, 0, 0, 0}, {0, -1.7f, 0, 0}, {0, 0, -1.02f, -1}, {0, 0, -20.2f, 0}};

FX_HELPER void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

FX_HELPER void matrix(Gfx **p, int slot, const float m[4][4], u32 flags) {
    u32 *out = (u32 *)arena(slot);
    int i;

    for (i = 0; i < 16; i += 2) {
        s32 a = (s32)(m[i / 4][i % 4] * 65536.0f);
        s32 b = (s32)(m[(i + 1) / 4][(i + 1) % 4] * 65536.0f);
        out[i / 2] = ((u32)a & 0xFFFF0000u) | ((u32)b >> 16);
        out[8 + i / 2] = ((u32)a << 16) | ((u32)b & 0xFFFFu);
    }
    cmd(p, 0x01000040 | (flags << 16), addr32(out));
}

FX_HELPER void light_words(Gfx **p, const Rs64ModelLighting *l) {
    u32 count = rs64_model_light_words(l);
    u32 words[RS64_MODEL_LIGHT_WORDS];
    u32 i;

    memcpy(words, l, sizeof(words));
    for (i = 0; i < count; i++) {
        cmd(p, RS64_MODEL_LIGHT_MARK + i, words[i]);
    }
}

FX_HELPER void view(Gfx **p, s16 x_scale, s16 y_scale, s16 x, s16 y) {
    cmd(p, 0x03800000, 0);
    cmd(p, (u32)(u16)(x_scale * 4) << 16 | (u16)(y_scale * 4), 511u << 16);
    cmd(p, (u32)(u16)(x * 4) << 16 | (u16)(y * 4), 511u << 16);
}

FX_HELPER void picture(Gfx **p, int slot) {
    u16 *img = (u16 *)arena(slot);
    int i;

    for (i = 0; i < 16; i++) {
        put16((u8 *)&img[i], (u16)((i * 0x1A47) | 1));
    }
    gSPTexture((*p)++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, G_ON);
    gDPSetTextureImage((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, addr32(img));
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock((*p)++, G_TX_LOADTILE, 0, 0, 15, 0);
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_RENDERTILE, 0, 0, 2, 0, 0, 2, 0);
    gDPSetTileSize((*p)++, G_TX_RENDERTILE, 0, 0, 3 << 2, 3 << 2);
}

FX_HELPER void triangle_list(Gfx **p, int slot, const Rs64ModelShape *s, u32 first, u32 count) {
    s16 *places = (s16 *)arena(slot);
    u8 *colours = arena(slot + 1);
    u32 i;

    for (i = 0; i < s->vertex_count; i++) {
        places[i * 4] = (s16)s->vertices[i].x;
        places[i * 4 + 1] = (s16)s->vertices[i].y;
        places[i * 4 + 2] = (s16)s->vertices[i].z;
        memcpy(&colours[i * 4], &s->vertices[i].r, 4);
    }
    cmd(p, 0x02000000 | (s->vertex_count * 4 - 1), addr32(colours));
    cmd(p, 0x04000000 | s->vertex_count << 10 | (s->vertex_count * 8 - 1), addr32(places));
    for (i = first; i < first + count; i += 3) {
        const u16 *at = &s->indices[i];
        const Rs64ModelVertex *a = &s->vertices[at[0]];
        const Rs64ModelVertex *b = &s->vertices[at[1]];
        const Rs64ModelVertex *c = &s->vertices[at[2]];

        cmd(p, 0xBF000002, (u32)(at[0] * 5) << 16 | (u32)(at[1] * 5) << 8 | (u32)(at[2] * 5));
        cmd(p, (u32)(at[0] * 4) << 16 | (u32)(at[1] * 4) << 8 | (u32)(at[2] * 4), 0);
        cmd(p, (u32)(u16)(s16)a->s << 16 | (u16)(s16)a->t, (u32)(u16)(s16)b->s << 16 | (u16)(s16)b->t);
        cmd(p, (u32)(u16)(s16)c->s << 16 | (u16)(s16)c->t, 0);
    }
}

#endif
