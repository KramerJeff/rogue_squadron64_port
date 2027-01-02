#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>
#include <GLES3/gl3.h>

#include "../src/png.h"
#include "../src/present.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static void green_frame(Rs64GfxFrame *f) {
    static const float corners[6][2] = {{0, 0}, {320, 0}, {320, 240}, {0, 0}, {320, 240}, {0, 240}};
    Gfx cc = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    Rs64GfxDraw *d;
    Rs64GfxVertex *v;
    int i;

    rs64_gfx_frame_reset(f);
    f->width = 320;
    f->height = 240;
    f->cimg = 0x10100000;
    d = rs64_gfx_frame_add_draw(f);
    memset(d, 0, sizeof(*d));
    d->othermode_h = G_CYC_1CYCLE;
    d->othermode_l = G_RM_OPA_SURF | G_RM_OPA_SURF2;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture[0] = d->texture[1] = -1;
    d->screen_space = 1;
    d->cimg = f->cimg;
    d->first_vertex = 0;
    d->vertex_count = 6;
    v = rs64_gfx_frame_add_vertices(f, 6);
    for (i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = corners[i][0];
        v[i].y = corners[i][1];
        v[i].w = 1;
        v[i].g = 255;
        v[i].a = 255;
    }
}

TEST(no_display_falls_back) {
    unsetenv("DISPLAY");
    unsetenv("WAYLAND_DISPLAY");
    check(rs64_present_start(RS64_PRESENT_WINDOW, 320, 240) == RS64_PRESENT_HEADLESS,
          "no_display_falls_back: a window without a display runs headless");
}

static int submit_then_read(void) {
    static Rs64GfxFrame frame;
    char path[512];
    int fd;
    u8 *rgba = NULL;
    int w = 0;
    int h = 0;
    int mode;
    snprintf(path, sizeof(path), "%s/rs64_present_XXXXXX", getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp");
    fd = mkstemp(path);

    if (fd < 0) {
        check(0, "submit_then_read: temporary file");
        return 0;
    }
    close(fd);
    mode = rs64_present_start(RS64_PRESENT_OFFSCREEN, 0, 0);
    if (mode == RS64_PRESENT_HEADLESS) {
        unlink(path);
        return 77;
    }
    check(mode == RS64_PRESENT_OFFSCREEN, "submit_then_read: off screen mode starts");
    green_frame(&frame);
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    check(rs64_present_write_screenshot(path) == 0, "submit_then_read: screenshot written");
    check(rs64_present_presented() == 1, "submit_then_read: one frame presented");
    check(rs64_png_read(path, &rgba, &w, &h) == 0 && w == 320 && h == 240, "submit_then_read: 320x240 PNG");
    if (rgba != NULL) {
        const u8 *p = &rgba[(120 * 320 + 160) * 4];
        check(p[0] == 0 && p[1] == 255 && p[2] == 0, "submit_then_read: the screenshot is green");
    }
    free(rgba);
    rgba = NULL;
    green_frame(&frame);
    frame.width = 512;
    frame.height = 448;
    {
        OSViMode m;
        Rs64GfxVertex *v = frame.vertices;
        int i;
        memset(&m, 0, sizeof(m));
        m.comRegs.ctrl = 0x3056;
        m.comRegs.width = 1024;
        m.fldRegs[0].origin = 1024;
        m.fldRegs[0].yScale = 0x400;
        m.fldRegs[0].vStart = (51u << 16) | 493;
        check(rs64_vi_place(&m, 512, &frame.vi) == 1, "vi_placed: title mode placed");
        for (i = 0; i < 6; i++) {
            v[i].x = v[i].x * 512 / 320;
            v[i].y = v[i].y * 448 / 240;
        }
    }
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    check(rs64_present_write_screenshot(path) == 0, "vi_placed: screenshot written");
    check(rs64_png_read(path, &rgba, &w, &h) == 0 && w == 320 && h == 240, "vi_placed: 320x240 PNG");
    if (rgba != NULL) {
        check(rgba[(4 * 320 + 160) * 4 + 1] == 0, "vi_placed: black above the picture");
        check(rgba[(7 * 320 + 160) * 4 + 1] == 0, "vi_placed: row 7 still black");
        check(rgba[(8 * 320 + 160) * 4 + 1] == 255, "vi_placed: picture starts on row 8");
        check(rgba[(228 * 320 + 160) * 4 + 1] == 255, "vi_placed: picture ends on row 228");
        check(rgba[(229 * 320 + 160) * 4 + 1] == 0, "vi_placed: black from row 229");
        check(rgba[(236 * 320 + 160) * 4 + 1] == 0, "vi_placed: black below the picture");
    }
    free(rgba);
    rgba = NULL;
    rs64_present_set_render_size(640, 480);
    green_frame(&frame);
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    check(rs64_present_write_screenshot(path) == 0, "render_size: screenshot written");
    check(rs64_png_read(path, &rgba, &w, &h) == 0 && w == 640 && h == 480, "render_size: 640x480 PNG after the size changes");
    if (rgba != NULL) {
        int i;
        int green = 0;
        for (i = 0; i < 640 * 480; i++) {
            green += rgba[i * 4] == 0 && rgba[i * 4 + 1] == 255 && rgba[i * 4 + 2] == 0;
        }
        check(green == 640 * 480, "render_size: every pixel of the bigger frame is green");
    }
    free(rgba);
    rgba = NULL;
    rs64_present_set_render_size(0, 0);
    green_frame(&frame);
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    check(rs64_present_write_screenshot(path) == 0, "render_size: screenshot written after going back");
    check(rs64_png_read(path, &rgba, &w, &h) == 0 && w == 320 && h == 240, "render_size: back to 320x240 off screen");
    free(rgba);
    unlink(path);
    return 0;
}

static void striped_ground(Rs64GfxFrame *f) {
    static u32 stripes[64 * 64];
    static Rs64GfxTexture texture;
    Gfx cc = gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA);
    Rs64GfxDraw *d;
    int i;

    for (i = 0; i < 64 * 64; i++) {
        stripes[i] = i % 2 ? 0xFFFFFFFFu : 0xFF000000u;
    }
    green_frame(f);
    texture.width = texture.height = 64;
    texture.rgba = stripes;
    texture.key = 0x57121BE5;
    f->textures = &texture;
    f->texture_count = f->texture_cap = 1;
    d = &f->draws[0];
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = 0;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 1;
    d->texture[0] = 0;
    d->screen_space = 0;
    d->st_in_texels = d->terrain = 1;
    d->viewport_scale[0] = d->viewport_trans[0] = 160;
    d->viewport_scale[1] = d->viewport_trans[1] = 120;
    for (i = 0; i < 6; i++) {
        Rs64GfxVertex *v = &f->vertices[i];
        v->s = v->x * 5.3f;
        v->t = v->y * 5.3f;
        v->x = v->x / 160 - 1;
        v->y = v->y / 120 - 1;
    }
}

static long stripes_shown(int filter) {
    static Rs64GfxFrame frame;
    char path[512];
    u8 *rgba = NULL;
    int fd;
    int w = 0;
    int h = 0;
    int i;
    long apart = 0;

    snprintf(path, sizeof(path), "%s/rs64_present_XXXXXX", getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp");
    fd = mkstemp(path);
    if (fd < 0) {
        check(0, "stripes: temporary file");
        return -1;
    }
    close(fd);
    rs64_settings_set(RS64_SET_TEXTURE_FILTER, filter);
    memset(&frame, 0, sizeof(frame));
    striped_ground(&frame);
    rs64_present_submit(&frame);
    memset(&frame, 0, sizeof(frame));
    rs64_present_show(0x10100000);
    check(rs64_present_write_screenshot(path) == 0, "stripes: screenshot written");
    check(rs64_png_read(path, &rgba, &w, &h) == 0, "stripes: PNG read");
    for (i = 1; rgba != NULL && i < w * h; i++) {
        apart += i % w ? abs(rgba[i * 4] - rgba[(i - 1) * 4]) : 0;
    }
    free(rgba);
    unlink(path);
    return w * h > 0 ? apart / (w * h) : -1;
}

TEST(surface_lost_and_restored) {
    check(rs64_present_surface_ok(), "the surface starts usable");
    rs64_present_surface_lost();
    check(!rs64_present_surface_ok(), "the surface is lost");
    rs64_present_surface_restored();
    check(rs64_present_surface_ok(), "the surface is restored");
}

static int skipped;

TEST(submit_then_read_off_screen) {
    if (submit_then_read() == 77) {
        fprintf(stderr, "no EGL display; skipping the off screen case\n");
        skipped = 1;
    }
}

TEST(texture_filter_follows_the_setting_live) {
    long first;
    long sharp;
    long again;

    if (skipped) {
        return;
    }
    rs64_settings_reset();
    first = stripes_shown(RS64_FILTER_N64);
    sharp = stripes_shown(RS64_FILTER_SHARP);
    again = stripes_shown(RS64_FILTER_N64);
    checkf(first > 40 && sharp >= 0 && sharp < first / 10, "the stripes shimmer by %ld at N64 and %ld at SHARP", first, sharp);
    checkf(again == first, "back at N64: %ld, want %ld", again, first);
}

static int marks(void *arg) {
    rs64_scene_marks_latch();
    return rs64_scene_marks();
}

static int marks_after_a_frame(int look) {
    static Rs64GfxFrame frame;

    rs64_settings_set(RS64_SET_LOOK, look);
    green_frame(&frame);
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    return rs64_present_run(marks, NULL);
}

TEST(scene_marks_follow_the_look) {
    if (skipped) {
        return;
    }
    rs64_settings_reset();
    check(marks_after_a_frame(RS64_LOOK_N64) == 0, "marks: off at N64");
    check(marks_after_a_frame(RS64_LOOK_REMASTER) == 1, "marks: on at REMASTER");
    check(marks_after_a_frame(RS64_LOOK_N64) == 0, "marks: off again");
}

static int middle_green(void *arg) {
    u8 pixel[4] = {0};

    glReadPixels(160, 120, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    return pixel[1];
}

static int green_after_a_frame(int green) {
    static Rs64GfxFrame frame;
    int i;

    green_frame(&frame);
    for (i = 0; i < 6; i++) {
        frame.vertices[i].g = green;
    }
    rs64_present_submit(&frame);
    rs64_present_show(0x10100000);
    return rs64_present_run(middle_green, NULL);
}

TEST(draws_one_frame_in_a_few_until_the_run_ends) {
    u32 before = rs64_present_presented();
    int drawn[8];
    int count = 0;
    int i;

    if (skipped) {
        return;
    }
    rs64_settings_reset();
    check(green_after_a_frame(1) == 1, "draw_every: every frame is drawn at first");
    check(green_after_a_frame(2) == 2, "draw_every: and the next one");
    check(rs64_present_draw_every("4") == 1, "draw_every: 4 is taken");
    for (i = 0; i < 8; i++) {
        drawn[i] = green_after_a_frame(10 + i) == 10 + i;
        count += drawn[i];
    }
    checkf(count == 2, "draw_every: %d of 8 frames drawn at 4, want 2", count);
    for (i = 0; i < 4; i++) {
        check(drawn[i] == drawn[i + 4], "draw_every: the drawn frames are 4 apart");
    }
    check(rs64_present_presented() == before + 10, "draw_every: a frame that is not drawn still counts as shown");
    rs64_present_screenshot_at_exit("unused.png");
    check(rs64_present_exit_after_frames(1000) == 1, "draw_every: the end of the run is set");
    for (i = 0; i < 5; i++) {
        check(green_after_a_frame(30 + i) == 30 + i, "draw_every: every frame is drawn once the end is set");
    }
    check(rs64_present_draw_every("1") == 1, "draw_every: back to 1");
    check(!rs64_present_draw_every("0") && !rs64_present_draw_every("1001") && !rs64_present_draw_every("x") &&
              !rs64_present_draw_every(""), "draw_every: bad numbers are refused");
}

int main(void) {
    int result = rs64_test_run();

    return skipped && result == 0 ? 77 : result;
}
