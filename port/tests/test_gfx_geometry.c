#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

typedef struct {
    s16 x, y, z, w;
} TestVtx;

#include "rs64_test.h"
#include "fixtures.h"

FX_ARENA(0x200000, 0x1000)

static void encode_mtx(u32 *out, float m[4][4]) {
    int i;
    for (i = 0; i < 16; i += 2) {
        s32 a = (s32)(m[i / 4][i % 4] * 65536.0f);
        s32 b = (s32)(m[(i + 1) / 4][(i + 1) % 4] * 65536.0f);
        out[i / 2] = ((u32)a & 0xFFFF0000u) | ((u32)b >> 16);
        out[8 + i / 2] = ((u32)a << 16) | ((u32)b & 0xFFFFu);
    }
}

static u32 *identity(int slot) {
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    u32 *p = (u32 *)arena(slot);
    encode_mtx(p, m);
    return p;
}

static u32 *translate_x(int slot, float x) {
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {x, 0, 0, 1}};
    u32 *p = (u32 *)arena(slot);
    encode_mtx(p, m);
    return p;
}

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static void matrix(Gfx **p, u32 *m, u32 flags) {
    cmd(p, 0x01000040 | (flags << 16), addr32(m));
}

static void vertices(Gfx **p, TestVtx *v, u32 count) {
    cmd(p, 0x04000000 | (((count << 10) | (((count * 8 + 0xF) & 0xFFF0) - 1)) & 0xFFFF), addr32(v));
}

static void colours(Gfx **p, u8 *block, u32 count) {
    cmd(p, 0x02000000 | ((((count * 4) + 0xF) & 0xFFF0) - 1), addr32(block));
}

static void tri(Gfx **p, int a, int b, int c, u32 offsets) {
    cmd(p, 0xBF000000, ((a * 5) << 24) | ((a * 5) << 16) | ((b * 5) << 8) | (c * 5));
    cmd(p, offsets, 0);
}

static TestVtx *three_vertices(int slot) {
    TestVtx *v = (TestVtx *)arena(slot);
    v[0].x = 100;
    v[0].y = 200;
    v[0].z = 300;
    v[1].x = -50;
    v[1].y = 25;
    v[1].z = 0;
    v[2].x = 7;
    v[2].y = -8;
    v[2].z = 9;
    v[3].x = 1;
    v[3].y = 2;
    v[3].z = 3;
    return v;
}

static u8 *four_colours(int slot) {
    static const u8 rgba[16] = {255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 64, 10, 20, 30, 40};
    u8 *c = arena(slot);
    memcpy(c, rgba, sizeof(rgba));
    return c;
}

static void begin(Gfx **p, int listSlot, Gfx **list) {
    *list = (Gfx *)arena(listSlot);
    *p = *list + 1;
    matrix(p, identity(10), G_MTX_PROJECTION | G_MTX_LOAD);
    matrix(p, identity(11), G_MTX_LOAD);
}

static void run(Gfx *list, Rs64GfxFrame *f) {
    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(addr32(list), f);
}

static Rs64GfxFrame frame;

TEST(identity_triangle_passes_through) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(0);
    u8 *c = four_colours(1);
    Rs64GfxVertex *o;

    begin(&p, 2, &list);
    colours(&p, c, 4);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, (0 << 16) | (4 << 8) | 8);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "identity: no errors");
    check(f->vertex_count == 3 && f->draw_count == 1, "identity: one draw of three vertices");
    if (f->vertex_count < 3) {
        return;
    }
    o = f->vertices;
    check(near(o[0].x, 100, 0.001f) && near(o[0].y, 200, 0.001f) && near(o[0].z, 300, 0.001f) && near(o[0].w, 1, 0.001f), "identity: first position");
    check(near(o[1].x, -50, 0.001f) && near(o[1].y, 25, 0.001f) && near(o[1].z, 0, 0.001f), "identity: second position");
    check(near(o[2].x, 7, 0.001f) && near(o[2].y, -8, 0.001f) && near(o[2].z, 9, 0.001f), "identity: third position");
    check(o[0].r == 255 && o[0].g == 0 && o[0].b == 0 && o[0].a == 255, "identity: first colour");
    check(o[1].g == 255 && o[1].a == 128, "identity: second colour");
    check(o[2].b == 255 && o[2].a == 64, "identity: third colour");
    check(f->draws[0].first_vertex == 0 && f->draws[0].vertex_count == 3, "identity: draw range");
}

TEST(matrix_mul_then_load) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(3);
    u8 *c = four_colours(4);

    begin(&p, 5, &list);
    colours(&p, c, 4);
    matrix(&p, translate_x(12, 10.0f), G_MTX_PUSH);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, 0);
    matrix(&p, identity(13), G_MTX_LOAD);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, 0);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "mul: no errors");
    check(f->vertex_count == 6, "mul: two triangles");
    if (f->vertex_count < 6) {
        return;
    }
    check(near(f->vertices[0].x, 110, 0.001f), "mul: first triangle shifted by 10");
    check(near(f->vertices[3].x, 100, 0.001f), "mul: triangle after a load is not shifted");
}

TEST(task_start_empties_matrix_stack) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    int i;

    rs64_gfx_task_begin();
    begin(&p, 6, &list);
    for (i = 0; i < 11; i++) {
        matrix(&p, identity(12), G_MTX_PUSH);
    }
    gSPEndDisplayList(p++);
    run(list, f);
    check(f->errors == 1, "stack: the eleventh push is reported");

    rs64_gfx_task_begin();
    begin(&p, 6, &list);
    matrix(&p, identity(12), G_MTX_PUSH);
    gSPEndDisplayList(p++);
    run(list, f);
    check(f->errors == 0, "stack: a new task starts with an empty stack");
}

TEST(task_start_clears_segments) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    Gfx *seg = (Gfx *)arena(13);
    u32 number = 6;

    gSPEndDisplayList(seg + 1);
    rs64_gfx_task_begin();
    while (number < 15 && rs64_gfx_resolve(number << 24) != NULL) {
        number++;
    }
    rs64_gfx_segment_set((int)number, addr32(seg));
    check(rs64_gfx_resolve(number << 24) == seg, "segments: the segment leads to its list while set");
    rs64_gfx_task_begin();
    begin(&p, 6, &list);
    gSPDisplayList(p++, number << 24);
    gSPEndDisplayList(p++);
    run(list, f);
    check(f->errors == 1, "segments: a segment set by an earlier task is unset");
}

TEST(tri2_inline_data) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(6);
    u8 *c = four_colours(7);
    Rs64GfxVertex *o;

    begin(&p, 8, &list);
    colours(&p, c, 4);
    vertices(&p, v, 4);
    cmd(&p, 0xB4000006, (15 << 24) | (0 << 16) | (5 << 8) | 10);
    cmd(&p, (12 << 24) | (0 << 16) | (4 << 8) | 8, 0);
    cmd(&p, 0x00000000, 0x10000000);
    cmd(&p, 0x10001000, 0x00001000);
    gDPSetEnvColor(p++, 1, 2, 3, 4);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "tri2: no errors");
    check(f->vertex_count == 6, "tri2: two triangles");
    check(rs64_gfx_debug_state()->draw.env_color == 0x01020304, "tri2: command after the inline data runs");
    if (f->vertex_count < 6) {
        return;
    }
    o = f->vertices;
    check(near(o[0].s, 0, 0.001f) && near(o[0].t, 0, 0.001f), "tri2: first corner texture");
    check(near(o[1].s, 0x1000, 0.001f) && near(o[1].t, 0, 0.001f), "tri2: second corner texture");
    check(near(o[2].s, 0x1000, 0.001f) && near(o[2].t, 0x1000, 0.001f), "tri2: third corner texture");
    check(near(o[3].x, 100, 0.001f) && near(o[4].x, 7, 0.001f) && near(o[5].x, 1, 0.001f), "tri2: second triangle is 1-3-4");
    check(near(o[5].s, 0, 0.001f) && near(o[5].t, 0x1000, 0.001f), "tri2: fourth corner texture");
    check(o[5].r == 10 && o[5].a == 40, "tri2: fourth corner colour");
}

TEST(viewport_recorded) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(9);
    u8 *c = four_colours(14);
    const Rs64GfxDraw *d;

    begin(&p, 15, &list);
    cmd(&p, 0x03800000, 0);
    cmd(&p, (640 << 16) | 480, (0x1FF << 16) | 0);
    cmd(&p, (640 << 16) | 480, (0x1FF << 16) | 0);
    colours(&p, c, 4);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, 0);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "viewport: no errors");
    check(f->draw_count == 1, "viewport: one draw");
    if (f->draw_count < 1) {
        return;
    }
    d = &f->draws[0];
    check(near(d->viewport_scale[0], 160, 0.001f) && near(d->viewport_scale[1], 120, 0.001f), "viewport: scale in pixels");
    check(near(d->viewport_trans[0], 160, 0.001f) && near(d->viewport_trans[1], 120, 0.001f), "viewport: centre in pixels");
    check(near(d->viewport_scale[2], 0x1FF, 0.001f) && near(d->viewport_trans[2], 0x1FF, 0.001f), "viewport: depth");
}

TEST(state_change_splits_draws) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(16);
    u8 *c = four_colours(17);

    begin(&p, 18, &list);
    colours(&p, c, 4);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, 0);
    tri(&p, 2, 1, 0, 0);
    gDPSetPrimColor(p++, 0, 0, 9, 9, 9, 9);
    tri(&p, 0, 1, 2, 0);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0, "split: no errors");
    check(f->draw_count == 2, "split: two draws");
    if (f->draw_count < 2) {
        return;
    }
    check(f->draws[0].vertex_count == 6 && f->draws[1].first_vertex == 6 && f->draws[1].vertex_count == 3,
          "split: draw ranges");
    check(f->draws[1].prim_color == 0x09090909, "split: second draw has the new prim colour");
}

TEST(unloaded_slot_is_reported) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    TestVtx *v = three_vertices(19);
    u8 *c = four_colours(20);

    begin(&p, 21, &list);
    colours(&p, c, 4);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 7, 0);
    tri(&p, 0, 1, 2, 0);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 1, "slot: one error");
    check(f->vertex_count == 3, "slot: the good triangle is still drawn");
}

TEST(blocks_past_memory_end_are_rejected) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;
    u8 *end = rs64_rdram_end();
    u8 *c = four_colours(22);

    begin(&p, 23, &list);
    colours(&p, c, 4);
    vertices(&p, (TestVtx *)(end - 8), 3);
    matrix(&p, (u32 *)(end - 32), G_MTX_LOAD);
    colours(&p, end - 4, 4);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 3, "range: three errors");
    check(f->vertex_count == 0, "range: nothing drawn");
}

TEST(sprite_inline_data_is_skipped) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;

    begin(&p, 24, &list);
    vertices(&p, three_vertices(25), 3);
    cmd(&p, 0xBD000503, 0xD7DDEDFF);
    cmd(&p, 0xFFFFFF00, 0x00590059);
    cmd(&p, 0x02000200, 0x00000000);
    gDPSetEnvColor(p++, 5, 6, 7, 8);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->errors == 0 && f->unknown == 0, "sprite: inline slots are not commands");
    check(rs64_gfx_debug_state()->draw.env_color == 0x05060708, "sprite: command after it runs");
}

static TestVtx *square(int slot) {
    TestVtx *v = (TestVtx *)arena(slot);
    v[1].x = 100;
    v[2].y = 100;
    v[3].x = 100;
    v[3].y = 100;
    return v;
}

static void cull_list(Rs64GfxFrame *f, u32 mode) {
    Gfx *list, *p;

    begin(&p, 26, &list);
    colours(&p, four_colours(27), 4);
    vertices(&p, square(28), 4);
    gSPClearGeometryMode(p++, G_CULL_BOTH);
    gSPSetGeometryMode(p++, mode);
    tri(&p, 0, 1, 2, 0);
    tri(&p, 0, 2, 1, 0);
    gSPEndDisplayList(p++);
    run(list, f);
}

TEST(back_faces_are_culled) {
    Rs64GfxFrame *f = &frame;
    cull_list(f, G_CULL_BACK);
    check(f->errors == 0, "cull back: no errors");
    check(f->vertex_count == 3, "cull back: only the clockwise triangle is drawn");
    if (f->vertex_count == 3) {
        check(near(f->vertices[1].y, 100, 0.001f) && near(f->vertices[2].x, 100, 0.001f), "cull back: the drawn one is 0-2-1");
    }
}

TEST(front_bit_leaves_back_culling_alone) {
    Rs64GfxFrame *f = &frame;
    cull_list(f, G_CULL_BOTH);
    check(f->vertex_count == 3, "cull both bits: only the clockwise triangle is drawn");
    if (f->vertex_count == 3) {
        check(near(f->vertices[1].y, 100, 0.001f) && near(f->vertices[2].x, 100, 0.001f), "cull both bits: the drawn one is 0-2-1");
    }
}

TEST(front_bit_alone_culls_nothing) {
    Rs64GfxFrame *f = &frame;
    cull_list(f, G_CULL_FRONT);
    check(f->vertex_count == 6, "cull front bit alone: both triangles are drawn");
}

TEST(no_cull_draws_both) {
    Rs64GfxFrame *f = &frame;
    cull_list(f, 0);
    check(f->vertex_count == 6, "no cull: both triangles are drawn");
}

TEST(quads_cull_each_half) {
    Rs64GfxFrame *f = &frame;
    Gfx *list, *p;

    begin(&p, 29, &list);
    colours(&p, four_colours(30), 4);
    vertices(&p, square(31), 4);
    gSPSetGeometryMode(p++, G_CULL_BACK);
    cmd(&p, 0xB4000004, (2 * 5 << 24) | (0 << 16) | (1 * 5 << 8) | (3 * 5));
    cmd(&p, 0, 0);
    cmd(&p, 0xB4000004, (1 * 5 << 24) | (0 << 16) | (2 * 5 << 8) | (3 * 5));
    cmd(&p, 0, 0);
    gSPEndDisplayList(p++);
    run(list, f);

    check(f->vertex_count == 6, "cull quad: the clockwise quad is drawn and the counter-clockwise one is not");
    if (f->vertex_count == 6) {
        check(near(f->vertices[1].y, 100, 0.001f) && near(f->vertices[5].x, 100, 0.001f), "cull quad: the drawn one is 0-2-3-1");
    }
}

typedef struct {
    s16 x, y, z;
    u8 lod[5];
    u8 shift;
    u16 blend[5];
    u16 n;
    s16 step;
    s8 *heights;
    u8 *colours;
    u16 flags;
} TestCell;

static int is_flat(const TestCell *m) {
    return m->lod[0] == 2 && m->blend[0] == 0 && m->lod[1] == 2 && m->lod[2] == 2 && m->lod[3] == 2 &&
           m->lod[4] == m->lod[0] && (m->blend[1] | m->blend[2] | m->blend[3] | m->blend[4]) == 0;
}

static void trigen(Gfx **p, const TestCell *m, u16 lut) {
    u32 *g = (u32 *)*p;
    if (is_flat(m)) {
        s8 *st = m->heights;
        s32 b = (u8)m->n;
        u8 *c = m->colours;
        g[0] = 0x05000000 | (b << 16) | ((m->flags & 1) ? 0x300 : 0x200);
        g[1] = ((u32)(s32)st[0] << 20) | (((u32)(s32)st[4] << 4) & 0xFFFF);
        g[2] = ((u32)(s32)st[0x14] << 20) | (((u32)(s32)st[0x18] << 4) & 0xFFFF);
        g[3] = ((u32)c[0] << 24) | (c[1] << 16) | (c[2] << 8) | c[3];
        g[4] = ((u32)c[0x10] << 24) | (c[0x11] << 16) | (c[0x12] << 8) | c[0x13];
        g[5] = ((u32)c[0x50] << 24) | (c[0x51] << 16) | (c[0x52] << 8) | c[0x53];
        g[6] = ((u32)c[0x60] << 24) | (c[0x61] << 16) | (c[0x62] << 8) | c[0x63];
        g[7] = ((lut - 1) << 5) & 0xFFFF;
        g[8] = ((u32)(u16)m->x << 16) | (u16)m->y;
        g[9] = ((u32)(u16)m->z << 16) | ((m->step * 4) & 0xFFFF);
    } else {
        s32 t = m->n;
        s32 sh = m->shift;
        g[0] = 0x05000000 | ((t & 0xFF) << 16) | ((sh & 0xF) << 12) | ((m->flags & 1) << 8) | m->lod[0];
        g[1] = ((u32)m->lod[1] << 24) | (m->lod[2] << 16) | (m->lod[3] << 8) | m->lod[4];
        g[2] = addr32(m->heights);
        g[3] = addr32(m->colours);
        g[4] = ((u32)(t * t) << 16) | (((((t - 1) >> sh) + 1) * (((t - 1) >> sh) + 1) * 4) & 0xFFFF);
        g[5] = ((u32)m->blend[0] << 16) | m->blend[1];
        g[6] = ((u32)m->blend[2] << 16) | m->blend[3];
        g[7] = ((u32)m->blend[4] << 16) | (t > 1 ? ((((lut - 1) << (m->lod[0] + 5)) / (t - 1)) & 0xFFFF) : 0);
        g[8] = ((u32)(u16)m->x << 16) | (u16)m->y;
        g[9] = ((u32)(u16)m->z << 16) | ((m->step << m->lod[0]) & 0xFFFF);
    }
    *p += 5;
}

static int height_at(int k) {
    return (k * k * 3) % 61 - 30;
}

static s8 *grid_heights(int slot) {
    s8 *h = (s8 *)arena(slot);
    int k;
    for (k = 0; k < 25; k++) {
        h[k] = (s8)height_at(k);
    }
    return h;
}

static u8 *grid_colours(int slot) {
    u8 *c = arena(slot);
    int k;
    for (k = 0; k < 25; k++) {
        c[k * 4 + 0] = (u8)k;
        c[k * 4 + 1] = (u8)(2 * k);
        c[k * 4 + 2] = (u8)(3 * k);
        c[k * 4 + 3] = (u8)(200 + k);
    }
    return c;
}

static TestCell cell(s8 *h, u8 *c, u8 lod) {
    TestCell m;
    memset(&m, 0, sizeof(m));
    m.x = 1000;
    m.y = 3;
    m.z = 2000;
    memset(m.lod, lod, sizeof(m.lod));
    m.n = 5;
    m.step = 128;
    m.heights = h;
    m.colours = c;
    return m;
}

static void trigen_list(Rs64GfxFrame *f, const TestCell *m, int listSlot) {
    Gfx *list, *p;

    begin(&p, listSlot, &list);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    trigen(&p, m, 32);
    gDPSetEnvColor(p++, 1, 2, 3, 4);
    gSPEndDisplayList(p++);
    run(list, f);
}

static const Rs64GfxVertex *vertex_at(Rs64GfxFrame *f, float x, float z) {
    u32 i;
    for (i = 0; i < f->vertex_count; i++) {
        if (near(f->vertices[i].x, x, 0.001f) && near(f->vertices[i].z, z, 0.001f)) {
            return &f->vertices[i];
        }
    }
    return NULL;
}

static int is_grid_vertex(const Rs64GfxVertex *v, int gx, int gz, float y, float s, float t, int k) {
    return near(v->x, 1000 + gx * 128, 0.001f) && near(v->z, 2000 + gz * 128, 0.001f) && near(v->y, y, 0.001f) && near(v->w, 1, 0.001f) &&
           near(v->s, s, 0.001f) && near(v->t, t, 0.001f) && v->r == k && v->g == 2 * k && v->b == 3 * k && v->a == 200 + k;
}

TEST(trigen_full_detail_draws_every_quad) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(32), grid_colours(33), 0);
    const Rs64GfxVertex *o;

    trigen_list(f, &m, 34);
    check(f->errors == 0 && f->unknown == 0, "trigen full: no errors");
    check(rs64_gfx_debug_state()->draw.env_color == 0x01020304, "trigen full: the command takes five slots");
    check(rs64_gfx_op_handled(0x05), "trigen full: 0x05 is handled");
    check(f->vertex_count == 96, "trigen full: 4 by 4 quads, two triangles each");
    if (f->vertex_count != 96) {
        return;
    }
    o = f->vertices;
    check(f->draws[f->draw_count - 1].st_in_texels == 1, "trigen full: texture coordinates are texels");
    check(is_grid_vertex(&o[0], 0, 0, 3 + 16 * height_at(0), 0, 31, 0), "trigen full: first corner");
    check(is_grid_vertex(&o[1], 1, 0, 3 + 16 * height_at(1), 7.75f, 31, 1), "trigen full: second corner along x");
    check(is_grid_vertex(&o[2], 1, 1, 3 + 16 * height_at(6), 7.75f, 23.25f, 6), "trigen full: diagonal corner");
    check(is_grid_vertex(&o[3], 0, 0, 3 + 16 * height_at(0), 0, 31, 0), "trigen full: second triangle first corner");
    check(is_grid_vertex(&o[4], 1, 1, 3 + 16 * height_at(6), 7.75f, 23.25f, 6), "trigen full: second triangle second corner");
    check(is_grid_vertex(&o[5], 0, 1, 3 + 16 * height_at(5), 0, 23.25f, 5), "trigen full: second triangle third corner");
    check(is_grid_vertex(&o[6], 1, 0, 3 + 16 * height_at(1), 7.75f, 31, 1), "trigen full: next quad along x");
    check(is_grid_vertex(&o[95], 3, 4, 3 + 16 * height_at(23), 23.25f, 0, 23), "trigen full: last corner");
}

TEST(trigen_coarsest_draws_one_quad) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(35), grid_colours(36), 2);
    const Rs64GfxVertex *o;

    m.blend[0] = 1;
    trigen_list(f, &m, 37);
    check(f->errors == 0, "trigen coarse: no errors");
    check(f->vertex_count == 6, "trigen coarse: one quad");
    if (f->vertex_count != 6) {
        return;
    }
    o = f->vertices;
    check(is_grid_vertex(&o[0], 0, 0, 3 + 16 * height_at(0), 0, 31, 0), "trigen coarse: first corner");
    check(is_grid_vertex(&o[1], 4, 0, 3 + 16 * height_at(4), 31, 31, 4), "trigen coarse: x corner");
    check(is_grid_vertex(&o[2], 4, 4, 3 + 16 * height_at(24), 31, 0, 24), "trigen coarse: far corner");
    check(is_grid_vertex(&o[5], 0, 4, 3 + 16 * height_at(20), 0, 0, 20), "trigen coarse: z corner");
}

TEST(trigen_flat_form_matches_coarsest) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(38), grid_colours(39), 2);
    const Rs64GfxVertex *o;

    trigen_list(f, &m, 40);
    check(f->errors == 0 && f->unknown == 0, "trigen flat: no errors");
    check(rs64_gfx_debug_state()->draw.env_color == 0x01020304, "trigen flat: the command takes five slots");
    check(f->vertex_count == 6, "trigen flat: one quad");
    if (f->vertex_count != 6) {
        return;
    }
    o = f->vertices;
    check(is_grid_vertex(&o[0], 0, 0, 3 + 16 * height_at(0), 0, 31, 0), "trigen flat: first corner");
    check(is_grid_vertex(&o[1], 4, 0, 3 + 16 * height_at(4), 31, 31, 4), "trigen flat: x corner");
    check(is_grid_vertex(&o[2], 4, 4, 3 + 16 * height_at(24), 31, 0, 24), "trigen flat: far corner");
    check(is_grid_vertex(&o[5], 0, 4, 3 + 16 * height_at(20), 0, 0, 20), "trigen flat: z corner");
}

TEST(trigen_coarse_edge_follows_its_neighbour) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(41), grid_colours(42), 1);
    const Rs64GfxVertex *v;

    m.lod[1] = 2;
    trigen_list(f, &m, 43);
    check(f->errors == 0, "trigen edge: no errors");
    check(f->vertex_count == 24, "trigen edge: 2 by 2 quads");
    v = vertex_at(f, 1000, 2256);
    check(v != NULL && near(v->y, 3 + 16 * (height_at(0) + height_at(20)) / 2.0f, 0.001f),
          "trigen edge: the coarse edge's middle lies on the line between its ends");
    v = vertex_at(f, 1512, 2256);
    check(v != NULL && near(v->y, 3 + 16 * height_at(14), 0.001f), "trigen edge: the opposite edge keeps its height");
    v = vertex_at(f, 1256, 2256);
    check(v != NULL && near(v->y, 3 + 16 * height_at(12), 0.001f) && near(v->s, 15.5f, 0.001f) && near(v->t, 15.5f, 0.001f),
          "trigen edge: the middle keeps its height");
}

TEST(trigen_blend_morphs_toward_the_coarser_level) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(44), grid_colours(45), 1);
    const Rs64GfxVertex *v;
    float coarse;

    m.blend[0] = 0x8000;
    m.blend[3] = 0x4000;
    trigen_list(f, &m, 46);
    check(f->errors == 0, "trigen blend: no errors");
    v = vertex_at(f, 1256, 2256);
    coarse = (height_at(0) + height_at(24)) / 2.0f;
    check(v != NULL && near(v->y, 3 + 16 * (height_at(12) + (coarse - height_at(12)) * 0.5f), 0.001f),
          "trigen blend: the middle moves half way to the diagonal");
    v = vertex_at(f, 1256, 2000);
    coarse = (height_at(0) + height_at(4)) / 2.0f;
    check(v != NULL && near(v->y, 3 + 16 * (height_at(2) + (coarse - height_at(2)) * 0.25f), 0.001f),
          "trigen blend: an edge uses its own blend");
    v = vertex_at(f, 1000, 2256);
    check(v != NULL && near(v->y, 3 + 16 * height_at(10), 0.001f), "trigen blend: an edge with no blend keeps its height");
    v = vertex_at(f, 1512, 2512);
    check(v != NULL && near(v->y, 3 + 16 * height_at(24), 0.001f), "trigen blend: corners never move");
}

TEST(trigen_faces_up_in_a_y_down_world) {
    Rs64GfxFrame *f = &frame;
    float down[4][4] = {{1, 0, 0, 0}, {0, 0, 1, 1}, {0, -1, 0, 0}, {0, 0, 0, 1000}};
    TestCell m = cell(grid_heights(73), grid_colours(74), 0);
    u32 *view = (u32 *)arena(75);
    Gfx *list, *p;

    memset(m.heights, 0, 25);
    encode_mtx(view, down);
    begin(&p, 76, &list);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gSPSetGeometryMode(p++, G_CULL_BACK);
    matrix(&p, identity(77), G_MTX_PROJECTION | G_MTX_LOAD);
    matrix(&p, view, G_MTX_LOAD);
    trigen(&p, &m, 32);
    gSPEndDisplayList(p++);
    run(list, f);
    check(f->errors == 0 && f->vertex_count == 96, "trigen cull: a tile seen from above, y down, keeps every triangle");
}

TEST(trigen_empty_grid_draws_nothing) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(47), grid_colours(48), 0);

    m.n = 0;
    trigen_list(f, &m, 49);
    check(f->errors == 0 && f->vertex_count == 0, "trigen empty: n 0 draws nothing");
    check(rs64_gfx_debug_state()->draw.env_color == 0x01020304, "trigen empty: n 0 takes five slots");
    m.n = 1;
    trigen_list(f, &m, 49);
    check(f->errors == 0 && f->vertex_count == 0, "trigen empty: n 1 draws nothing");
}

TEST(trigen_reads_no_further_than_its_blocks) {
    Rs64GfxFrame *f = &frame;
    u8 *end = rs64_rdram_end();
    s8 *h = (s8 *)(end - 25);
    u8 *c = end - 100;
    TestCell m;
    int k;

    for (k = 0; k < 25; k++) {
        h[k] = (s8)height_at(k);
    }
    m = cell(h, c, 0);
    trigen_list(f, &m, 50);
    check(f->errors == 0 && f->vertex_count == 96, "trigen end: blocks that end at the end of memory are read");
    m.heights = h + 1;
    trigen_list(f, &m, 50);
    check(f->errors == 1 && f->vertex_count == 0, "trigen end: heights one byte past memory are rejected");
    m.heights = h;
    m.colours = c + 1;
    trigen_list(f, &m, 50);
    check(f->errors == 1 && f->vertex_count == 0, "trigen end: colours one byte past memory are rejected");
    m.colours = end - 36;
    m.shift = 1;
    trigen_list(f, &m, 50);
    check(f->errors == 0 && f->vertex_count == 96, "trigen end: a shift reads a smaller colour block");
}

TEST(trigen_rejects_a_side_that_does_not_halve) {
    Rs64GfxFrame *f = &frame;
    u8 *end = rs64_rdram_end();
    s8 *h = (s8 *)(end - 49);
    u8 *c = end - 49 * 4 - 49;
    TestCell m;
    int k;

    for (k = 0; k < 49; k++) {
        h[k] = (s8)height_at(k);
    }
    m = cell(h, c, 0);
    m.n = 7;
    m.lod[1] = 2;
    m.lod[2] = 2;
    m.lod[3] = 2;
    m.lod[4] = 2;
    trigen_list(f, &m, 54);
    check(f->errors == 1 && f->vertex_count == 0, "trigen side: side 7 at the end of memory is reported and skipped");
    m.n = 8;
    m.heights = (s8 *)(end - 64);
    m.colours = end - 64 * 4 - 64;
    memset(m.lod, 0, sizeof(m.lod));
    m.blend[0] = 0x8000;
    trigen_list(f, &m, 54);
    check(f->errors == 1 && f->vertex_count == 0, "trigen side: side 8 is reported and skipped");
}

TEST(trigen_colour_shift_samples_every_other_vertex) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(51), grid_colours(52), 0);
    const Rs64GfxVertex *v;

    m.shift = 1;
    trigen_list(f, &m, 53);
    v = vertex_at(f, 1512, 2512);
    check(v != NULL && v->r == 8, "trigen shift: the far corner takes colour 8 of a 3 by 3 block");
    v = vertex_at(f, 1128, 2000);
    check(v != NULL && v->r == 0, "trigen shift: x 1 takes colour 0");
}

static void moveword(Gfx **p, u32 index, u32 value) {
    cmd(p, ((u32)(u8)G_MOVEWORD << 24) | index, value);
}

static TestVtx *depth_vertices(int slot, s16 z0, s16 z1, s16 z2) {
    TestVtx *v = (TestVtx *)arena(slot);
    v[0].z = z0;
    v[1].x = 100;
    v[1].z = z1;
    v[2].y = 100;
    v[2].z = z2;
    return v;
}

static void fog_list(Rs64GfxFrame *f, u32 geometry, TestVtx *v, u32 *projection, int listSlot) {
    Gfx *list, *p;

    begin(&p, listSlot, &list);
    if (projection != NULL) {
        matrix(&p, projection, G_MTX_PROJECTION | G_MTX_LOAD);
    }
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gSPSetGeometryMode(p++, geometry);
    moveword(&p, 8, 256);
    moveword(&p, 0xA, 0x8000);
    colours(&p, four_colours(60), 4);
    vertices(&p, v, 3);
    tri(&p, 0, 1, 2, (0 << 16) | (4 << 8) | 8);
    gSPEndDisplayList(p++);
    run(list, f);
}

TEST(fog_alpha_follows_depth) {
    Rs64GfxFrame *f = &frame;
    fog_list(f, G_FOG, depth_vertices(61, 0, 64, 0), NULL, 62);
    check(f->errors == 0 && f->vertex_count == 3, "fog: one triangle");
    if (f->vertex_count != 3) {
        return;
    }
    check(f->vertices[0].a == 128, "fog: depth 0 takes the offset alone");
    check(f->vertices[1].a == 192, "fog: depth 64 adds 64 times the multiplier");
    check(f->vertices[0].r == 255 && f->vertices[1].g == 255, "fog: colours are untouched");
}

TEST(fog_alpha_clamps) {
    Rs64GfxFrame *f = &frame;
    fog_list(f, G_FOG, depth_vertices(63, 1000, -1000, 0), NULL, 64);
    check(f->vertex_count == 3, "fog clamp: one triangle");
    if (f->vertex_count != 3) {
        return;
    }
    check(f->vertices[0].a == 255, "fog clamp: far is fully fogged");
    check(f->vertices[1].a == 0, "fog clamp: near is not fogged");
}

TEST(fog_behind_the_camera_is_clear) {
    Rs64GfxFrame *f = &frame;
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, -1}};
    u32 *proj = (u32 *)arena(65);

    encode_mtx(proj, m);
    fog_list(f, G_FOG, depth_vertices(66, 1000, 1000, 1000), proj, 67);
    check(f->vertex_count == 3, "fog behind: one triangle");
    if (f->vertex_count == 3) {
        check(f->vertices[0].a == 0, "fog behind: w below 0 gets no fog");
    }
}

TEST(fog_of_nan_is_clear) {
    Rs64GfxFrame *f = &frame;
    Rs64GfxState s;
    volatile float zero = 0.0f;
    float nan = zero / zero;

    (void)f;
    memset(&s, 0, sizeof(s));
    s.fog_multiplier = 256;
    s.fog_offset = 0x8000;
    check(rs64_gfx_fog_alpha(&s, nan, 1.0f) == 0, "fog nan: a NaN depth gets no fog");
    check(rs64_gfx_fog_alpha(&s, 1.0f, nan) == 0, "fog nan: a NaN w gets no fog");
    check(rs64_gfx_fog_alpha(&s, 0.0f, 1.0f) == 128, "fog nan: a finite depth still fogs");
}

TEST(fog_off_keeps_vertex_alpha) {
    Rs64GfxFrame *f = &frame;
    fog_list(f, 0, depth_vertices(68, 1000, -1000, 0), NULL, 69);
    check(f->vertex_count == 3, "fog off: one triangle");
    if (f->vertex_count != 3) {
        return;
    }
    check(f->vertices[0].a == 255 && f->vertices[1].a == 128 && f->vertices[2].a == 64,
          "fog off: alpha comes from the colour block");
}

TEST(fog_reaches_the_triangle_generator) {
    Rs64GfxFrame *f = &frame;
    TestCell m = cell(grid_heights(70), grid_colours(71), 0);
    Gfx *list, *p;
    const Rs64GfxVertex *v;

    begin(&p, 72, &list);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gSPSetGeometryMode(p++, G_FOG);
    moveword(&p, 8, 16);
    moveword(&p, 0xA, 0);
    trigen(&p, &m, 32);
    gSPEndDisplayList(p++);
    run(list, f);

    v = vertex_at(f, 1000, 2000);
    check(v != NULL && v->a == 125, "fog trigen: the near corner");
    v = vertex_at(f, 1512, 2512);
    check(v != NULL && v->a == 157, "fog trigen: the far corner");
}

TEST(only_the_triangle_generator_marks_terrain) {
    Rs64GfxFrame *f = &frame;
    TestCell grid = cell(grid_heights(32), grid_colours(33), 0);
    TestCell flat = cell(grid_heights(35), grid_colours(36), 2);
    Gfx *list, *p;

    begin(&p, 34, &list);
    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    colours(&p, four_colours(30), 4);
    vertices(&p, square(31), 4);
    tri(&p, 0, 1, 2, 0);
    trigen(&p, &grid, 32);
    trigen(&p, &flat, 32);
    tri(&p, 0, 1, 2, 0);
    gSPEndDisplayList(p++);
    run(list, f);
    check(f->errors == 0 && f->draw_count == 3, "terrain mark: a model, two tiles in one draw, a model");
    if (f->draw_count == 3) {
        check(!f->draws[0].terrain && !f->draws[2].terrain, "terrain mark: models have none");
        check(f->draws[1].terrain && f->draws[1].vertex_count == 102, "terrain mark: a grid and a flat tile have it");
    }
}
