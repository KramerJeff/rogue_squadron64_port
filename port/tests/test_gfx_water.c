#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"
#include "../src/water.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

FX_ARENA(0x200000, 0x1000)

static Rs64GfxFrame frame;
static u16 map[8];
static const float view_matrix[4][4] = {{1, 0, 0, 0}, {0, 0.5f, 0, 0}, {0, 0, 1, 0}, {-300, -40, -900, 1}};
static const float projection_matrix[4][4] = {{1.5f, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, -1.02f, -1}, {0, 0, -20.2f, 0}};

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static void matrix(Gfx **p, int slot, const float m[4][4], u32 flags) {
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

static void picture(Gfx **p, int number) {
    u16 *img = (u16 *)arena(20 + number);
    char name[32];
    int i;

    for (i = 0; i < 16; i++) {
        img[i] = (u16)(0x0101 * (number + 1));
    }
    snprintf(name, sizeof(name), "data/level/tex/%04d", number);
    rs64_gfx_tag_texture_addr_sized(addr32(img), name, 4, 4);
    gDPSetTextureImage((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, addr32(img));
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock((*p)++, G_TX_LOADTILE, 0, 0, 15, 0);
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_RENDERTILE, 0, 0, 2, 0, 0, 2, 0);
    gDPSetTileSize((*p)++, G_TX_RENDERTILE, 0, 0, 3 << 2, 3 << 2);
}

static void tile(Gfx **p, const u8 *heights, const u8 *colours, int x) {
    u32 *g = (u32 *)*p;
    g[0] = 0x05000000 | (5 << 16);
    g[1] = 0;
    g[2] = addr32((void *)heights);
    g[3] = addr32((void *)colours);
    g[4] = (25 << 16) | 100;
    g[5] = g[6] = 0;
    g[7] = 8 << 5;
    g[8] = (u32)x << 16;
    g[9] = 128;
    *p += 5;
}

static u8 *sea(void) {
    return arena(0) + 8;
}

static void draw(int number, u32 mark, int tiles) {
    Gfx *list = (Gfx *)arena(1);
    Gfx *p = list + 1;
    int i;

    matrix(&p, 2, projection_matrix, G_MTX_PROJECTION | G_MTX_LOAD);
    matrix(&p, 3, view_matrix, G_MTX_LOAD);
    if (mark != 0) {
        cmd(&p, 0x00575403, mark);
    }
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gDPSetCycleType(p++, G_CYC_2CYCLE);
    gSPTexture(p++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    picture(&p, number);
    for (i = 0; i < tiles; i++) {
        tile(&p, sea(), arena(4), i * 512);
    }
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list), &frame);
    check(frame.errors == 0 && frame.draw_count > 0, "the list draws");
}

static u32 waves(int mode, float at) {
    int i;
    rs64_water_set(mode, RS64_SHINE_HIGH);
    for (i = 0; i < 8; i += 2) {
        map[i] = (u16)(i / 2);
    }
    rs64_water_waves(0, sea(), 10, 6.0f, 0.3f, 0.7f, 0.5f);
    rs64_water_origin(12.0f, 34.0f);
    rs64_water_picture_list(0, map, 4, at);
    return rs64_water_mark(3);
}

static void start(void) {
    rs64_water_reset();
    rs64_gfx_clear_texture_tags();
}

static const Rs64GfxDraw *last(void) {
    return &frame.draws[frame.draw_count - 1];
}

TEST(n64_water_is_an_ordinary_draw) {
    start();
    check(waves(RS64_WATER_N64, 1.5f) == 0, "no mark at N64");
    draw(1, 0, 1);
    check(last()->water == RS64_WATER_N64 && last()->texture_count == 2, "the draw is the N64's");
    check(frame.water_view_count == 0, "no view is kept");
}

TEST(the_near_grid_draws_the_smooth_heights) {
    s16 h[25];
    u32 mark;
    start();
    mark = waves(RS64_WATER_SMOOTH, 1.5f);
    rs64_water_tile_heights((const s8 *)sea(), h);
    draw(1, mark, 1);
    checkf(fabsf(frame.vertices[0].y - (0.5f * h[0] - 40) * 2) < 0.01f, "the first corner is at %f, height %d", frame.vertices[0].y, h[0]);
    checkf(fabsf(frame.vertices[2].y - (0.5f * h[6] - 40) * 2) < 0.01f, "the next diagonal is at %f, height %d", frame.vertices[2].y, h[6]);
}

TEST(pictures_fade_without_a_pack) {
    const Rs64GfxDraw *d;
    u32 mark;
    int n;
    start();
    mark = waves(RS64_WATER_SMOOTH, 1.25f);
    draw(1, mark, 1);
    d = last();
    check(d->water == RS64_WATER_SMOOTH && d->water_mix == 0.0f && d->texture[0] == d->texture[1],
          "a picture not seen yet is not faded in");
    for (n = 0; n < 4; n++) {
        draw(n, mark, 1);
    }
    draw(0, mark, 2);
    d = last();
    check(frame.draw_count == 1, "two tiles of one picture are one draw");
    checkf(fabsf(d->water_mix - 0.25f) < 1e-3f, "the mix is %f", d->water_mix);
    check(d->texture_count == 2 && d->texture[0] != d->texture[1], "two pictures are bound");
    if (d->texture[0] != d->texture[1]) {
        u32 one = frame.textures[d->texture[0]].rgba[0];
        u32 two = frame.textures[d->texture[1]].rgba[0];
        draw(1, 0, 1);
        check(frame.textures[last()->texture[0]].rgba[0] == one, "the first is the clock's picture");
        check(last()->water == RS64_WATER_N64, "without the mark the draw is the N64's");
        draw(2, 0, 1);
        check(frame.textures[last()->texture[0]].rgba[0] == two, "the second is the one after");
    }
}

TEST(another_level_forgets_the_pictures) {
    u32 mark;
    start();
    mark = waves(RS64_WATER_SMOOTH, 1.25f);
    draw(1, mark, 1);
    check(last()->texture[0] == last()->texture[1], "the last level's picture 2 is not used");
}

TEST(a_still_picture_is_not_water) {
    u32 mark;
    start();
    mark = waves(RS64_WATER_REAL, 1.25f);
    draw(6, mark, 1);
    check(last()->water == RS64_WATER_N64, "a texture that is not in a list stays as it is");
}

static void back(const Rs64GfxWaterView *w, const Rs64GfxVertex *v, float out[3]) {
    float clip[4] = {v->x, v->y, v->z, v->w};
    int i;
    int j;
    for (j = 0; j < 3; j++) {
        out[j] = 0;
        for (i = 0; i < 4; i++) {
            out[j] += clip[i] * w->inverse[i * 4 + j];
        }
    }
}

TEST(real_water_knows_where_it_is) {
    const Rs64GfxWaterView *w = &frame.water_views[0];
    float at[3];
    u32 mark;
    start();
    mark = waves(RS64_WATER_REAL, 1.25f);
    draw(1, mark, 2);
    check(last()->water == RS64_WATER_REAL && last()->water_view == 0 && frame.water_view_count == 1, "one view for the frame");
    checkf(fabsf(w->eye[0] - 300) < 0.1f && fabsf(w->eye[1] - 80) < 0.1f && fabsf(w->eye[2] - 900) < 0.1f, "the eye is at %f %f %f",
           w->eye[0], w->eye[1], w->eye[2]);
    checkf(fabsf(w->tall - 0.5f) < 1e-4f, "a height counts for %f", w->tall);
    check(w->origin_x == 12.0f && w->origin_z == 34.0f && w->time == 0.5f && w->shine == RS64_SHINE_HIGH && w->level == 3,
          "the game's values are passed on");
    back(w, &frame.vertices[frame.vertex_count - 4], at);
    checkf(fabsf(at[0] - 1024) < 0.1f && fabsf(at[2] - 512) < 0.1f, "a corner of the second tile is at %f %f", at[0], at[2]);
}

int main(void) {
    rs64_gfx_texture_tags_enable(1);
    return rs64_test_run();
}
