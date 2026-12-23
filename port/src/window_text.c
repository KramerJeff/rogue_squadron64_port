#include <stdlib.h>
#include <string.h>

#include "bottom/snapshot.h"
#include "font.h"
#include "look_toggle.h"
#include "overlay.h"
#include "panel.h"
#include "quads.h"
#include "window_text.h"

#define FIRST 32
#define GLYPHS 96
#define ATLAS_W (GLYPHS * RS64_FONT_W)
#define LABEL_GAP 16
#define BLACK RS64_RGBA(0, 0, 0, 255)
#define SHADOW RS64_RGBA(0, 0, 0, 200)
#define WHITE RS64_RGBA(255, 255, 255, 255)
#define YELLOW RS64_RGBA(255, 224, 64, 255)

static u32 atlas[ATLAS_W * RS64_FONT_H];
static u64 atlas_key;

static int atlas_texture(Rs64GfxFrame *f) {
    u32 *copy = malloc(sizeof(atlas));
    int g, r, b;

    if (copy == NULL) {
        return -1;
    }
    if (atlas_key == 0) {
        for (g = 0; g < GLYPHS; g++) {
            unsigned char rows[RS64_FONT_H];
            if (!rs64_font_glyph((char)(FIRST + g), rows)) {
                continue;
            }
            for (r = 0; r < RS64_FONT_H; r++) {
                for (b = 0; b < RS64_FONT_W; b++) {
                    atlas[r * ATLAS_W + g * RS64_FONT_W + b] = (rows[r] & (0x10 >> b)) ? 0xFFFFFFFFu : 0;
                }
            }
        }
        atlas_key = rs64_quads_key(atlas, ATLAS_W, RS64_FONT_H);
    }
    memcpy(copy, atlas, sizeof(atlas));
    return rs64_quads_texture(f, copy, ATLAS_W, RS64_FONT_H, 0, atlas_key);
}

static void text(Rs64Quads *b, Rs64GfxDraw *d, const char *s, int columns, int x, int y, int scale, u32 c) {
    int i;

    for (i = 0; i < columns && s[i] != '\0'; i++) {
        unsigned char rows[RS64_FONT_H];
        int g = (unsigned char)s[i] - FIRST;
        int left = x + i * (RS64_FONT_W + 1) * scale;
        if (s[i] == ' ' || g < 0 || g >= GLYPHS || !rs64_font_glyph(s[i], rows)) {
            continue;
        }
        rs64_quads_quad(b, d, left, y, left + RS64_FONT_W * scale, y + RS64_FONT_H * scale, g * RS64_FONT_W, 0,
                        (g + 1) * RS64_FONT_W, RS64_FONT_H, c);
    }
}

static void frame_times(Rs64Quads *b, int font, const Rs64FrameStats *s, int w, int h, int tw, int th) {
    char lines[RS64_OVERLAY_LINES][16];
    int x, y, pw, ph, scale, l;
    Rs64GfxDraw *d;

    rs64_overlay_place(w, h, tw, th, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    rs64_quads_rect(b, x, y, x + pw, y + ph, BLACK);
    rs64_overlay_lines(s, lines);
    d = rs64_quads_draw(b, font);
    for (l = 0; l < RS64_OVERLAY_LINES; l++) {
        text(b, d, lines[l], RS64_OVERLAY_COLUMNS, x + RS64_OVERLAY_MARGIN * scale,
             y + (RS64_OVERLAY_MARGIN + l * (RS64_FONT_H + 2)) * scale, scale, YELLOW);
    }
}

static void panel(Rs64Quads *b, int font, int w, int h) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int count, sel, x, y, pw, ph, scale, l;
    Rs64GfxDraw *d;

    count = rs64_panel_text(lines, &sel);
    rs64_panel_place(w, h, &x, &y, &pw, &ph);
    scale = pw / RS64_PANEL_W;
    rs64_quads_rect(b, x, y, x + pw, y + ph, SHADOW);
    d = rs64_quads_draw(b, font);
    for (l = 0; l < count; l++) {
        text(b, d, lines[l], RS64_PANEL_COLUMNS, x + RS64_PANEL_MARGIN * scale,
             y + (RS64_PANEL_MARGIN + l * (RS64_FONT_H + 2)) * scale, scale, l == sel ? YELLOW : WHITE);
    }
}

static void look_label(Rs64Quads *b, int font, const char *label, int w, int h) {
    int scale = (w < h ? w : h) / 360;
    int columns = (int)strlen(label);
    int at = LABEL_GAP;

    scale = scale < 1 ? 1 : scale > 3 ? 3 : scale;
    rs64_quads_rect(b, at, at, at + (columns * (RS64_FONT_W + 1) - 1 + 2 * RS64_OVERLAY_MARGIN) * scale,
                    at + (RS64_FONT_H + 2 * RS64_OVERLAY_MARGIN) * scale, SHADOW);
    at += RS64_OVERLAY_MARGIN * scale;
    text(b, rs64_quads_draw(b, font), label, columns, at, at, scale, WHITE);
}

void rs64_window_text_build(Rs64GfxFrame *f, const Rs64FrameStats *stats, int w, int h, int tw, int th) {
    Rs64Quads b;
    const char *label = rs64_look_toggle_label();
    int open = rs64_panel_open();
    int font;

    rs64_quads_begin(&b, f, w, h, 1.0f);
    if (stats == NULL && label == NULL && !open) {
        return;
    }
    font = atlas_texture(f);
    if (font < 0) {
        return;
    }
    if (stats != NULL) {
        frame_times(&b, font, stats, w, h, tw, th);
    }
    if (label != NULL) {
        look_label(&b, font, label, w, h);
    }
    if (open) {
        panel(&b, font, w, h);
    }
}
