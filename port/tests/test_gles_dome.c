#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"

#define SIZE 64

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[6];
static Rs64GfxDraw draw;
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];
static u8 before[SIZE * SIZE * 4];

static void dome(float clock, float up, u8 kind) {
    static const float at[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    Rs64GfxDomeView *v = &frame.domes[0];
    int i;

    memset(&frame, 0, sizeof(frame));
    memset(&draw, 0, sizeof(draw));
    memset(vertices, 0, sizeof(vertices));
    for (i = 0; i < 6; i++) {
        vertices[i].x = at[i][0];
        vertices[i].y = at[i][1];
        vertices[i].w = 1;
        vertices[i].r = kind;
    }
    frame.vertices = vertices;
    frame.vertex_count = 6;
    frame.draws = &draw;
    frame.draw_count = 1;
    frame.width = frame.height = SIZE;
    frame.dome_count = 1;
    v->inverse[0] = 256;
    v->inverse[5] = -256;
    v->inverse[14] = 256;
    v->inverse[15] = 1;
    v->eye[2] = 4;
    v->dome.clock = clock;
    v->dome.up = up;
    draw.dome = 1;
    draw.othermode_l = FORCE_BL | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) |
                       GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    draw.viewport_scale[0] = draw.viewport_trans[0] = SIZE / 2;
    draw.viewport_scale[1] = -SIZE / 2;
    draw.viewport_trans[1] = SIZE / 2;
    draw.vertex_count = 6;
}

static void render(void) {
    memcpy(before, pixels, sizeof(before));
    glBindFramebuffer(GL_FRAMEBUFFER, rs64_gles_framebuffer());
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
}

static double total(int channel) {
    double sum = 0;
    int i;

    for (i = 0; i < SIZE * SIZE; i++) {
        sum += pixels[i * 4 + channel];
    }
    return sum / (SIZE * SIZE);
}

TEST(a_dome_is_pale_blue) {
    dome(2.0f, 1.0f, RS64_DOME_FRONT);
    render();
    checkf(total(2) > 20 && total(2) > total(1) && total(1) > total(0), "%f %f %f", total(0), total(1), total(2));
}

TEST(the_far_side_is_fainter) {
    double near;

    dome(2.0f, 1.0f, RS64_DOME_FRONT);
    render();
    near = total(2);
    dome(2.0f, 1.0f, RS64_DOME_BACK);
    render();
    checkf(total(2) > near * 0.3 && total(2) < near * 0.7, "%f against %f", total(2), near);
}

TEST(a_dome_moves) {
    int i;
    int moved = 0;

    dome(2.0f, 1.0f, RS64_DOME_FRONT);
    render();
    dome(2.5f, 1.0f, RS64_DOME_FRONT);
    render();
    for (i = 0; i < SIZE * SIZE * 4; i++) {
        moved += abs(pixels[i] - before[i]) > 2;
    }
    checkf(moved > SIZE * SIZE / 4, "%d", moved);
}

TEST(a_dome_that_is_down_leaves_the_picture_alone) {
    dome(2.0f, 0.0f, RS64_DOME_FRONT);
    render();
    checkf(total(2) < 1.0, "%f", total(2));
}

TEST(a_shot_flashes_in_its_own_colour) {
    double calm[2];
    int green;

    for (green = 0; green < 2; green++) {
        dome(2.0f, 1.0f, RS64_DOME_FRONT);
        render();
        calm[0] = total(0) - total(1);
        frame.domes[0].dome.hits = 1;
        frame.domes[0].dome.hit[0] = (Rs64DomeHit){{0, 0.2f, 0.98f}, 0.2f, green};
        render();
        calm[1] = total(0) - total(1);
        checkf(green ? calm[1] < calm[0] - 5 : calm[1] > calm[0] + 5, "%f then %f", calm[0], calm[1]);
    }
}

static int line(void) {
    const u8 *middle = &pixels[(SIZE / 2 * SIZE + SIZE / 2) * 4];
    const u8 *above = &pixels[((SIZE / 2 + 5) * SIZE + SIZE / 2) * 4];
    const u8 *below = &pixels[((SIZE / 2 - 5) * SIZE + SIZE / 2) * 4];

    return middle[2] - (above[2] > below[2] ? above[2] : below[2]);
}

TEST(the_ground_line_does_not_float_around_an_eye_inside) {
    int outside;

    dome(2.0f, 1.0f, RS64_DOME_BACK);
    render();
    outside = line();
    frame.domes[0].eye[2] = -0.2f;
    render();
    checkf(outside > 20 && line() < outside / 2, "%d outside, %d inside", outside, line());
}

TEST(the_halo_only_adds_light) {
    dome(2.0f, 1.0f, RS64_DOME_HALO);
    render();
    checkf(total(2) > 1.0 && total(2) > total(0), "%f %f", total(0), total(2));
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
