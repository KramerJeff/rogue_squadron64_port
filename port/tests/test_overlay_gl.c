#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/font.h"
#include "../src/gles/gles.h"
#include "../src/overlay.h"
#include "../src/panel.h"
#include "../src/png.h"
#include "../src/window_text.h"

#define W 2400
#define H 1080

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxFrame frame;
static GLuint fbo;
static unsigned char *screen;

void rs64_gfx_texture_epoch_bump(void) {
}

static void target(void) {
    GLuint rb;

    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    screen = malloc((size_t)W * H * 4);
}

static void draw(const Rs64FrameStats *s) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, W, H);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.2f, 0.4f, 0.6f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rs64_gles_framebuffer());
    rs64_window_text_build(&frame, s, W, H, 1440, 1080);
    rs64_gles_draw_frame_over(&frame, W, H);
}

static void read_screen(void) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, screen);
}

static int lit_in(const char *line, int columns, int col, int row) {
    unsigned char rows[RS64_FONT_H];
    int c = col / (RS64_FONT_W + 1);
    int b = col % (RS64_FONT_W + 1);
    if (c >= columns || c >= (int)strlen(line) || b >= RS64_FONT_W || row < 0 || row >= RS64_FONT_H) {
        return 0;
    }
    return rs64_font_glyph(line[c], rows) && (rows[row] & (0x10 >> b));
}

static const unsigned char *at(int x, int y) {
    return screen + ((size_t)(H - 1 - y) * W + x) * 4;
}

static int is(const unsigned char *p, int r, int g, int b) {
    return p[0] == r && p[1] == g && p[2] == b;
}

TEST(overlay_draws_the_panel_right_of_the_picture) {
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    char lines[RS64_OVERLAY_LINES][16];
    GLint read_binding;
    int x, y, pw, ph, scale;
    int px, py;
    int mismatches = 0;
    int outside = 0;
    int i;

    draw(&s);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_binding);
    check((GLuint)read_binding == rs64_gles_framebuffer(), "the read framebuffer is kept");
    read_screen();
    check(glGetError() == GL_NO_ERROR, "no GL error");

    rs64_overlay_place(W, H, 1440, 1080, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    rs64_overlay_lines(&s, lines);
    for (py = 0; py < ph; py++) {
        for (px = 0; px < pw; px++) {
            int cx = px / scale - RS64_OVERLAY_MARGIN;
            int cy = py / scale - RS64_OVERLAY_MARGIN;
            int line = cy >= 0 ? cy / (RS64_FONT_H + 2) : -1;
            int lit = cx >= 0 && line >= 0 && line < RS64_OVERLAY_LINES &&
                      lit_in(lines[line], RS64_OVERLAY_COLUMNS, cx, cy % (RS64_FONT_H + 2));
            if (!(lit ? is(at(x + px, y + py), 255, 224, 64) : is(at(x + px, y + py), 0, 0, 0))) {
                mismatches++;
            }
        }
    }
    for (i = 0; i < W * H; i++) {
        int sx = i % W;
        int sy = i / W;
        if (!is(at(sx, sy), 51, 102, 153) && (sx < x || sx >= x + pw || sy < y || sy >= y + ph)) {
            outside++;
        }
    }
    printf("panel at %d,%d %dx%d, %d mismatched pixels, %d changed outside\n", x, y, pw, ph, mismatches, outside);
    check(mismatches == 0, "the screen shows the panel the right way up, pixel for pixel");
    check(outside == 0, "nothing is drawn outside the panel");
    check(x >= 1920, "the panel is right of the picture");
}

static void tap(u32 buttons) {
    RS64InputState in;
    memset(&in, 0, sizeof(in));
    in.buttons = buttons;
    rs64_panel_input(&in);
    memset(&in, 0, sizeof(in));
    rs64_panel_input(&in);
}

static void check_panel(const char *what) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int x, y, pw, ph, scale, sel, count, px, py;
    int mismatches = 0;

    check(rs64_panel_open(), "the panel is open");
    draw(NULL);
    read_screen();
    rs64_panel_place(W, H, &x, &y, &pw, &ph);
    scale = pw / RS64_PANEL_W;
    count = rs64_panel_text(lines, &sel);
    for (py = 0; py < ph; py++) {
        for (px = 0; px < pw; px++) {
            int cx = px / scale - RS64_PANEL_MARGIN;
            int cy = py / scale - RS64_PANEL_MARGIN;
            int line = cy >= 0 ? cy / (RS64_FONT_H + 2) : -1;
            int lit = cx >= 0 && line >= 0 && line < count &&
                      lit_in(lines[line], RS64_PANEL_COLUMNS, cx, cy % (RS64_FONT_H + 2));
            const unsigned char *p = at(x + px, y + py);
            int ok = !lit ? abs(p[0] - 11) <= 1 && abs(p[1] - 22) <= 1 && abs(p[2] - 33) <= 1
                     : line == sel ? is(p, 255, 224, 64)
                                   : is(p, 255, 255, 255);
            mismatches += !ok;
        }
    }
    printf("%s at %d,%d %dx%d, %d mismatched pixels\n", what, x, y, pw, ph, mismatches);
    checkf(mismatches == 0, "%s shows its rows over a darkened picture, pixel for pixel", what);
}

static void write_screen(const char *path) {
    u8 *flipped = malloc((size_t)W * H * 4);
    int y;
    for (y = 0; y < H; y++) {
        memcpy(flipped + (size_t)y * W * 4, at(0, y), (size_t)W * 4);
    }
    checkf(rs64_png_write(path, flipped, W, H) == 0, "%s is written", path);
    free(flipped);
}

TEST(settings_panel_blends_over_the_picture) {
    tap(RS64_PAD_BACK);
    rs64_panel_set_hidden(RS64_SET_DRAW_DISTANCE, 1);
    rs64_settings_set(RS64_SET_WIDESCREEN, RS64_WIDE_FILL);
    rs64_settings_set(RS64_SET_HD_TEXTURES, 1);
    rs64_settings_set(RS64_SET_MENU_ART, RS64_ART_ORIGINAL);
    rs64_settings_set(RS64_SET_TEXTURE_FILTER, RS64_FILTER_SHARP);
    tap(RS64_PAD_DPAD_UP);
    check(rs64_panel_selected() == RS64_SET_MEDAL_PAGE, "MEDAL PAGE is the last row of GRAPHICS");
    check_panel("GRAPHICS page");
    write_screen("panel_graphics.png");
    tap(RS64_PAD_DPAD_DOWN);
    rs64_settings_reset();
    rs64_panel_set_hidden(RS64_SET_DRAW_DISTANCE, 0);
    check_panel("settings panel");
    tap(RS64_PAD_BACK);
}

TEST(controls_page_pixel_for_pixel) {
    tap(RS64_PAD_BACK);
    tap(RS64_PAD_RB);
    check(rs64_panel_page() == RS64_PANEL_PAGE_CONTROLS, "the page is CONTROLS");
    check_panel("CONTROLS page");
    write_screen("panel_controls.png");
    tap(RS64_PAD_LB);
    tap(RS64_PAD_BACK);
}

TEST(look_page_pixel_for_pixel) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int s;
    for (s = RS64_SET_LOOK + 1; s < RS64_SET_BOTTOM_LOGO; s++) {
        rs64_panel_set_hidden((Rs64Setting)s, 1);
    }
    tap(RS64_PAD_BACK);
    tap(RS64_PAD_RB);
    tap(RS64_PAD_RB);
    rs64_panel_lines(lines);
    check(strcmp(lines[2], "  NO REMASTER EFFECTS YET") == 0, "the page is LOOK, with its note");
    check(strcmp(lines[3], "  BOTTOM LOGO               ON") == 0, "and the logo's row under it");
    check_panel("LOOK page");
    write_screen("panel_look.png");
    tap(RS64_PAD_LB);
    tap(RS64_PAD_LB);
    tap(RS64_PAD_BACK);
    for (s = RS64_SET_LOOK + 1; s < RS64_SET_BOTTOM_LOGO; s++) {
        rs64_panel_set_hidden((Rs64Setting)s, 0);
    }
}

TEST(overlay_and_panel_cost_few_draws_and_no_uploads) {
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    RS64InputState in;
    unsigned long long draws, uploads;

    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_BACK;
    rs64_panel_input(&in);
    memset(&in, 0, sizeof(in));
    rs64_panel_input(&in);
    draw(&s);
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    s.fps = 59;
    draw(&s);
    rs64_perf_frame_end();
    draws = rs64_perf_last()->counter[RS64_PERF_DRAWS];
    uploads = rs64_perf_last()->counter[RS64_PERF_TEX_UPLOADS];
    rs64_perf_enable(0);
    checkf(draws <= 4, "the overlay and the panel take %llu draws, want 4 at most", draws);
    checkf(uploads == 0, "changed text uploads %llu textures, want none", uploads);
    in.buttons = RS64_PAD_BACK;
    rs64_panel_input(&in);
    memset(&in, 0, sizeof(in));
    rs64_panel_input(&in);
}

int main(void) {
    if (rs64_gles_offscreen_init(320, 240) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    target();
    return rs64_test_run();
}
