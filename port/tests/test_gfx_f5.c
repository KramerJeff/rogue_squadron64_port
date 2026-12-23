#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#include "rs64_test.h"
#include "fixtures.h"

static Rs64GfxFrame frame;

FX_ARENA(0xA00000, 0x4000)

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static Gfx *begin(int slot) {
    return (Gfx *)arena(slot) + 1;
}

static void run(Gfx *list) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list - 1), &frame);
}

TEST(op_stats_count_and_flag_unknown) {
    Gfx *list = begin(0);
    Gfx *p = list;
    u32 before_sync = rs64_gfx_op_count(0xE7);
    u32 before_odd = rs64_gfx_op_count(0x0D);

    cmd(&p, (u32)0xE7 << 24, 0);
    cmd(&p, (u32)0xE7 << 24, 0);
    cmd(&p, 0x0D000000, 0);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(rs64_gfx_op_count(0xE7) == before_sync + 2, "op stats: two syncs counted");
    check(rs64_gfx_op_handled(0xE7), "op stats: a sync is handled");
    check(rs64_gfx_op_count(0x0D) == before_odd + 1, "op stats: an unknown opcode is counted");
    check(!rs64_gfx_op_handled(0x0D), "op stats: an unknown opcode is not handled");
}

TEST(texture_size_sets_texture_scale) {
    Gfx *list = begin(1);
    Gfx *p = list;
    u32 w = 32;
    u32 h = 16;
    u32 s = (w - 1) << 9;
    u32 tt = (h - 1) << 9;
    u32 before = rs64_gfx_op_count(0x3E);
    const Rs64GfxState *st;

    cmd(&p, 0x03820000, 0);
    cmd(&p, ((s >> 16) << 16) | (tt >> 16), ((s >> 16) << 16) | (tt >> 16));
    cmd(&p, (s << 16) | (tt & 0xFFFF), (s << 16) | (tt & 0xFFFF));
    cmd(&p, 0xFA000000, 0x11223344);
    cmd(&p, 0xB8000000, 0);
    run(list);
    st = rs64_gfx_debug_state();
    check(frame.unknown == 0 && frame.errors == 0, "texture size: no unknown commands");
    check(rs64_gfx_op_count(0x3E) == before, "texture size: its data slots are not read as commands");
    check(st->texture_scale_s == s && st->texture_scale_t == tt, "texture size: sets the texture scale");
    check(st->draw.texture_scale_s == s && st->draw.texture_scale_t == tt, "texture size: draws carry the scale");
    check(st->draw.prim_color == 0x11223344, "texture size: the next command runs");
}

TEST(large_texture_size_keeps_high_half) {
    Gfx *list = begin(2);
    Gfx *p = list;
    u32 s = (256u - 1) << 9;
    u32 tt = (200u - 1) << 9;

    cmd(&p, 0x03820000, 0);
    cmd(&p, ((s >> 16) << 16) | (tt >> 16), ((s >> 16) << 16) | (tt >> 16));
    cmd(&p, (s << 16) | (tt & 0xFFFF), (s << 16) | (tt & 0xFFFF));
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(rs64_gfx_debug_state()->texture_scale_s == s && rs64_gfx_debug_state()->texture_scale_t == tt,
          "texture size: sizes over 128 keep the high half");
}

TEST(othermode_h_masked) {
    Gfx *list = begin(3);
    Gfx *p = list;

    cmd(&p, 0xBA000020, 0xFFFFFFFF);
    cmd(&p, 0xB9000020, 0x12345678);
    cmd(&p, 0xBE000000, 0x000820F0);
    cmd(&p, 0xFFF7CF0F, 0);
    cmd(&p, 0xFB000000, 0x55667788);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.unknown == 0 && frame.errors == 0, "othermode mask: no unknown commands");
    check(rs64_gfx_debug_state()->draw.othermode_h == ((0xFFFFFFFFu & 0xFFF7CF0Fu) | 0x000820F0u),
          "othermode mask: keeps the masked high bits and sets the new ones");
    check(rs64_gfx_debug_state()->draw.othermode_l == 0x12345678, "othermode mask: leaves other mode low alone");
    check(rs64_gfx_debug_state()->draw.env_color == 0x55667788, "othermode mask: the next command runs");
}

static void fill_screen(Gfx **p) {
    cmd(p, 0xFF10013F, 0x00100000);
    cmd(p, 0xE3001402, 0x00300000);
    cmd(p, 0xF64FC3BC, 0x00000000);
}

TEST(widescreen_marks_reach_the_draw) {
    Gfx *list = begin(2);
    Gfx *p = list;

    cmd(&p, 0x00575301, 1);
    cmd(&p, 0x00575302, (u32)-212);
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1, "widescreen: one fill draw");
    check(frame.draw_count == 1 && frame.draws[0].wide == 1, "widescreen: the area mark reaches the draw");
    check(frame.draw_count == 1 && frame.draws[0].x_shift == -53.0f, "widescreen: the shift mark is in quarter pixels");
    check(frame.vertex_count == 6 && frame.vertices[0].x < -1000.0f, "widescreen: a full-width fill reaches past the sides");
}

TEST(stretch_mark_reaches_the_draw_and_ends_when_cleared) {
    Gfx *list = begin(4);
    Gfx *p = list;

    cmd(&p, 0x00575303, 1);
    fill_screen(&p);
    cmd(&p, 0x00575303, 0);
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 2, "stretch: the mark splits the two fills");
    check(frame.draw_count == 2 && frame.draws[0].stretch == 1, "stretch: the mark reaches the draw");
    check(frame.draw_count == 2 && frame.draws[1].stretch == 0, "stretch: a clear mark ends it");
    check(frame.vertex_count == 12 && frame.vertices[0].x == 0.0f, "stretch: the corners stay in N64 pixels");
}

TEST(stretch_mark_ends_with_the_list) {
    Gfx *list = begin(2);
    Gfx *p = list;

    cmd(&p, 0x00575303, 1);
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].stretch == 1, "stretch: left on at the end of a list");
    list = begin(2);
    p = list;
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].stretch == 0, "stretch: a new list starts without it");
}

TEST(far_sky_mark_reaches_the_draw_and_ends) {
    Gfx *list = begin(4);
    Gfx *p = list;
    unsigned long before = rs64_gfx_wide_words();

    cmd(&p, 0x00575401, 1);
    fill_screen(&p);
    cmd(&p, 0x00575401, 0);
    fill_screen(&p);
    cmd(&p, 0x00575401, 1);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 2 && frame.draws[0].far_sky == 1, "far sky: the mark reaches the draw");
    check(frame.draw_count == 2 && frame.draws[1].far_sky == 0, "far sky: a clear mark ends it");
    check(rs64_gfx_wide_words() == before, "far sky: the mark is not a widescreen word");
    list = begin(2);
    p = list;
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].far_sky == 0, "far sky: a new list starts without it");
}

TEST(scene_end_records_the_last_mark) {
    Gfx *list = begin(4);
    Gfx *p = list;
    u32 before = rs64_gfx_wide_words();

    fill_screen(&p);
    cmd(&p, 0x00575402, 1);
    fill_screen(&p);
    cmd(&p, 0x00575402, 19);
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 3, "scene end: equal draws on both sides of a mark stay apart");
    check(frame.scene_end == 2, "scene end: the last mark counts");
    check(frame.scene_look == 19, "scene end: the mark names the look");
    check(rs64_gfx_wide_words() == before, "scene end: the mark is not a widescreen word");
    list = begin(2);
    p = list;
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.scene_look == 0 && frame.scene_end == 0, "scene end: a frame without a mark has none");
}
TEST(widescreen_words_are_counted) {
    Gfx *list = begin(7);
    Gfx *p = list;
    unsigned long before = rs64_gfx_wide_words();

    cmd(&p, 0x00575301, 1);
    cmd(&p, 0x00575302, 4);
    cmd(&p, 0x00575303, 1);
    cmd(&p, 0x005753FF, 0);
    cmd(&p, 0x00000000, 0);
    cmd(&p, 0x00575200, 0);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(rs64_gfx_wide_words() - before == 4, "widescreen: every 0x005753xx word is counted and no other no-op is");
}

TEST(widescreen_fill_reaches_only_the_edge_it_touches) {
    Gfx *list = begin(4);
    Gfx *p = list;

    cmd(&p, 0x00575301, 1);
    cmd(&p, 0xFF10013F, 0x00100000);
    cmd(&p, 0xE3001402, 0x00300000);
    cmd(&p, 0xF6190000 | (239u << 2), 0x00000000);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.vertex_count == 6 && frame.vertices[0].x < -1000.0f, "widescreen: a fill at the left edge reaches left");
    check(frame.vertex_count == 6 && frame.vertices[1].x == 101.0f, "widescreen: its right side stays");
}

TEST(widescreen_marks_end_with_the_list) {
    Gfx *list = begin(3);
    Gfx *p = list;

    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].wide == 0 && frame.draws[0].x_shift == 0.0f,
          "widescreen: a new list starts without marks");
    check(frame.vertex_count == 6 && frame.vertices[0].x == 0.0f, "widescreen: an unmarked fill keeps its corners");
}

static float left_of_rect(u32 quarter_x, int stretch) {
    Gfx *list = begin(5);
    Gfx *p = list;

    cmd(&p, 0x00575303, stretch);
    cmd(&p, 0xE4000000 | (1280u << 12) | 960u, quarter_x << 12);
    cmd(&p, 0, (0x400u << 16) | 0x400u);
    cmd(&p, 0xB8000000, 0);
    run(list);
    return frame.vertex_count == 6 ? frame.vertices[0].x : -1.0f;
}

TEST(stretched_rectangle_within_a_pixel_of_the_left_edge_reaches_it) {
    check(left_of_rect(1, 1) == 0.0f, "stretch: a quarter pixel gap at the left closes");
    check(left_of_rect(8, 1) == 2.0f, "stretch: a gap of two pixels stays");
    check(left_of_rect(1, 0) == 0.25f, "stretch: without the mark the gap stays");
}

TEST(area_flags_reach_the_draw_and_the_frame) {
    Gfx *list = begin(2);
    Gfx *p = list;

    cmd(&p, 0x00575301, 2);
    fill_screen(&p);
    cmd(&p, 0x00575301, 4 | 8);
    fill_screen(&p);
    cmd(&p, 0x00575301, 3);
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 3 && frame.draws[0].area == 2 && frame.draws[1].area == 12 && frame.draws[2].area == 3,
          "area flags: each draw carries its own");
    check(frame.area == 15, "area flags: the frame carries them all");
    check(frame.vertex_count == 18 && frame.vertices[0].x == 0.0f, "area flags: a zoomed fill without wide keeps its corners");
    check(frame.vertex_count == 18 && frame.vertices[12].x < -1000.0f, "area flags: a wide zoomed fill reaches the sides");

    list = begin(3);
    p = list;
    fill_screen(&p);
    cmd(&p, 0xB8000000, 0);
    run(list);
    check(frame.draw_count == 1 && frame.draws[0].area == 0 && frame.area == 0, "area flags: a new list starts with none");
}
