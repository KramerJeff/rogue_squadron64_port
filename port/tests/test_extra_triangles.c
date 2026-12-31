#include <stdint.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/debug/extra_triangles.h"
#include "../src/gfx/gfx.h"
#include "../src/gfx/static_model.h"
#include "../src/gles/gles.h"
#include "../src/perf.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

#define SIZE 64

FX_ARENA(0x200000, 0x1000)

static Rs64GfxFrame frame;

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static u32 game_list(void) {
    static const u8 colour[4] = {10, 20, 30, 40};
    Gfx *list = (Gfx *)arena(0);
    Gfx *p = list + 1;
    s16 *corners = (s16 *)arena(1);
    int i;

    for (i = 0; i < 12; i++) {
        corners[i] = (s16)(i * 7 % 5);
    }
    memcpy(arena(2), colour, sizeof(colour));
    cmd(&p, (u32)(u8)G_CLEARGEOMETRYMODE << 24, 0xFFFFFFFF);
    gDPSetCombineMode(p++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    cmd(&p, 0x0200000F, addr32(arena(2)));
    cmd(&p, 0x04000000 | (3 << 10) | 0x1F, addr32(corners));
    cmd(&p, 0xBF000000, (5 << 8) | 10);
    cmd(&p, 0, 0);
    gSPEndDisplayList(p++);
    return addr32(list);
}

static void interpret(u32 list) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_task_begin();
    rs64_gfx_interpret(list, &frame);
}

static unsigned long long drawn(enum Rs64PerfCounter c) {
    unsigned long long n;

    rs64_perf_enable(1);
    rs64_perf_frame_end();
    rs64_gles_draw_frame(&frame);
    rs64_perf_frame_end();
    n = rs64_perf_last()->counter[c];
    rs64_perf_enable(0);
    return n;
}

TEST(only_whole_counts_in_range_are_taken) {
    CHECK(rs64_extra_triangles_parse("100") == 100);
    CHECK(rs64_extra_triangles_parse("10000") == 10000);
    CHECK(rs64_extra_triangles_parse("20000") == RS64_EXTRA_TRIANGLES_MAX);
    CHECK(rs64_extra_triangles_parse("20001") == 0);
    CHECK(rs64_extra_triangles_parse("99999999999999999999") == 0);
    CHECK(rs64_extra_triangles_parse("0") == 0);
    CHECK(rs64_extra_triangles_parse("-5") == 0);
    CHECK(rs64_extra_triangles_parse("12x") == 0);
    CHECK(rs64_extra_triangles_parse("") == 0);
}

TEST(off_leaves_the_list_alone) {
    u32 list = game_list();

    CHECK(rs64_gfx_list_hook == NULL);
    rs64_extra_triangles_set(0);
    rs64_extra_triangles_step(1);
    CHECK(rs64_extra_triangles_list(list) == list);
}

TEST(a_picture_outside_a_mission_is_left_alone) {
    u32 list = game_list();

    rs64_extra_triangles_set(100);
    CHECK(rs64_extra_triangles_list(list) == list);
}

TEST(each_mission_frame_gets_the_mesh_once) {
    u32 list = game_list();

    rs64_extra_triangles_set(100);
    rs64_extra_triangles_step(1);
    CHECK(rs64_extra_triangles_list(list) != list);
    CHECK(rs64_extra_triangles_list(list) == list);
    rs64_extra_triangles_step(2);
    rs64_extra_triangles_step(3);
    CHECK(rs64_extra_triangles_list(list) != list);
    CHECK(rs64_extra_triangles_list(list) != list);
    CHECK(rs64_extra_triangles_list(list) == list);
}

TEST(the_mesh_goes_through_the_interpreter_and_the_backend) {
    static const int counts[] = {1, 29, 30, 31, 100, 1000, 10000, RS64_EXTRA_TRIANGLES_MAX};
    u32 list = game_list();
    unsigned long long vertices;
    unsigned long long draws;
    u32 i;

    interpret(list);
    CHECK(frame.vertex_count == 3 && frame.draw_count == 1);
    vertices = drawn(RS64_PERF_VERTICES);
    draws = drawn(RS64_PERF_DRAWS);
    CHECK(vertices == 3 && draws == 1);
    for (i = 0; i < sizeof(counts) / sizeof(counts[0]); i++) {
        u32 n = (u32)counts[i];

        rs64_extra_triangles_set(counts[i]);
        rs64_extra_triangles_step(1);
        interpret(rs64_extra_triangles_list(list));
        checkf(frame.errors == 0 && frame.unknown == 0, "%u triangles: no errors", n);
        checkf(frame.vertex_count == 3 + 3 * n, "%u triangles make %u vertices", n, frame.vertex_count);
        checkf(frame.draw_count == 2, "%u triangles make one more draw, not %u", n, frame.draw_count - 1);
        checkf(drawn(RS64_PERF_VERTICES) == vertices + 3 * n, "%u triangles reach the backend", n);
        checkf(drawn(RS64_PERF_DRAWS) == draws + 1, "%u triangles are one GL draw", n);
    }
}

TEST(the_mesh_stays_in_the_middle_of_the_picture) {
    u32 i;

    for (i = 3; i < frame.vertex_count; i++) {
        const Rs64GfxVertex *v = &frame.vertices[i];

        if (v->w != 1.0f || v->x < -0.51f || v->x > 0.51f || v->y < -0.51f || v->y > 0.51f || v->z != 0.0f) {
            checkf(0, "vertex %u is at %f %f %f %f", i, v->x, v->y, v->z, v->w);
            return;
        }
    }
    CHECK(frame.vertices[3].x != frame.vertices[5].x && frame.vertices[3].y != frame.vertices[4].y);
}

TEST(the_mesh_is_one_stored_model_when_that_path_is_on) {
    static const int counts[] = {1, 31, 100, 10000, RS64_EXTRA_TRIANGLES_MAX};
    static u8 plain[SIZE * SIZE * 4];
    static u8 stored[SIZE * SIZE * 4];
    u32 list = game_list();
    u32 commands = 0;
    u32 i;

    for (i = 0; i < sizeof(counts) / sizeof(counts[0]); i++) {
        rs64_models_set(0);
        rs64_extra_triangles_set(counts[i]);
        rs64_extra_triangles_step(1);
        interpret(rs64_extra_triangles_list(list));
        rs64_gles_draw_frame(&frame);
        rs64_gles_read_rgba(plain);
        rs64_models_set(1);
        rs64_extra_triangles_set(counts[i]);
        rs64_extra_triangles_step(1);
        interpret(rs64_extra_triangles_list(list));
        rs64_gles_draw_frame(&frame);
        rs64_gles_read_rgba(stored);
        checkf(frame.errors == 0 && frame.vertex_count == 3 && frame.model_count == 1, "%d triangles: %u vertices, %u models",
               counts[i], frame.vertex_count, frame.model_count);
        checkf(frame.model_count == 1 && frame.models[0].index_count == (u32)counts[i] * 3, "%d triangles in the model", counts[i]);
        checkf(memcmp(plain, stored, sizeof(plain)) == 0, "%d triangles: the same picture", counts[i]);
        checkf(i == 0 || frame.commands == commands, "%d triangles: %u commands", counts[i], frame.commands);
        commands = frame.commands;
    }
    rs64_models_set(0);
    rs64_extra_triangles_set(0);
}

int main(int argc, char **argv) {
    int started;

    if (argc > 0 && rs64_gfx_reexec_if_aliased(argv) != 0) {
        fprintf(stderr, "FAIL the image still aliases the arena after re-running\n");
        return 1;
    }
    started = rs64_gles_offscreen_init(SIZE, SIZE);
    if (started != 0) {
        return started;
    }
    return rs64_test_run();
}
