#include <math.h>
#include <string.h>

#include "../controls.h"
#include "art.h"
#include "draw.h"
#include "layout.h"
#include "page.h"
#include "page_hints.h"

#define ARROW_W 16.0f
#define ARROW_H 13.0f
#define GAP 14.0f
#define NAME_RISE 16.0f
#define KEY_H 30.0f
#define KEY_PAD 10.0f
#define KEY_DROP 6.0f
#define KEY_LINE 2.0f
#define DOT_STEP 30.0f
#define DOT_HERE 8.0f
#define DOT_OTHER 6.0f
#define TURN 6.2831853f

static const char *const names[RS64_PAGES] = {
    [RS64_PAGE_FLIGHT] = "FLIGHT",
    [RS64_PAGE_PERFORMANCE] = "PERFORMANCE",
    [RS64_PAGE_MEDALS] = "MEDALS",
};

static float place(float *at, float dir, float width) {
    float left = dir > 0.0f ? *at - width : *at;

    *at -= dir * (width + GAP);
    return left;
}

static void arrow(Rs64Quads *b, float tip, float dir) {
    Rs64GfxDraw *d = rs64_quads_draw(b, -1);
    float back = tip - dir * ARROW_W;

    rs64_quads_vertex(b, d, back, RS64_LAYOUT_HINT_MIDDLE - ARROW_H, 0, 0, GOLD);
    rs64_quads_vertex(b, d, tip, RS64_LAYOUT_HINT_MIDDLE, 0, 0, GOLD);
    rs64_quads_vertex(b, d, back, RS64_LAYOUT_HINT_MIDDLE + ARROW_H, 0, 0, GOLD);
}

static void key(Rs64Quads *b, const char *s, float x, float width) {
    float y = RS64_LAYOUT_HINT_MIDDLE - KEY_H / 2.0f;

    rs64_quads_rect(b, x, y, x + width, y + KEY_LINE, DONE);
    rs64_quads_rect(b, x, y + KEY_H - KEY_LINE, x + width, y + KEY_H, DONE);
    rs64_quads_rect(b, x, y + KEY_LINE, x + KEY_LINE, y + KEY_H - KEY_LINE, DONE);
    rs64_quads_rect(b, x + width - KEY_LINE, y + KEY_LINE, x + width, y + KEY_H - KEY_LINE, DONE);
    rs64_bottom_text(b, RS64_OBJECTIVE_FONT, s, (int)strlen(s), RS64_OBJECTIVE_SCALE, x + KEY_PAD, y + KEY_DROP, GOLD);
}

static void neighbour(Rs64Quads *b, int page, Rs64N64Button button, float edge, float dir) {
    const char *source = rs64_controls_source_name(rs64_controls_binding(button));
    float name_w = (float)rs64_bottom_text_width(RS64_HEADING_FONT, names[page], RS64_HEADING_SCALE);
    float key_w = (float)rs64_bottom_text_width(RS64_OBJECTIVE_FONT, source, RS64_OBJECTIVE_SCALE) + 2.0f * KEY_PAD;
    float at = edge - dir * (ARROW_W + GAP);

    arrow(b, edge, dir);
    rs64_bottom_text(b, RS64_HEADING_FONT, names[page], (int)strlen(names[page]), RS64_HEADING_SCALE, place(&at, dir, name_w),
                     RS64_LAYOUT_HINT_MIDDLE - NAME_RISE, DONE);
    key(b, source, place(&at, dir, key_w), key_w);
}

static void dot(Rs64Quads *b, float x, float r, u32 c) {
    Rs64GfxDraw *d = rs64_quads_draw(b, -1);
    int i;

    for (i = 0; i < RS64_HINT_DOT_CORNERS / 3; i++) {
        float a0 = TURN * (float)(i * 3) / RS64_HINT_DOT_CORNERS, a1 = TURN * (float)(i * 3 + 3) / RS64_HINT_DOT_CORNERS;

        rs64_quads_vertex(b, d, x, RS64_LAYOUT_HINT_MIDDLE, 0, 0, c);
        rs64_quads_vertex(b, d, x + r * cosf(a0), RS64_LAYOUT_HINT_MIDDLE + r * sinf(a0), 0, 0, c);
        rs64_quads_vertex(b, d, x + r * cosf(a1), RS64_LAYOUT_HINT_MIDDLE + r * sinf(a1), 0, 0, c);
    }
}

static void dots(Rs64Quads *b, int page, int medals) {
    int count = 0;
    float x;
    int i;

    for (i = 0; i < RS64_PAGES; i++) {
        count += rs64_bottom_page_there(i, medals);
    }
    x = (RS64_BOTTOM_W - (float)(count - 1) * DOT_STEP) / 2.0f;
    for (i = 0; i < RS64_PAGES; i++) {
        if (rs64_bottom_page_there(i, medals)) {
            dot(b, x, i == page ? DOT_HERE : DOT_OTHER, i == page ? GOLD : RULE);
            x += DOT_STEP;
        }
    }
}

void rs64_page_hints_draw(Rs64Quads *b, int page, int medals) {
    int prev, next;

    rs64_bottom_page_around(page, medals, &prev, &next);
    if (next == RS64_PAGE_NONE) {
        return;
    }
    if (prev != RS64_PAGE_NONE) {
        neighbour(b, prev, RS64_N64_PAGE_BACK, RS64_LAYOUT_HINT_LEFT, -1.0f);
    }
    neighbour(b, next, RS64_N64_PAGE, RS64_LAYOUT_HINT_RIGHT, 1.0f);
    dots(b, page, medals);
}
