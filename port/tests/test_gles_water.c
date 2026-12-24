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
#include "../src/settings.h"

#define SIZE 64

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[6];
static Rs64GfxDraw draw;
static Rs64GfxFrame frame;
static Rs64GfxTexture textures[2];
static u8 pixels[SIZE * SIZE * 4];
static u8 before[SIZE * SIZE * 4];
static u32 texels[2][4];

static u32 rgba(u8 r, u8 g, u8 b) {
    u8 c[4] = {r, g, b, 255};
    u32 v;
    memcpy(&v, c, 4);
    return v;
}

static void corner(int i, float x, float z) {
    Rs64GfxVertex *v = &vertices[i];
    v->x = x;
    v->z = 0;
    v->w = 1;
    v->y = z;
    v->s = (x + 1) * 2;
    v->t = (z + 1) * 2;
    v->r = v->g = v->b = v->a = 255;
}

static void sea(int water, float mix, u32 one, u32 two) {
    Gfx cc = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_PASS2);
    static u64 key = 100;
    int i;

    memset(&frame, 0, sizeof(frame));
    memset(&draw, 0, sizeof(draw));
    memset(textures, 0, sizeof(textures));
    for (i = 0; i < 4; i++) {
        texels[0][i] = one;
        texels[1][i] = two;
    }
    for (i = 0; i < 2; i++) {
        textures[i].width = textures[i].height = textures[i].n64_width = textures[i].n64_height = 2;
        textures[i].rgba = texels[i];
        textures[i].key = key++;
    }
    corner(0, -1, -1);
    corner(1, 1, -1);
    corner(2, 1, 1);
    corner(3, -1, -1);
    corner(4, 1, 1);
    corner(5, -1, 1);
    frame.vertices = vertices;
    frame.vertex_count = 6;
    frame.draws = &draw;
    frame.draw_count = 1;
    frame.textures = textures;
    frame.texture_count = 2;
    frame.width = frame.height = SIZE;
    draw.othermode_h = G_CYC_2CYCLE | G_TF_POINT;
    draw.othermode_l = G_RM_PASS | G_RM_OPA_SURF2;
    draw.combine_hi = cc.words.w0 & 0xFFFFFF;
    draw.combine_lo = cc.words.w1;
    draw.texture_count = 2;
    draw.texture[1] = 1;
    draw.st_in_texels = 1;
    draw.viewport_scale[0] = draw.viewport_trans[0] = SIZE / 2;
    draw.viewport_scale[1] = -SIZE / 2;
    draw.viewport_trans[1] = SIZE / 2;
    draw.vertex_count = 6;
    draw.water = (u8)water;
    draw.water_mix = mix;
}

static void view(float time, int shine, int level) {
    Rs64GfxWaterView *w = &frame.water_views[0];
    memset(w, 0, sizeof(*w));
    w->inverse[0] = 512;
    w->inverse[6] = 512;
    w->inverse[15] = 1;
    w->eye[0] = 1500;
    w->eye[1] = 860;
    w->eye[2] = 1090;
    w->tall = 1;
    w->time = time;
    w->shine = shine;
    w->level = level;
    frame.water_view_count = 1;
}

static const u8 *render(void) {
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
    return &pixels[(SIZE / 2 * SIZE + SIZE / 2) * 4];
}

static int near_colour(const u8 *p, int r, int g, int b) {
    return abs(p[0] - r) <= 2 && abs(p[1] - g) <= 2 && abs(p[2] - b) <= 2;
}

static double brightness(void) {
    double sum = 0;
    int i;
    for (i = 0; i < SIZE * SIZE; i++) {
        sum += pixels[i * 4] + pixels[i * 4 + 1] + pixels[i * 4 + 2];
    }
    return sum / (SIZE * SIZE * 3);
}

static int changed(void) {
    int n = 0;
    int i;
    for (i = 0; i < SIZE * SIZE * 4; i++) {
        n += abs(pixels[i] - before[i]) > 2;
    }
    return n;
}

TEST(smooth_water_mixes_two_pictures) {
    const u8 *p;
    sea(RS64_WATER_SMOOTH, 0.25f, rgba(200, 40, 0), rgba(0, 120, 200));
    p = render();
    checkf(near_colour(p, 150, 60, 50), "a quarter of the second: %d %d %d", p[0], p[1], p[2]);
    sea(RS64_WATER_N64, 0.25f, rgba(200, 40, 0), rgba(0, 120, 200));
    p = render();
    checkf(near_colour(p, 200, 40, 0), "at N64 the first picture alone: %d %d %d", p[0], p[1], p[2]);
}

TEST(real_water_leaves_sand_alone) {
    const u8 *p;
    sea(RS64_WATER_REAL, 0.0f, rgba(180, 150, 90), rgba(180, 150, 90));
    view(1.0f, RS64_SHINE_HIGH, 3);
    p = render();
    checkf(near_colour(p, 180, 150, 90), "sand is %d %d %d", p[0], p[1], p[2]);
}

TEST(real_water_moves_and_shines) {
    double low;
    double high;
    sea(RS64_WATER_REAL, 0.0f, rgba(20, 60, 120), rgba(20, 60, 120));
    view(1.0f, RS64_SHINE_LOW, 3);
    render();
    low = brightness();
    memcpy(before, pixels, sizeof(before));
    view(1.0f, RS64_SHINE_LOW, 3);
    render();
    check(changed() == 0, "the same moment gives the same picture");
    view(2.0f, RS64_SHINE_LOW, 3);
    render();
    checkf(changed() > SIZE * SIZE, "a second later %d values differ", changed());
    view(1.0f, RS64_SHINE_HIGH, 3);
    render();
    high = brightness();
    checkf(high > low + 0.5, "HIGH is brighter than LOW: %f and %f", high, low);
}

TEST(real_water_compiles_for_every_sea) {
    static const int seas[4] = {2, 3, 4, 15};
    int i;
    for (i = 0; i < 4; i++) {
        const u8 *p;
        sea(RS64_WATER_REAL, 0.0f, rgba(20, 60, 120), rgba(20, 60, 120));
        view(1.0f, RS64_SHINE_MEDIUM, seas[i]);
        p = render();
        checkf(p[0] != 255 || p[1] != 255 || p[2] != 255, "sea %d is not the plain colour of a shader that failed", seas[i]);
    }
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
