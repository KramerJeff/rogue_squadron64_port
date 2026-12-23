#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/art.h"
#include "../src/bottom/layout.h"
#include "../src/gles/gles.h"
#include "../src/quads.h"

#include "logo_asset.h"
#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxFrame frame;

void rs64_gfx_texture_epoch_bump(void) {
}

int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size) {
    (void)path;
    *data = malloc(sizeof(logo_asset));
    memcpy(*data, logo_asset, sizeof(logo_asset));
    *size = sizeof(logo_asset);
    return 1;
}

static void draw(Rs64GlesTarget *t, u8 *out) {
    Rs64Quads b;
    int texture;

    rs64_quads_begin(&b, &frame, RS64_BOTTOM_W, RS64_BOTTOM_H, 1.0f);
    texture = rs64_bottom_logo_texture(&frame);
    if (texture >= 0) {
        rs64_quads_image(&b, texture, RS64_LAYOUT_LOGO_X, RS64_LAYOUT_LOGO_Y, RS64_LAYOUT_LOGO_X + RS64_LAYOUT_LOGO_W,
                         RS64_LAYOUT_LOGO_Y + RS64_LAYOUT_LOGO_H, 0xFFFFFFFF);
    }
    rs64_gles_draw_frame_to(t, &frame);
    rs64_gles_target_read_rgba(t, out);
}

static int is(const u8 *p, int x, int y, u8 r, u8 g, u8 b) {
    p += (y * RS64_BOTTOM_W + x) * 4;
    return p[0] == r && p[1] == g && p[2] == b;
}

static void look(const u8 *p, const char *when) {
    int left = RS64_LAYOUT_LOGO_X, top = RS64_LAYOUT_LOGO_Y;
    int right = left + RS64_LAYOUT_LOGO_W - 1, bottom = top + RS64_LAYOUT_LOGO_H - 1;

    checkf(is(p, left, top, 0, 0, 0), "%s: the clear rows stay black", when);
    checkf(is(p, left, top + 8 * 3, 200, 30, 40), "%s: the left edge at full brightness", when);
    checkf(is(p, right, bottom, 250, 200, 20), "%s: the right edge at full brightness", when);
    checkf(is(p, left - 1, bottom, 0, 0, 0) && is(p, right + 1, bottom, 0, 0, 0), "%s: black beside it", when);
    checkf(is(p, 620, bottom + 1, 0, 0, 0), "%s: black under it", when);
}

TEST(the_logo_comes_back_after_a_context_loss) {
    Rs64GlesTarget *t = rs64_gles_target_create(RS64_BOTTOM_W, RS64_BOTTOM_H);
    u8 *p = malloc(RS64_BOTTOM_W * RS64_BOTTOM_H * 4);

    make_logo_asset();
    rs64_bottom_logo_load();
    if (check(t != NULL && p != NULL, "a bottom target")) {
        draw(t, p);
        look(p, "first");
        rs64_gles_context_lost();
        check(rs64_gles_target_init(64, 48) == 0, "the top target is rebuilt after the loss");
        memset(p, 0, RS64_BOTTOM_W * RS64_BOTTOM_H * 4);
        draw(t, p);
        look(p, "after a context loss");
    }
    rs64_gles_target_destroy(t);
    free(p);
}

int main(void) {
    if (rs64_gles_offscreen_init(64, 48) != 0) {
        printf("SKIP: no EGL\n");
        return 77;
    }
    return rs64_test_run();
}
