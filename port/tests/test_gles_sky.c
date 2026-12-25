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
#include "../src/gles/sky.h"

#define SIZE 128
#define MOS_EISLEY 1
#define BARKHESH 2
#define NONNAH 3
#define KESSEL_RESCUE 9
#define KESSEL_PRISON 10

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[32];
static Rs64GfxDraw draws[8];
static Rs64GfxFrame frame;
static u8 before[SIZE * SIZE * 4];
static u8 pixels[SIZE * SIZE * 4];

static const u8 painted[3] = {200, 30, 30};
static const u8 moon[3] = {250, 250, 250};
static const u8 ship[3] = {20, 200, 20};
static const float whole[4] = {-1, -1, 1, 1};
static const float middle[4] = {-0.25f, -0.25f, 0.25f, 0.25f};

static Rs64GfxDraw *quad(const float r[4], const u8 rgb[3], u32 mode) {
    static const u8 order[6] = {0, 1, 2, 0, 2, 3};
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d = &draws[frame.draw_count++];
    int i;

    d->othermode_h = G_CYC_1CYCLE | G_TF_POINT;
    d->othermode_l = mode;
    d->geometry_mode = G_ZBUFFER | G_SHADE;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->viewport_scale[0] = d->viewport_trans[0] = SIZE / 2;
    d->viewport_scale[1] = -SIZE / 2;
    d->viewport_trans[1] = SIZE / 2;
    d->viewport_scale[2] = d->viewport_trans[2] = 511;
    d->sunlit = 1;
    d->first_vertex = frame.vertex_count;
    d->vertex_count = 6;
    for (i = 0; i < 6; i++) {
        Rs64GfxVertex *v = &vertices[frame.vertex_count++];
        memset(v, 0, sizeof(*v));
        v->x = order[i] == 1 || order[i] == 2 ? r[2] : r[0];
        v->y = order[i] >= 2 ? r[3] : r[1];
        v->w = 1;
        v->r = rgb[0];
        v->g = rgb[1];
        v->b = rgb[2];
        v->a = 255;
    }
    return d;
}

static Rs64GfxDraw *far_quad(const float r[4], const u8 rgb[3], u32 mode) {
    Rs64GfxDraw *d = quad(r, rgb, mode | G_ZS_PRIM);

    d->far_sky = 1;
    d->prim_z = 32702;
    return d;
}

static void scene(float time) {
    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    frame.vertices = vertices;
    frame.draws = draws;
    frame.width = frame.height = SIZE;
    frame.sky = 1;
    frame.sky_time = time;
    frame.scene_look = BARKHESH;
    frame.sun.on = 1;
    frame.sun.world[0] = frame.sun.world[15] = 1;
    frame.sun.world[5] = -0.9f;
    frame.sun.world[13] = -1;
    frame.sun.world[14] = 1.4f;
    frame.sun.ahead[2] = 1;
    frame.sun.towards[0] = 0.577f;
    frame.sun.towards[1] = -0.577f;
    frame.sun.towards[2] = -0.577f;
    far_quad(whole, painted, Z_UPD);
}

static void render(u8 *out) {
    frame.scene_end = frame.draw_count;
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

static const u8 *at(const u8 *image, float x, float y) {
    return &image[((int)((1 - y) / 2 * SIZE) * SIZE + (int)((x + 1) / 2 * SIZE)) * 4];
}

static int is(const u8 *p, const u8 rgb[3]) {
    return abs(p[0] - rgb[0]) < 3 && abs(p[1] - rgb[1]) < 3 && abs(p[2] - rgb[2]) < 3;
}

static int painted_pixels(void) {
    int count = 0;
    int i;

    for (i = 0; i < SIZE * SIZE; i++) {
        count += is(&pixels[i * 4], painted);
    }
    return count;
}

static float apart(void) {
    float sum = 0;
    int i;

    for (i = 0; i < SIZE * SIZE * 4; i++) {
        sum += i % 4 == 3 ? 0 : (float)abs(before[i] - pixels[i]);
    }
    return sum / (SIZE * SIZE * 3);
}

TEST(barkhesh_gets_the_new_sky) {
    const u8 *low;

    scene(1);
    render(pixels);
    checkf(painted_pixels() == 0, "%d pixels of the old sky are left", painted_pixels());
    low = at(pixels, 0, -0.95f);
    checkf(low[2] > low[0], "the haze is blue: %d %d %d", low[0], low[1], low[2]);
}

TEST(both_kessel_levels_get_an_orange_one) {
    const u8 *low;
    int look;

    for (look = KESSEL_RESCUE; look <= KESSEL_PRISON; look++) {
        scene(1);
        frame.scene_look = (u8)look;
        render(pixels);
        checkf(painted_pixels() == 0, "%d pixels of the old sky are left", painted_pixels());
        low = at(pixels, 0, -0.95f);
        checkf(low[0] > low[1] && low[1] > low[2], "the haze is orange: %d %d %d", low[0], low[1], low[2]);
    }
}

TEST(every_other_level_keeps_its_own) {
    int look;

    for (look = 0; look < 25; look++) {
        int has = look == MOS_EISLEY || look == BARKHESH || look == NONNAH || look == KESSEL_RESCUE || look == KESSEL_PRISON;

        scene(1);
        frame.scene_look = (u8)look;
        render(pixels);
        checkf((painted_pixels() == SIZE * SIZE) == !has, "scene look %d", look);
        check((rs64_sky_for((u8)look) != NULL) == has, "only Mos Eisley, Barkhesh, Nonnah and the Kessel levels have one");
    }
}

TEST(it_stays_away_when_it_is_off_or_the_camera_is_unknown) {
    scene(1);
    frame.sky = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "off keeps the old sky");
    scene(1);
    frame.sun.on = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "without a camera the old sky stays");
    scene(1);
    draws[0].sunlit = 0;
    render(pixels);
    check(painted_pixels() == SIZE * SIZE, "another camera's sky stays");
}

TEST(things_in_front_are_left_alone) {
    scene(1);
    quad(middle, ship, G_RM_ZB_OPA_SURF | G_RM_ZB_OPA_SURF2);
    render(pixels);
    check(is(at(pixels, 0, 0), ship), "the ship is drawn as before");
    check(painted_pixels() == 0, "over the new sky");
}

TEST(clouds_hide_the_moon) {
    Rs64SkyLook thick = *rs64_sky_for(BARKHESH);
    int hidden = 0;
    int clear = 0;
    int i;

    thick.cloud_size = thick.cloud_height = thick.cloud_softness = 1;
    thick.breaks = 0;
    rs64_sky_override = &thick;
    scene(1);
    render(before);
    scene(1);
    far_quad(whole, moon, FORCE_BL | IM_RD | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA));
    render(pixels);
    for (i = 0; i < SIZE * SIZE; i++) {
        hidden += memcmp(&before[i * 4], &pixels[i * 4], 3) == 0;
        clear += is(&pixels[i * 4], moon);
    }
    rs64_sky_override = NULL;
    checkf(hidden > 50 && clear > 50, "%d pixels behind cloud and %d clear", hidden, clear);
}

static void run_to(float from, float to) {
    float t;

    for (t = from; t < to; t += 1 / 60.0f) {
        scene(t);
        render(pixels);
    }
}

TEST(clouds_move_smoothly) {
    float most = 0;
    int i;

    run_to(1, 1.1f);
    memcpy(before, pixels, sizeof(before));
    for (i = 0; i < 200; i++) {
        float step;
        scene(1.1f + i / 60.0f);
        render(pixels);
        step = apart();
        most = step > most ? step : most;
        memcpy(before, pixels, sizeof(before));
    }
    checkf(most < 1.5f, "the largest change between two pictures is %.2f", most);
    scene(1);
    render(before);
    checkf(apart() > 2, "after three seconds it moved by %.2f", apart());
}

TEST(the_running_sky_matches_a_fresh_one) {
    run_to(1, 5);
    rs64_gles_context_lost();
    memcpy(before, pixels, sizeof(before));
    rs64_gles_target_init(SIZE, SIZE);
    scene(5);
    render(pixels);
    checkf(apart() < 6, "a sky painted in parts is %.2f away from one painted at once", apart());
    check(painted_pixels() == 0, "it comes back after the context is lost");
}

TEST(a_paused_sky_stands_still) {
    scene(3);
    render(before);
    scene(3);
    render(pixels);
    render(pixels);
    check(memcmp(before, pixels, sizeof(before)) == 0, "the same time gives the same picture");
}

static void begin_big(u8 look, float time, GLint box[4]) {
    scene(time);
    frame.scene_look = look;
    frame.scene_end = frame.draw_count;
    glViewport(0, 0, 7, 7);
    check(rs64_gles_sky_begin(&frame, 2160), "the sky is on");
    glGetIntegerv(GL_VIEWPORT, box);
    rs64_gles_sky_unbind();
}

static void costs(u8 look, int width, int parts) {
    GLint box[4];
    int i;

    begin_big(look, 1, box);
    checkf(box[2] == 1024 && box[3] == 1024, "the first map is %d by %d", box[2], box[3]);
    for (i = 0; i < parts; i++) {
        begin_big(look, 1 + (i + 1) / 60.0f, box);
        checkf(box[2] == width && box[3] == 64, "part %d is %d by %d", i, box[2], box[3]);
    }
}

TEST(the_map_costs_little_and_the_same_every_picture) {
    costs(BARKHESH, 128, 128);
}

TEST(a_dearer_sky_is_painted_in_smaller_parts) {
    costs(KESSEL_RESCUE, 64, 256);
}

static float grain(float streaks, float texture, int turned) {
    static Rs64SkyLook looks[8];
    static int used;
    Rs64SkyLook *look = &looks[used++];
    float across = 0;
    float down = 1;
    int x, y;

    *look = *rs64_sky_for(BARKHESH);
    look->streaks = streaks;
    look->band_texture = texture;
    look->sun = 0;
    rs64_sky_override = look;
    scene(1);
    if (turned) {
        frame.sun.world[0] = frame.sun.world[14] = frame.sun.ahead[2] = 0;
        frame.sun.world[2] = frame.sun.ahead[0] = 1;
        frame.sun.world[12] = 1.4f;
    }
    render(pixels);
    rs64_sky_override = NULL;
    for (y = SIZE / 2; y < SIZE - 1; y++) {
        for (x = 0; x < SIZE - 1; x++) {
            const u8 *p = &pixels[(y * SIZE + x) * 4];
            across += (float)abs(p[0] - p[4]);
            down += (float)abs(p[0] - p[SIZE * 4]);
        }
    }
    return across / down;
}

TEST(streaks_ring_the_horizon_whichever_way_you_face) {
    int turned;

    for (turned = 0; turned < 2; turned++) {
        float plain = grain(0, 0, turned);
        float streaked = grain(1, 0, turned);
        checkf(streaked < plain * 0.7f, "turned %d: %.2f with streaks, %.2f without", turned, streaked, plain);
    }
}

TEST(thin_clouds_have_their_own_colour) {
    static Rs64SkyLook look;
    int green = 0;
    int i;

    look = *rs64_sky_for(BARKHESH);
    look.cloud_amount = 0;
    look.wisps = 1;
    look.wisp_colour[0] = look.wisp_colour[2] = 0;
    look.wisp_colour[1] = 1;
    rs64_sky_override = &look;
    scene(1);
    render(pixels);
    rs64_sky_override = NULL;
    for (i = 0; i < SIZE * SIZE; i++) {
        green += pixels[i * 4 + 1] > pixels[i * 4 + 2] + 20;
    }
    checkf(green > 50, "%d green pixels", green);
}

TEST(textured_bands_are_made_of_clouds) {
    float smooth = grain(1, 0, 0);
    float textured = grain(1, 1, 0);

    checkf(textured > smooth * 1.3f, "%.2f textured, %.2f smooth", textured, smooth);
}

static int green_pixels(float amount) {
    static Rs64SkyLook looks[2];
    static int used;
    Rs64SkyLook *look = &looks[used++];
    int green = 0;
    int i;

    *look = *rs64_sky_for(BARKHESH);
    look->wisps = 0;
    look->second_amount = amount;
    look->second_colour[0] = look->second_colour[2] = 0;
    look->second_colour[1] = 1;
    rs64_sky_override = look;
    scene(1);
    render(pixels);
    rs64_sky_override = NULL;
    for (i = 0; i < SIZE * SIZE; i++) {
        green += pixels[i * 4 + 1] > pixels[i * 4 + 2] + 20;
    }
    return green;
}

TEST(clouds_can_have_a_second_colour) {
    int none = green_pixels(0);
    int all = green_pixels(1);

    checkf(none == 0 && all > 500, "%d green pixels without it and %d with", none, all);
}

static int cloudy_pixels(float breaks, float streaks) {
    static Rs64SkyLook looks[8];
    static int used;
    Rs64SkyLook *look = &looks[used++];
    int cloudy = 0;
    int i;

    *look = *rs64_sky_for(BARKHESH);
    look->wisps = 0;
    look->cloud_amount = 0.8f;
    look->streaks = streaks;
    look->breaks = breaks;
    look->cloud_light[1] = look->cloud_light[2] = look->cloud_shade[1] = look->cloud_shade[2] = 0;
    look->second_amount = 0;
    rs64_sky_override = look;
    scene(1);
    render(pixels);
    rs64_sky_override = NULL;
    for (i = 0; i < SIZE * SIZE; i++) {
        cloudy += pixels[i * 4] > pixels[i * 4 + 2];
    }
    return cloudy;
}

TEST(breaks_open_gaps_in_the_clouds) {
    int streaks;

    for (streaks = 0; streaks < 2; streaks++) {
        int whole_sky = cloudy_pixels(0, (float)streaks);
        int broken = cloudy_pixels(1, (float)streaks);
        checkf(broken < whole_sky * 0.75f && broken > whole_sky * 0.1f, "streaks %d: %d pixels of cloud, %d with breaks", streaks,
               whole_sky, broken);
    }
}

TEST(each_colour_has_its_own_clouds) {
    static Rs64SkyLook look;
    int only[3] = {0, 0, 0};
    int mixed = 0;
    int i, j;

    look = *rs64_sky_for(BARKHESH);
    memset(look.haze, 0, sizeof(look.haze));
    memset(look.sky_low, 0, sizeof(look.sky_low));
    memset(look.sky_top, 0, sizeof(look.sky_top));
    memset(look.cloud_light, 0, sizeof(look.cloud_light));
    memset(look.cloud_shade, 0, sizeof(look.cloud_shade));
    memset(look.second_colour, 0, sizeof(look.second_colour));
    memset(look.third_colour, 0, sizeof(look.third_colour));
    look.cloud_light[0] = look.second_colour[1] = look.third_colour[2] = 1;
    look.sun = look.wisps = 0;
    look.cloud_amount = 0.5f;
    look.cloud_size = 0.5f;
    look.second_amount = 0.5f;
    look.streaks = look.separate = 1;
    rs64_sky_override = &look;
    scene(1);
    render(pixels);
    rs64_sky_override = NULL;
    for (i = 0; i < SIZE * SIZE; i++) {
        const u8 *p = &pixels[i * 4];
        int bright = 0;
        for (j = 0; j < 3; j++) {
            bright += p[j] > 40;
        }
        for (j = 0; j < 3 && bright == 1; j++) {
            only[j] += p[j] > 40;
        }
        mixed += bright > 1;
    }
    checkf(only[0] > 100 && only[1] > 100 && only[2] > 100, "%d, %d and %d pixels of each colour", only[0], only[1], only[2]);
    checkf(mixed < (only[0] + only[1] + only[2]) / 2, "%d pixels with two colours, %d with one", mixed, only[0] + only[1] + only[2]);
}

TEST(a_glow_stays_near_the_horizon) {
    static Rs64SkyLook looks[2];
    static u8 with[SIZE * SIZE * 4];
    int changed_low = 0;
    int changed_high = 0;
    int i;

    for (i = 0; i < 2; i++) {
        looks[i] = *rs64_sky_for(BARKHESH);
        looks[i].cloud_amount = looks[i].wisps = looks[i].sun = 0;
        looks[i].glow_colour[0] = 1;
        looks[i].glow_colour[1] = looks[i].glow_colour[2] = 0;
        looks[i].horizon_glow = (float)i;
        rs64_sky_override = &looks[i];
        scene(1);
        render(i ? with : pixels);
    }
    rs64_sky_override = NULL;
    for (i = 0; i < SIZE * SIZE; i++) {
        int high = pixels == at(pixels, 0, -1) ? i / SIZE >= SIZE / 2 : i / SIZE < SIZE / 2;
        int more = with[i * 4] > pixels[i * 4] + 40;
        changed_low += !high && more;
        changed_high += high && more;
    }
    checkf(changed_low > SIZE, "%d pixels glow near the horizon", changed_low);
    checkf(changed_high < changed_low / 4, "%d pixels glow high up, %d low", changed_high, changed_low);
}

static void change(const Rs64SkyLook *first, const Rs64SkyLook *second, float darker[2], float differ[2]) {
    int i;

    scene(1);
    render(before);
    rs64_sky_override = first;
    scene(1);
    render(before);
    rs64_sky_override = second;
    scene(1);
    render(pixels);
    rs64_sky_override = NULL;
    darker[0] = darker[1] = differ[0] = differ[1] = 0;
    for (i = 0; i < SIZE * SIZE; i++) {
        int row = i / SIZE;
        int by = before[i * 4 + 1] - pixels[i * 4 + 1];

        if (row < SIZE / 16 || row >= SIZE - SIZE / 16) {
            darker[row < SIZE / 16 ? 0 : 1] += (float)by * 16 / (SIZE * SIZE);
            differ[row < SIZE / 16 ? 0 : 1] += (float)abs(by) * 16 / (SIZE * SIZE);
        }
    }
}

TEST(a_storm_eye_opens_arcs_in_solid_cloud) {
    Rs64SkyLook solid = *rs64_sky_for(BARKHESH);
    Rs64SkyLook open;
    int bright[2] = {0, 0};
    float darker[2];
    float differ[2];
    int i;

    solid.cloud_amount = solid.cloud_brightness = 1;
    solid.breaks = solid.eye = solid.wisps = solid.sun = solid.second_amount = solid.separate = 0;
    for (i = 0; i < 3; i++) {
        solid.cloud_light[i] = solid.cloud_shade[i] = 0;
        solid.sky_low[i] = solid.sky_top[i] = 1;
    }
    open = solid;
    open.eye = 1;
    change(&solid, &open, darker, differ);
    for (i = 0; i < SIZE * SIZE; i++) {
        bright[0] += before[i * 4 + 1] > 160;
        bright[1] += pixels[i * 4 + 1] > 160;
    }
    checkf(bright[1] > bright[0] + SIZE * SIZE / 50, "%d bright pixels became %d", bright[0], bright[1]);
    checkf(differ[1] < 1, "the horizon changes by %g", (double)differ[1]);
}

TEST(clouds_can_be_darker_overhead) {
    Rs64SkyLook plain = *rs64_sky_for(BARKHESH);
    Rs64SkyLook dark;
    float darker[2];
    float differ[2];

    plain.cloud_amount = 1;
    plain.breaks = plain.overhead = 0;
    dark = plain;
    dark.overhead = 1;
    change(&plain, &dark, darker, differ);
    checkf(darker[0] > 3, "the top is darker by %g", (double)darker[0]);
    checkf(differ[1] < 0.5f, "the horizon changes by %g", (double)differ[1]);
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r != 0) {
        return r;
    }
    rs64_gles_set_grading(0);
    rs64_gles_set_glow(0);
    return rs64_test_run();
}
