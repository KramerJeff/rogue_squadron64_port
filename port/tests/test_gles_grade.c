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
#include "../src/gles/grade.h"
#include "../src/settings.h"

#define SIZE 64
#define SMALL 32

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static const u8 scene[3] = {190, 160, 110};
static const u8 sky[3] = {70, 120, 200};
static const u8 black[3] = {0, 0, 0};
static const u8 hud[3] = {40, 200, 60};

static Rs64GfxVertex vertices[16];
static Rs64GfxDraw draws[4];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];

static void begin(int size) {
    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.width = size;
    frame.height = size;
}

static void corner(Rs64GfxDraw *d, float x, float y, const u8 rgb[3]) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->r = rgb[0];
    v->g = rgb[1];
    v->b = rgb[2];
    v->a = 255;
    d->vertex_count++;
}

static void quad(float x1, float y1, const u8 rgb[3]) {
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->screen_space = 1;
    d->first_vertex = frame.vertex_count;
    corner(d, 0, 0, rgb);
    corner(d, x1, 0, rgb);
    corner(d, x1, y1, rgb);
    corner(d, 0, 0, rgb);
    corner(d, x1, y1, rgb);
    corner(d, 0, y1, rgb);
}

static void mark(u8 look) {
    frame.scene_end = frame.draw_count;
    frame.scene_look = look;
}

static void scene_and_hud(int size, const u8 rgb[3], u8 look) {
    begin(size);
    quad(size, size, rgb);
    mark(look);
    quad(size / 2, size, hud);
}

static void render(void) {
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(pixels);
}

static double smooth(double a, double b, double v) {
    v = fmin(1, fmax(0, (v - a) / (b - a)));
    return v * v * (3 - 2 * v);
}

static void expected(const u8 in[3], u8 look, int out[3]) {
    static const double mos[] = {0.385, 1.09, 1.045, 0.95, 1.02, 0.97, 0.93, 1.07, 1.0, 0.88};
    static const double hoth[] = {0.28, 0.72, 0.98, 0, 0.90, 0.99, 1.06, 0.955, 1.01, 1.02};
    static const double corellia[] = {0.05, 1.0, 0.74, 0, 0.84, 0.98, 1.28, 0.96, 1.0, 1.06};
    static const double barkhesh[] = {0.15, 1.25, 0.88, 0.9, 1.0, 1.0, 1.0, 1.05, 1.01, 0.94};
    static const double nonnah[] = {0.50, 1.15, 0.95, 0, 1.02, 0.96, 1.08, 1.05, 0.97, 1.16};
    static const double gerrard[] = {0.30, 1.20, 0.82, 0, 0.84, 0.90, 1.28, 1.10, 0.97, 0.92};
    static const double jade_moon[] = {0.15, 1.35, 0.74, 0, 0.98, 0.96, 1.02, 1.14, 1.03, 0.82};
    static const double yards[] = {0.18, 1.20, 0.64, 0, 0.95, 0.99, 1.08, 1.06, 1.0, 0.92};
    static const double kile[] = {0.20, 1.20, 0.68, 0.9, 1.04, 0.98, 0.94, 1.04, 1.0, 0.95};
    static const double kessel[] = {0.35, 1.0, 0.80, 0, 0.92, 0.97, 1.22, 1.06, 1.03, 0.92};
    static const double prison[] = {0.30, 1.0, 0.70, 0, 0.92, 0.97, 1.22, 1.06, 1.03, 0.92};
    static const double taloraan[] = {0.35, 1.1, 0.85, 0, 1.02, 0.94, 0.96, 1.08, 1.0, 0.90};
    static const double fest[] = {0.38, 0.75, 0.80, 0, 0.99, 0.985, 1.0, 1.04, 1.02, 0.97};
    static const double chandrila[] = {0.30, 1.20, 0.80, 0.9, 0.97, 1.02, 0.97, 1.03, 1.02, 0.95};
    static const double sullust[] = {0.30, 1.15, 0.72, 0, 1.04, 0.97, 0.95, 1.10, 1.0, 0.88};
    static const double thyferra[] = {0.32, 1.55, 0.76, 0, 0.94, 1.09, 0.88, 1.0, 1.0, 0.99};
    static const double calamari[] = {0.35, 1.15, 0.82, 0.9, 1.02, 1.0, 0.97, 1.05, 1.01, 0.94};
    static const double trench[] = {0.35, 1.0, 0.72, 0, 0.93, 0.98, 1.12, 1.0, 1.0, 1.02};
    const double *n = look == 1 || look == 17 ? mos
                      : look == 2 ? barkhesh
                      : look == 3 ? nonnah
                      : look == 4 ? corellia
                      : look == 5 ? gerrard
                      : look == 6 ? jade_moon
                      : look == 7 ? yards
                      : look == 8 ? kile
                      : look == 9 ? kessel
                      : look == 10 ? prison
                      : look == 11 ? taloraan
                      : look == 12 ? fest
                      : look == 13 || look == 21 ? chandrila
                      : look == 14 ? sullust
                      : look == 15 ? thyferra
                      : look == 16 ? calamari
                      : look == 18 ? trench
                                  : hoth;
    double o[3];
    double luma;
    double lit = look == 6 ? smooth(0.03, 0.12, fmax(in[0], fmax(in[1], in[2])) / 255.0) : 1;
    double blue = n[3] * smooth(-0.05, 0.2, (in[2] - in[0]) / 255.0);
    int i;

    for (i = 0; i < 3; i++) {
        double v = pow(in[i] / 255.0, n[2]);
        o[i] = v + (v * v * (3 - 2 * v) - v) * n[0];
    }
    luma = 0.2126 * o[0] + 0.7152 * o[1] + 0.0722 * o[2];
    for (i = 0; i < 3; i++) {
        double tint = n[4 + i] + (n[7 + i] - n[4 + i]) * smooth(0.1, 0.8, luma);
        tint += (1 - tint) * blue;
        out[i] = (int)lround(in[i] * (1 - lit) + 255 * lit * fmin(1, fmax(0, (luma + (o[i] - luma) * n[1]) * tint)));
    }
}

static int pixel_near(int size, int x, int r, int g, int b, int tolerance) {
    const u8 *p = &pixels[(size / 2 * size + x) * 4];
    int ok = abs(p[0] - r) <= tolerance && abs(p[1] - g) <= tolerance && abs(p[2] - b) <= tolerance;

    if (!ok) {
        fprintf(stderr, "  pixel %d is %d,%d,%d, expected %d,%d,%d\n", x, p[0], p[1], p[2], r, g, b);
    }
    return ok;
}

static int graded(int size, const u8 rgb[3], u8 look) {
    int want[3];

    expected(rgb, look, want);
    return pixel_near(size, size * 3 / 4, want[0], want[1], want[2], 1);
}

static int hud_kept(int size) {
    return pixel_near(size, size / 4, hud[0], hud[1], hud[2], 0);
}

static int new_context(void) {
    EGLDisplay d = eglGetCurrentDisplay();
    EGLSurface s = eglGetCurrentSurface(EGL_DRAW);
    EGLContext c = eglGetCurrentContext();
    EGLint id = 0;
    EGLint n = 0;
    EGLConfig config;
    const EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLint config_attrs[] = {EGL_CONFIG_ID, 0, EGL_NONE};

    if (!eglQueryContext(d, c, EGL_CONFIG_ID, &id)) {
        return 0;
    }
    config_attrs[1] = id;
    if (!eglChooseConfig(d, config_attrs, &config, 1, &n) || n < 1) {
        return 0;
    }
    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(d, c);
    c = eglCreateContext(d, config, EGL_NO_CONTEXT, context_attrs);
    return c != EGL_NO_CONTEXT && eglMakeCurrent(d, s, s, c);
}

static void check_scene_and_hud(int size, const char *name) {
    scene_and_hud(size, scene, 1);
    render();
    checkf(graded(size, scene, 1), "%s: the scene is graded", name);
    checkf(hud_kept(size), "%s: the 2D keeps its colour", name);
}

TEST(looks_exist_for_every_level) {
    int look;
    int found = 0;

    for (look = 0; look < 256; look++) {
        found += rs64_grade_for((u8)look) != NULL;
    }
    check(found == 20, "looks: twenty levels have one");
    for (look = 1; look <= 21; look++) {
        checkf((rs64_grade_for((u8)look) != NULL) == (look != 20), "looks: level %d", look - 1);
    }
}

TEST(scene_is_graded_and_2d_is_not) {
    check_scene_and_hud(SIZE, "mos eisley");
    scene_and_hud(SIZE, scene, 19);
    render();
    check(graded(SIZE, scene, 19), "hoth: the scene is graded");
    check(pixels[3] == 255, "hoth: the picture stays opaque");
    check(hud_kept(SIZE), "hoth: the 2D keeps its colour");
}

TEST(corellia_lifts_the_night) {
    static const u8 night[3] = {16, 20, 22};

    scene_and_hud(SIZE, night, 4);
    render();
    check(graded(SIZE, night, 4), "corellia: the dark scene follows the formula");
    check(pixels[(SIZE / 2 * SIZE + 48) * 4 + 2] > 40, "corellia: the dark scene is brighter");
    check(hud_kept(SIZE), "corellia: the 2D keeps its colour");
}

TEST(barkhesh_is_vivid) {
    static const u8 grass[3] = {40, 60, 25};

    scene_and_hud(SIZE, grass, 2);
    render();
    check(graded(SIZE, grass, 2), "barkhesh: the ground follows the formula");
    check(hud_kept(SIZE), "barkhesh: the 2D keeps its colour");
    scene_and_hud(SIZE, sky, 2);
    render();
    check(graded(SIZE, sky, 2), "barkhesh: the sky follows the formula");
}

TEST(nonnah_loses_its_green_cast) {
    static const u8 mist[3] = {124, 134, 100};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, mist, 3);
    render();
    check(graded(SIZE, mist, 3), "nonnah: the mist follows the formula");
    check(p[1] - p[0] < mist[1] - mist[0], "nonnah: the mist is less green");
    check(hud_kept(SIZE), "nonnah: the 2D keeps its colour");
}

TEST(gerrard_has_violet_shadows_and_a_fiery_sky) {
    static const u8 ground[3] = {60, 48, 44};
    static const u8 sunset[3] = {230, 160, 95};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, ground, 5);
    render();
    check(graded(SIZE, ground, 5), "gerrard: the ground follows the formula");
    check(p[2] > p[1], "gerrard: the dark ground turns violet");
    check(hud_kept(SIZE), "gerrard: the 2D keeps its colour");
    scene_and_hud(SIZE, sunset, 5);
    render();
    check(graded(SIZE, sunset, 5), "gerrard: the sky follows the formula");
    check(p[0] > sunset[0], "gerrard: the sunset is stronger");
}

TEST(jade_moon_is_lit_under_a_black_sky) {
    static const u8 night_sky[3] = {6, 6, 7};
    static const u8 dusk_edge[3] = {14, 17, 19};
    static const u8 ground[3] = {22, 32, 42};
    static const u8 lamp[3] = {200, 200, 170};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, night_sky, 6);
    render();
    check(pixel_near(SIZE, 48, 6, 6, 7, 0), "jade moon: the black sky stays as it was");
    scene_and_hud(SIZE, dusk_edge, 6);
    render();
    check(graded(SIZE, dusk_edge, 6), "jade moon: the darkest ground is graded in part");
    scene_and_hud(SIZE, ground, 6);
    render();
    check(graded(SIZE, ground, 6), "jade moon: the ground follows the formula");
    check(p[2] > ground[2] + 10, "jade moon: the ground is brighter");
    check(hud_kept(SIZE), "jade moon: the 2D keeps its colour");
    scene_and_hud(SIZE, lamp, 6);
    render();
    check(graded(SIZE, lamp, 6), "jade moon: the lamps follow the formula");
    check(p[0] - p[2] > lamp[0] - lamp[2], "jade moon: the lamps turn amber");
}

TEST(construction_yards_have_brighter_rock_and_an_orange_sunset) {
    static const u8 rock[3] = {14, 14, 14};
    static const u8 sunset[3] = {210, 110, 55};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, rock, 7);
    render();
    check(graded(SIZE, rock, 7), "yards: the rock follows the formula");
    check(p[0] > rock[0] + 10, "yards: the rock is brighter");
    check(p[2] > p[0], "yards: the rock is cool");
    check(hud_kept(SIZE), "yards: the 2D keeps its colour");
    scene_and_hud(SIZE, sunset, 7);
    render();
    check(graded(SIZE, sunset, 7), "yards: the sunset follows the formula");
    check(p[0] - p[2] > sunset[0] - sunset[2], "yards: the sunset stays orange");
}

TEST(kile_has_brighter_red_rock_under_a_blue_sky) {
    static const u8 rock[3] = {20, 16, 10};
    static const u8 storm_sky[3] = {75, 100, 145};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, rock, 8);
    render();
    check(graded(SIZE, rock, 8), "kile: the rock follows the formula");
    check(p[0] > rock[0] + 10, "kile: the rock is brighter");
    check(p[0] - p[2] > rock[0] - rock[2], "kile: the rock is redder");
    check(hud_kept(SIZE), "kile: the 2D keeps its colour");
    scene_and_hud(SIZE, storm_sky, 8);
    render();
    check(graded(SIZE, storm_sky, 8), "kile: the sky follows the formula");
    check(p[2] - p[0] > storm_sky[2] - storm_sky[0], "kile: the sky stays blue");
}

TEST(kessel_has_cool_metal_under_an_orange_sky) {
    static const u8 metal[3] = {70, 70, 70};
    static const u8 orange_sky[3] = {200, 95, 20};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, metal, 9);
    render();
    check(graded(SIZE, metal, 9), "kessel: the metal follows the formula");
    check(p[0] > metal[0] + 5, "kessel: the metal is brighter");
    check(p[2] > p[0] + 10, "kessel: the metal is cool");
    check(hud_kept(SIZE), "kessel: the 2D keeps its colour");
    scene_and_hud(SIZE, orange_sky, 9);
    render();
    check(graded(SIZE, orange_sky, 9), "kessel: the sky follows the formula");
    check(p[0] - p[2] > orange_sky[0] - orange_sky[2], "kessel: the sky stays orange");
}

TEST(kessel_prison_has_brighter_rock_and_a_green_shield) {
    static const u8 rock[3] = {25, 13, 8};
    static const u8 orange_sky[3] = {140, 48, 8};
    static const u8 shield[3] = {40, 200, 150};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, rock, 10);
    render();
    check(graded(SIZE, rock, 10), "kessel prison: the rock follows the formula");
    check(p[0] > rock[0] + 10, "kessel prison: the rock is brighter");
    check(hud_kept(SIZE), "kessel prison: the 2D keeps its colour");
    scene_and_hud(SIZE, orange_sky, 10);
    render();
    check(graded(SIZE, orange_sky, 10), "kessel prison: the sky follows the formula");
    check(p[0] - p[2] > orange_sky[0] - orange_sky[2], "kessel prison: the sky stays orange");
    scene_and_hud(SIZE, shield, 10);
    render();
    check(graded(SIZE, shield, 10), "kessel prison: the shield follows the formula");
    check(p[1] > p[2] && p[2] > p[0], "kessel prison: the shield stays green");
}

TEST(taloraan_has_warmer_clouds_and_keeps_green_gas_and_grey_metal) {
    static const u8 cloud[3] = {180, 140, 90};
    static const u8 gas[3] = {150, 180, 90};
    static const u8 metal[3] = {60, 58, 60};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, cloud, 11);
    render();
    check(graded(SIZE, cloud, 11), "taloraan: the clouds follow the formula");
    check(p[0] - p[2] > cloud[0] - cloud[2] + 10, "taloraan: the clouds are warmer");
    check(hud_kept(SIZE), "taloraan: the 2D keeps its colour");
    scene_and_hud(SIZE, gas, 11);
    render();
    check(graded(SIZE, gas, 11), "taloraan: the gas follows the formula");
    check(p[1] > p[0] && p[0] > p[2], "taloraan: the gas stays green");
    scene_and_hud(SIZE, metal, 11);
    render();
    check(graded(SIZE, metal, 11), "taloraan: the metal follows the formula");
    check(p[0] - p[1] < 12 && p[0] - p[2] < 12, "taloraan: the metal stays grey");
}

TEST(fest_has_whiter_snow_and_keeps_a_turquoise_shield) {
    static const u8 snow[3] = {140, 140, 165};
    static const u8 rock[3] = {60, 50, 55};
    static const u8 shield[3] = {40, 230, 210};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, snow, 12);
    render();
    check(graded(SIZE, snow, 12), "fest: the snow follows the formula");
    check(p[0] > snow[0] + 15, "fest: the snow is brighter");
    check(p[2] - p[0] < (snow[2] - snow[0]) / 2, "fest: the snow is whiter");
    check(hud_kept(SIZE), "fest: the 2D keeps its colour");
    scene_and_hud(SIZE, rock, 12);
    render();
    check(graded(SIZE, rock, 12), "fest: the rock follows the formula");
    check(p[0] < 80, "fest: the rock stays dark");
    scene_and_hud(SIZE, shield, 12);
    render();
    check(graded(SIZE, shield, 12), "fest: the shield follows the formula");
    check(p[1] > p[0] + 100 && p[2] > p[0] + 100, "fest: the shield stays turquoise");
}

TEST(chandrila_has_greener_hills_and_a_blue_sky) {
    static const u8 grass[3] = {60, 80, 35};
    static const u8 sky[3] = {70, 140, 220};
    static const u8 wall[3] = {190, 190, 195};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, grass, 13);
    render();
    check(graded(SIZE, grass, 13), "chandrila: the grass follows the formula");
    check(p[1] > grass[1] + 10, "chandrila: the grass is brighter");
    check(p[1] - p[0] > grass[1] - grass[0], "chandrila: the grass is greener");
    check(hud_kept(SIZE), "chandrila: the 2D keeps its colour");
    scene_and_hud(SIZE, sky, 13);
    render();
    check(graded(SIZE, sky, 13), "chandrila: the sky follows the formula");
    check(p[2] - p[0] > 130 && p[2] > p[1] + 40, "chandrila: the sky stays blue");
    scene_and_hud(SIZE, wall, 13);
    render();
    check(graded(SIZE, wall, 13), "chandrila: the city follows the formula");
    check(abs(p[0] - p[1]) < 12 && abs(p[1] - p[2]) < 16, "chandrila: the city stays white");
}

TEST(sullust_has_brighter_rock_and_orange_lava) {
    static const u8 rock[3] = {22, 18, 18};
    static const u8 lava[3] = {200, 80, 20};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, rock, 14);
    render();
    check(graded(SIZE, rock, 14), "sullust: the rock follows the formula");
    check(p[0] > rock[0] + 10, "sullust: the rock is brighter");
    check(hud_kept(SIZE), "sullust: the 2D keeps its colour");
    scene_and_hud(SIZE, lava, 14);
    render();
    check(graded(SIZE, lava, 14), "sullust: the lava follows the formula");
    check(p[0] > lava[0] + 10 && p[0] > p[1] + 80 && p[1] > p[2], "sullust: the lava is brighter and stays orange");
}

TEST(thyferra_has_greener_jungle_and_a_neutral_cloud) {
    static const u8 jungle[3] = {45, 60, 35};
    static const u8 cloud[3] = {190, 192, 192};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, jungle, 15);
    render();
    check(graded(SIZE, jungle, 15), "thyferra: the jungle follows the formula");
    check(p[1] - p[0] > jungle[1] - jungle[0] + 10, "thyferra: the jungle is greener");
    check(hud_kept(SIZE), "thyferra: the 2D keeps its colour");
    scene_and_hud(SIZE, cloud, 15);
    render();
    check(graded(SIZE, cloud, 15), "thyferra: the cloud follows the formula");
    check(abs(p[0] - p[1]) < 12 && abs(p[1] - p[2]) < 12, "thyferra: the cloud stays neutral");
}

TEST(calamari_has_a_bluer_sea_and_warmer_sand) {
    static const u8 sea[3] = {40, 80, 130};
    static const u8 sand[3] = {170, 150, 110};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, sea, 16);
    render();
    check(graded(SIZE, sea, 16), "calamari: the sea follows the formula");
    check(p[2] - p[0] > sea[2] - sea[0], "calamari: the sea is bluer");
    check(hud_kept(SIZE), "calamari: the 2D keeps its colour");
    scene_and_hud(SIZE, sand, 16);
    render();
    check(graded(SIZE, sand, 16), "calamari: the sand follows the formula");
    check(p[0] - p[2] > sand[0] - sand[2], "calamari: the sand is warmer");
}

TEST(trench_has_cool_metal_and_keeps_green_lasers) {
    static const u8 metal[3] = {50, 50, 50};
    static const u8 laser[3] = {40, 230, 40};
    const u8 *p = &pixels[(SIZE / 2 * SIZE + 48) * 4];

    scene_and_hud(SIZE, metal, 18);
    render();
    check(graded(SIZE, metal, 18), "trench: the metal follows the formula");
    check(p[0] > metal[0] + 5, "trench: the metal is brighter");
    check(p[2] > p[0] + 5, "trench: the metal is cool");
    check(hud_kept(SIZE), "trench: the 2D keeps its colour");
    scene_and_hud(SIZE, laser, 18);
    render();
    check(graded(SIZE, laser, 18), "trench: the lasers follow the formula");
    check(p[1] > p[0] + 100 && p[1] > p[2] + 100, "trench: the lasers stay green");
}

TEST(two_levels_share_the_look_of_another) {
    check(rs64_grade_for(17) != NULL && rs64_grade_for(17) == rs64_grade_for(1), "shared: beggar's canyon is mos eisley");
    check(rs64_grade_for(21) != NULL && rs64_grade_for(21) == rs64_grade_for(13), "shared: the AT-ST level is chandrila");
    scene_and_hud(SIZE, scene, 17);
    render();
    check(graded(SIZE, scene, 17), "beggar's canyon: the scene follows the formula");
    scene_and_hud(SIZE, scene, 21);
    render();
    check(graded(SIZE, scene, 21), "at-st: the scene follows the formula");
}

TEST(blue_sky_is_spared_the_warm_tint) {
    scene_and_hud(SIZE, sky, 1);
    render();
    check(graded(SIZE, sky, 1), "sky: mos eisley follows the formula");
}

TEST(black_stays_black) {
    scene_and_hud(SIZE, black, 1);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: mos eisley");
    scene_and_hud(SIZE, black, 19);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: hoth");
    scene_and_hud(SIZE, black, 4);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: corellia");
    scene_and_hud(SIZE, black, 2);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: barkhesh");
    scene_and_hud(SIZE, black, 3);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: nonnah");
    scene_and_hud(SIZE, black, 5);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: gerrard");
    scene_and_hud(SIZE, black, 6);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: jade moon");
    scene_and_hud(SIZE, black, 7);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: yards");
    scene_and_hud(SIZE, black, 8);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: kile");
    scene_and_hud(SIZE, black, 9);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: kessel");
    scene_and_hud(SIZE, black, 10);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: kessel prison");
    scene_and_hud(SIZE, black, 11);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: taloraan");
    scene_and_hud(SIZE, black, 12);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: fest");
    scene_and_hud(SIZE, black, 13);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: chandrila");
    scene_and_hud(SIZE, black, 14);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: sullust");
    scene_and_hud(SIZE, black, 15);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: thyferra");
    scene_and_hud(SIZE, black, 16);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: calamari");
    scene_and_hud(SIZE, black, 18);
    render();
    check(pixel_near(SIZE, 48, 0, 0, 0, 0), "black: trench");
}

TEST(no_look_changes_nothing) {
    static const u8 looks[] = {0, 20, 255};
    size_t i;

    for (i = 0; i < sizeof(looks); i++) {
        scene_and_hud(SIZE, scene, looks[i]);
        render();
        checkf(pixel_near(SIZE, 48, scene[0], scene[1], scene[2], 0), "no look: %d leaves the scene", looks[i]);
        checkf(hud_kept(SIZE), "no look: %d leaves the 2D", looks[i]);
    }
}

TEST(mark_at_either_end) {
    begin(SIZE);
    mark(1);
    quad(SIZE, SIZE, scene);
    render();
    check(pixel_near(SIZE, 48, scene[0], scene[1], scene[2], 0), "ends: a mark first grades nothing drawn after it");
    begin(SIZE);
    quad(SIZE, SIZE, scene);
    mark(1);
    render();
    check(graded(SIZE, scene, 1), "ends: a mark last grades the whole picture");
}

TEST(same_frame_twice_is_the_same) {
    static u8 first[sizeof(pixels)];

    scene_and_hud(SIZE, scene, 1);
    render();
    memcpy(first, pixels, sizeof(first));
    render();
    check(memcmp(first, pixels, sizeof(first)) == 0, "twice: nothing drifts");
}

TEST(places_the_scene_leaves_out_do_not_build_up) {
    static u8 first[sizeof(pixels)];
    int i;

    begin(SIZE);
    quad(SIZE, SIZE, scene);
    render();
    begin(SIZE);
    quad(SIZE / 2, SIZE, scene);
    mark(1);
    render();
    memcpy(first, pixels, sizeof(first));
    for (i = 0; i < 20; i++) {
        render();
    }
    check(memcmp(first, pixels, sizeof(first)) == 0, "left out: twenty more frames change nothing");
}

TEST(only_the_top_screen_is_graded) {
    Rs64GlesTarget *t = rs64_gles_target_create(SIZE, SIZE);

    scene_and_hud(SIZE, scene, 1);
    rs64_gles_draw_frame_to(t, &frame);
    rs64_gles_target_read_rgba(t, pixels);
    check(pixel_near(SIZE, 48, scene[0], scene[1], scene[2], 0), "target: another target keeps its colours");
    rs64_gles_target_destroy(t);
}

TEST(msaa_grades_too) {
    rs64_gles_msaa_set(RS64_AA_4X);
    check_scene_and_hud(SIZE, "4x");
    rs64_gles_msaa_set(RS64_AA_OFF);
    check_scene_and_hud(SIZE, "4x off again");
}

TEST(resize_and_lost_context) {
    rs64_gles_target_init(SMALL, SMALL);
    check_scene_and_hud(SMALL, "small");
    rs64_gles_target_init(SIZE, SIZE);
    check_scene_and_hud(SIZE, "back to full size");
    rs64_gles_context_lost();
    check(new_context(), "a second context is made current");
    rs64_gles_target_init(SIZE, SIZE);
    check_scene_and_hud(SIZE, "after a lost context");
    check(glGetError() == GL_NO_ERROR, "no GL error in the second context");
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    return rs64_test_run();
}
