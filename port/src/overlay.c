#include <stdio.h>
#include <string.h>

#include "font.h"
#include "overlay.h"
#include "present.h"
#include "settings.h"

#define GAP 16
#define BAR_SCALE_MAX 5
#define CORNER_SCALE_MAX 3

void rs64_overlay_toggle(void) {
    rs64_settings_set(RS64_SET_FRAME_TIMES, !rs64_settings_get(RS64_SET_FRAME_TIMES));
}

void rs64_overlay_set(int on) {
    rs64_settings_set(RS64_SET_FRAME_TIMES, on ? 1 : 0);
}

int rs64_overlay_on(void) {
    return rs64_settings_get(RS64_SET_FRAME_TIMES);
}

static int clamp(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

void rs64_overlay_place(int w, int h, int tw, int th, int *x, int *y, int *pw, int *ph) {
    int vx;
    int vy;
    int vw;
    int vh;
    int bar;
    int scale;

    rs64_viewport_target(w, h, rs64_settings_get(RS64_SET_WIDESCREEN), tw, th, &vx, &vy, &vw, &vh);
    bar = w - (vx + vw);
    scale = (bar - 2 * GAP) / RS64_OVERLAY_W;
    if (scale >= 1) {
        scale = clamp(scale, 1, BAR_SCALE_MAX);
        *pw = RS64_OVERLAY_W * scale;
        *ph = RS64_OVERLAY_H * scale;
        *x = vx + vw + (bar - *pw) / 2;
        *y = GAP;
        return;
    }
    scale = clamp((w < h ? w : h) / 360, 1, CORNER_SCALE_MAX);
    *pw = RS64_OVERLAY_W * scale;
    *ph = RS64_OVERLAY_H * scale;
    *x = w - *pw - GAP;
    *y = GAP;
    if (*x < 0) {
        *x = 0;
    }
    if (*y + *ph > h) {
        *y = 0;
    }
}

static double cap_ms(double v) {
    return v < 0 ? 0 : v > 999.9 ? 999.9 : v;
}

void rs64_overlay_lines(const Rs64FrameStats *s, char lines[RS64_OVERLAY_LINES][16]) {
    snprintf(lines[0], 16, "FPS %d", clamp(s->fps, 0, 999));
    snprintf(lines[1], 16, "AVG %.1f", cap_ms(s->avg_ms));
    snprintf(lines[2], 16, "MAX %.1f", cap_ms(s->worst_ms));
    snprintf(lines[3], 16, "DRAW %.1f", cap_ms(s->render_ms));
}

int rs64_overlay_glyph(char c, unsigned char rows[RS64_OVERLAY_GLYPH_H]) {
    return rs64_font_glyph(c, rows);
}
