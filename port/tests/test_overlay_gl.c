#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gles/gles.h"
#include "../src/overlay.h"

#define W 2400
#define H 1080

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static int lit(const unsigned char *p) {
    return p[0] != 0 || p[1] != 0 || p[2] != 0;
}

TEST(overlay_draws_the_panel_right_of_the_picture) {
    static unsigned char panel[RS64_OVERLAY_W * RS64_OVERLAY_H * 4];
    Rs64FrameStats s = {60, 16.7, 50.0, 5.0};
    unsigned char *screen;
    GLuint fbo;
    GLuint rb;
    GLint read_binding;
    int x, y, pw, ph, scale;
    int px, py;
    int mismatches = 0;
    int outside = 0;
    int i;

    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    glViewport(0, 0, W, H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rs64_gles_framebuffer());

    rs64_overlay_draw(&s, 1, W, H, 1440, 1080);

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_binding);
    check((GLuint)read_binding == rs64_gles_framebuffer(), "the read framebuffer is put back");
    screen = malloc((size_t)W * H * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, screen);
    check(glGetError() == GL_NO_ERROR, "no GL error");

    rs64_overlay_place(W, H, 1440, 1080, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    rs64_overlay_render(&s, panel);
    for (py = 0; py < RS64_OVERLAY_H; py++) {
        for (px = 0; px < RS64_OVERLAY_W; px++) {
            int sx = x + px * scale + scale / 2;
            int sy = H - 1 - (y + py * scale + scale / 2);
            if (lit(panel + (py * RS64_OVERLAY_W + px) * 4) != lit(screen + ((size_t)sy * W + sx) * 4)) {
                mismatches++;
            }
        }
    }
    for (i = 0; i < W * H; i++) {
        int sx = i % W;
        int sy = H - 1 - i / W;
        if (lit(screen + (size_t)i * 4) && (sx < x || sx >= x + pw || sy < y || sy >= y + ph)) {
            outside++;
        }
    }
    printf("panel at %d,%d %dx%d, %d mismatched pixels, %d lit outside\n", x, y, pw, ph, mismatches, outside);
    check(mismatches == 0, "the screen shows the panel the right way up, pixel for pixel");
    check(outside == 0, "nothing is drawn outside the panel");
    check(x >= 1920, "the panel is right of the picture");
    free(screen);
}

int main(void) {
    if (rs64_gles_offscreen_init(320, 240) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    return rs64_test_run();
}
