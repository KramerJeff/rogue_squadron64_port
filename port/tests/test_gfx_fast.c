#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#include "rs64_test.h"

typedef struct {
    s16 x, y, z, w;
} TestVtx;

static Rs64GfxFrame frame;

static u32 addr32(const void *p) {
    return (u32)(uintptr_t)p;
}

static u8 *arena(int slot) {
    u8 *p = rs64_rdram_base() + 0x300000 + slot * 0x4000;
    memset(p, 0, 0x4000);
    return p;
}

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static u32 *identity(int slot) {
    u32 *m = (u32 *)arena(slot);
    m[0] = 0x00010000;
    m[2] = 0x00000001;
    m[5] = 0x00010000;
    m[7] = 0x00000001;
    return m;
}

static TestVtx *square(int slot) {
    TestVtx *v = (TestVtx *)arena(slot);
    int i;
    for (i = 0; i < 32; i++) {
        v[i].x = (s16)((i & 1) ? 100 : 0);
        v[i].y = (s16)((i & 2) ? 100 : 0);
        v[i].z = (s16)i;
    }
    return v;
}

static u8 *white(int slot) {
    u8 *c = arena(slot);
    memset(c, 0xFF, 64);
    return c;
}

static Gfx *begin(int slot, Gfx **list, int vertex_count) {
    Gfx *p;
    *list = (Gfx *)arena(slot);
    p = *list + 1;
    cmd(&p, 0x01000040 | ((G_MTX_PROJECTION | G_MTX_LOAD) << 16), addr32(identity(slot + 1)));
    cmd(&p, 0x01000040 | (G_MTX_LOAD << 16), addr32(identity(slot + 2)));
    cmd(&p, 0x02000000 | 0x3F, addr32(white(slot + 3)));
    cmd(&p, 0x04000000 | ((u32)vertex_count << 10) | ((vertex_count * 8 - 1) & 0x3FF), addr32(square(slot + 4)));
    return p;
}

static void tri(Gfx **p, int a, int b, int c) {
    cmd(p, 0xBF000000, ((u32)(a * 5) << 16) | ((u32)(b * 5) << 8) | (u32)(c * 5));
    cmd(p, 0, 0);
}

static void textured_tri(Gfx **p, int a, int b, int c) {
    cmd(p, 0xBF000002, ((u32)(a * 5) << 16) | ((u32)(b * 5) << 8) | (u32)(c * 5));
    cmd(p, 0, 0);
    cmd(p, 0x00000000, 0x10000000);
    cmd(p, 0x10001000, 0);
}

static void quad(Gfx **p, int a, int b, int c, int d) {
    cmd(p, 0xB4000000, ((u32)(d * 5) << 24) | ((u32)(a * 5) << 16) | ((u32)(b * 5) << 8) | (u32)(c * 5));
    cmd(p, 0, 0);
}

static void run(Gfx *list) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list), &frame);
}

static u32 resolves_for(int triangles) {
    Gfx *list;
    Gfx *p = begin(0, &list, 4);
    u32 before;
    int i;

    for (i = 0; i < triangles; i++) {
        if (i % 3 == 0) {
            tri(&p, 0, 1, 2);
        } else if (i % 3 == 1) {
            textured_tri(&p, 1, 2, 3);
        } else {
            quad(&p, 0, 1, 3, 2);
        }
    }
    gSPEndDisplayList(p++);
    before = rs64_gfx_resolve_count();
    run(list);
    check(frame.errors == 0, "resolves: the list has no errors");
    return rs64_gfx_resolve_count() - before;
}

TEST(triangles_in_the_arena_resolve_nothing) {
    u32 few = resolves_for(6);
    u32 many = resolves_for(300);

    checkf(many == few, "resolves: 294 more triangles cost %u more resolves", (unsigned)(many - few));
    check(frame.vertex_count > 300 * 3, "resolves: every triangle was drawn");
}

TEST(triangles_with_the_same_state_share_one_draw) {
    Gfx *list;
    Gfx *p = begin(10, &list, 4);

    tri(&p, 0, 1, 2);
    tri(&p, 1, 2, 3);
    gDPPipeSync(p++);
    gDPSetPrimColor(p++, 0, 0, 0, 0, 0, 0);
    tri(&p, 0, 1, 2);
    gDPSetPrimColor(p++, 0, 0, 9, 9, 9, 9);
    tri(&p, 0, 1, 2);
    gSPEndDisplayList(p++);
    run(list);

    check(frame.errors == 0, "share: no errors");
    check(frame.draw_count == 2, "share: an unchanged state keeps one draw and a change starts another");
    if (frame.draw_count == 2) {
        check(frame.draws[0].vertex_count == 9 && frame.draws[1].vertex_count == 3, "share: draw ranges");
        check(frame.draws[1].prim_color == 0x09090909, "share: the second draw has the new colour");
    }
}

TEST(a_rectangle_between_triangles_splits_the_draw) {
    Gfx *list;
    Gfx *p = begin(20, &list, 4);

    tri(&p, 0, 1, 2);
    gDPFillRectangle(p++, 0, 0, 10, 10);
    tri(&p, 0, 1, 2);
    gSPEndDisplayList(p++);
    run(list);

    check(frame.errors == 0, "rect: no errors");
    check(frame.draw_count == 3, "rect: triangle, rectangle and triangle are three draws");
    if (frame.draw_count == 3) {
        check(frame.draws[0].screen_space == 0 && frame.draws[1].screen_space == 1 && frame.draws[2].screen_space == 0,
              "rect: the triangles stay in clip space");
        check(frame.draws[2].first_vertex == frame.draws[1].first_vertex + frame.draws[1].vertex_count,
              "rect: the last triangle follows the rectangle");
    }
}

TEST(a_new_list_starts_a_new_draw_after_a_frame_reset) {
    Gfx *list;
    Gfx *p = begin(30, &list, 4);

    tri(&p, 0, 1, 2);
    gSPEndDisplayList(p++);
    run(list);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].first_vertex == 0 && frame.draws[0].vertex_count == 3,
          "reset: the second run draws into a fresh frame");
}

TEST(a_smaller_vertex_load_unloads_the_rest) {
    Gfx *list;
    Gfx *p = begin(40, &list, 32);

    tri(&p, 29, 30, 31);
    cmd(&p, 0x04000000 | (3u << 10) | (3 * 8 - 1), addr32(square(45)));
    tri(&p, 0, 1, 2);
    tri(&p, 0, 1, 5);
    gSPEndDisplayList(p++);
    run(list);

    check(frame.errors == 1, "unload: the slot past the new load is reported");
    check(frame.vertex_count == 6, "unload: the two good triangles are drawn");
}

TEST(inline_data_past_the_end_of_memory_is_reported) {
    Gfx *last = (Gfx *)rs64_rdram_end() - 5;
    Gfx *list;
    Gfx *p = begin(50, &list, 4);
    Gfx *q = last + 1;

    gSPBranchList(p++, addr32(last));
    memset(last, 0, 5 * sizeof(Gfx));
    gDPSetFogColor(q++, 1, 2, 3, 4);
    tri(&q, 0, 1, 2);
    cmd(&q, 0xBF000002, (0 << 16) | (5 << 8) | 10);
    run(list);

    check(frame.errors == 2, "end: the cut-off triangle and the end of memory are reported");
    check(frame.vertex_count == 3, "end: the whole triangle before it is drawn");
    check(rs64_gfx_debug_state()->draw.fog_color == 0x01020304, "end: the command before it runs");
}

TEST(a_call_past_the_end_of_memory_is_reported) {
    Gfx *last = (Gfx *)rs64_rdram_end() - 1;
    Gfx *list;
    Gfx *p = begin(60, &list, 4);

    gSPDisplayList(p++, addr32(last - 1));
    gDPSetEnvColor(p++, 5, 6, 7, 8);
    gSPEndDisplayList(p++);
    gDPSetFogColor(last, 9, 9, 9, 9);
    run(list);

    check(frame.errors == 1, "call end: one error");
    check(rs64_gfx_debug_state()->draw.fog_color == 0x09090909, "call end: the called command runs");
}

TEST(chunks_keep_their_bounds) {
    Gfx *list;
    Gfx *p = begin(70, &list, 4);
    Gfx *chunk = (Gfx *)arena(75);
    Gfx *q = chunk + 2;
    u32 before;

    list[0].words.w0 = addr32(chunk);
    tri(&p, 0, 1, 2);
    cmd(&p, 0xB5000000, 0);
    tri(&q, 0, 1, 2);
    tri(&q, 1, 2, 3);
    gSPEndDisplayList(q++);
    before = rs64_gfx_resolve_count();
    run(list);

    check(frame.errors == 0, "chunk: no errors");
    check(frame.vertex_count == 9, "chunk: triangles on both sides of the chunk end are drawn");
    checkf(rs64_gfx_resolve_count() - before <= 12, "chunk: %u resolves for a two-chunk list, at most 12",
           (unsigned)(rs64_gfx_resolve_count() - before));
}
