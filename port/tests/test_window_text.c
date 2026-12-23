#include <stdio.h>
#include <string.h>

#include <PR/mbi.h>

#include "../src/font.h"
#include "../src/gfx/gfx.h"
#include "../src/look_toggle.h"
#include "../src/overlay.h"
#include "../src/panel.h"
#include "../src/settings.h"
#include "../src/window_text.h"

#include "rs64_test.h"

#define W 2400
#define H 1080

static Rs64GfxFrame frame;

void rs64_gfx_texture_epoch_bump(void) {
}

static u32 colour(const Rs64GfxVertex *v) {
    return (u32)v->r | ((u32)v->g << 8) | ((u32)v->b << 16) | ((u32)v->a << 24);
}

static int rect_at(const Rs64GfxDraw *d, float x0, float y0, float x1, float y1) {
    int i;
    if (d->vertex_count != 6) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        const Rs64GfxVertex *v = &frame.vertices[d->first_vertex + i];
        if ((v->x != x0 && v->x != x1) || (v->y != y0 && v->y != y1)) {
            return 0;
        }
    }
    return 1;
}

static int glyph_chars(const char *s, int columns) {
    unsigned char rows[RS64_FONT_H];
    int n = 0;
    int c;
    for (c = 0; c < columns && s[c] != '\0'; c++) {
        n += s[c] != ' ' && rs64_font_glyph(s[c], rows);
    }
    return n;
}

static int glyphs_match_font(const Rs64GfxDraw *d) {
    const Rs64GfxTexture *t = &frame.textures[d->texture[0]];
    u32 q;
    for (q = 0; q < d->vertex_count / 6; q++) {
        const Rs64GfxVertex *v = &frame.vertices[d->first_vertex + q * 6];
        const Rs64GfxVertex *far = &frame.vertices[d->first_vertex + q * 6 + 2];
        int s0 = (int)v->s;
        int t0 = (int)v->t;
        int found = 0;
        int ch;
        if ((int)far->s - s0 != RS64_FONT_W || (int)far->t - t0 != RS64_FONT_H) {
            return 0;
        }
        for (ch = 32; ch < 127 && !found; ch++) {
            unsigned char rows[RS64_FONT_H];
            int r, b, same = 1;
            if (!rs64_font_glyph((char)ch, rows)) {
                continue;
            }
            for (r = 0; r < RS64_FONT_H; r++) {
                for (b = 0; b < RS64_FONT_W; b++) {
                    u32 texel = t->rgba[(t0 + r) * t->width + s0 + b];
                    same &= texel == ((rows[r] & (0x10 >> b)) ? 0xFFFFFFFFu : 0u);
                }
            }
            found = same;
        }
        if (!found) {
            return 0;
        }
    }
    return 1;
}

static void tap(u32 buttons) {
    RS64InputState s;
    memset(&s, 0, sizeof(s));
    s.buttons = buttons;
    rs64_panel_input(&s);
    memset(&s, 0, sizeof(s));
    rs64_panel_input(&s);
}

TEST(nothing_to_draw) {
    rs64_window_text_build(&frame, NULL, W, H, 1440, 1080);
    check(frame.draw_count == 0, "no frame times and no panel: nothing is drawn");
    check(frame.width == W && frame.height == H, "the frame is the window's size");
}

TEST(frame_times_draw_text_on_black) {
    Rs64FrameStats s = {60, 16.7, 16.7, 5.0};
    char lines[RS64_OVERLAY_LINES][16];
    int x, y, pw, ph, scale, l, quads = 0, inside = 1, yellow = 1;
    const Rs64GfxDraw *text;
    u32 i;

    rs64_window_text_build(&frame, &s, W, H, 1440, 1080);
    rs64_overlay_place(W, H, 1440, 1080, &x, &y, &pw, &ph);
    scale = pw / RS64_OVERLAY_W;
    check(frame.draw_count == 2, "a black box and one draw of text");
    check(frame.draws[0].texture_count == 0 && rect_at(&frame.draws[0], x, y, x + pw, y + ph),
          "the box covers the panel's place");
    check(colour(&frame.vertices[frame.draws[0].first_vertex]) == 0xFF000000u, "the box is opaque black");
    text = &frame.draws[1];
    check(text->texture_count == 1, "the text is drawn from the font texture");
    for (i = text->first_vertex; i < text->first_vertex + text->vertex_count; i++) {
        const Rs64GfxVertex *v = &frame.vertices[i];
        inside &= v->x >= x + RS64_OVERLAY_MARGIN * scale && v->x <= x + pw - RS64_OVERLAY_MARGIN * scale &&
                  v->y >= y + RS64_OVERLAY_MARGIN * scale && v->y <= y + ph - RS64_OVERLAY_MARGIN * scale;
        yellow &= colour(v) == 0xFF40E0FFu;
    }
    check(inside, "the panel's edge stays black");
    check(yellow, "the text is yellow");
    rs64_overlay_lines(&s, lines);
    for (l = 0; l < RS64_OVERLAY_LINES; l++) {
        quads += glyph_chars(lines[l], RS64_OVERLAY_COLUMNS);
    }
    check(quads > 10 && text->vertex_count == (u32)quads * 6, "one quad per lit character");
    check(glyphs_match_font(text), "every quad shows its glyph from the font");
    check(frame.vertices[text->first_vertex].x == x + RS64_OVERLAY_MARGIN * scale &&
              frame.vertices[text->first_vertex + 2].x == x + (RS64_OVERLAY_MARGIN + RS64_FONT_W) * scale,
          "the first glyph sits at the margin, scaled");
}

TEST(panel_box_and_rows) {
    char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1];
    int x, y, pw, ph, scale, sel, count, l, quads = 0, white = 0, yellow = 0;
    const Rs64GfxDraw *text;
    u32 i;

    tap(RS64_PAD_BACK);
    tap(RS64_PAD_DPAD_DOWN);
    check(rs64_panel_open(), "the panel is open");
    rs64_window_text_build(&frame, NULL, W, H, 1440, 1080);
    rs64_panel_place(W, H, &x, &y, &pw, &ph);
    scale = pw / RS64_PANEL_W;
    count = rs64_panel_text(lines, &sel);
    check(frame.draw_count == 2, "a box and one draw of text");
    check(rect_at(&frame.draws[0], x, y, x + pw, y + ph), "the box covers the panel's place");
    check(colour(&frame.vertices[frame.draws[0].first_vertex]) == 0xC8000000u, "the box is black at alpha 200");
    text = &frame.draws[1];
    for (l = 0; l < count; l++) {
        quads += glyph_chars(lines[l], RS64_PANEL_COLUMNS);
    }
    check(text->vertex_count == (u32)quads * 6, "one quad per lit character");
    for (i = text->first_vertex; i < text->first_vertex + text->vertex_count; i++) {
        const Rs64GfxVertex *v = &frame.vertices[i];
        int line = (int)((v->y - y) / scale - RS64_PANEL_MARGIN) / (RS64_FONT_H + 2);
        if (colour(v) == 0xFFFFFFFFu && line != sel) {
            white++;
        } else if (colour(v) == 0xFF40E0FFu && line == sel) {
            yellow++;
        }
    }
    check(white + yellow == (int)text->vertex_count && yellow > 0 && white > 0,
          "the selected row is yellow and the rest white");
    check(glyphs_match_font(text), "every quad shows its glyph from the font");
    tap(RS64_PAD_RB);
    rs64_window_text_build(&frame, NULL, W, H, 1440, 1080);
    rs64_panel_place(W, H, &x, &y, &pw, &ph);
    check(rect_at(&frame.draws[0], x, y, x + pw, y + ph), "the controls page box fits its rows");
    tap(RS64_PAD_BACK);
    check(!rs64_panel_open(), "the panel is closed");
}

TEST(panel_draws_over_frame_times) {
    Rs64FrameStats s = {60, 16.7, 16.7, 5.0};

    tap(RS64_PAD_BACK);
    rs64_window_text_build(&frame, &s, W, H, 1440, 1080);
    check(frame.draw_count == 4, "frame times then the panel");
    check(frame.draws[0].texture_count == 0 && colour(&frame.vertices[frame.draws[0].first_vertex]) == 0xFF000000u,
          "the frame times come first");
    check(frame.draws[2].texture_count == 0 && colour(&frame.vertices[frame.draws[2].first_vertex]) == 0xC8000000u,
          "the panel comes last");
    check(frame.texture_count == 1, "both share one font texture");
    tap(RS64_PAD_BACK);
}

static long long fake_ms = 1000;

static long long fake_now(void) {
    return fake_ms;
}

TEST(look_label_in_the_top_left_corner) {
    const Rs64GfxDraw *text;

    rs64_panel_now_ms = fake_now;
    rs64_look_toggle_input(0, 0);
    rs64_look_toggle_input(1, 0);
    rs64_window_text_build(&frame, NULL, W, H, 1440, 1080);
    check(frame.draw_count == 2, "a box and one draw of text");
    if (frame.draw_count == 2) {
        const Rs64GfxVertex *corner = &frame.vertices[frame.draws[0].first_vertex];
        text = &frame.draws[1];
        check(corner->x < W / 20 && corner->y < H / 20, "the box is in the top left corner");
        check(text->vertex_count == 6 * strlen("REMASTER"), "the label is REMASTER");
        check(glyphs_match_font(text), "every quad shows its glyph from the font");
    }
    fake_ms += 1000;
    rs64_window_text_build(&frame, NULL, W, H, 1440, 1080);
    check(frame.draw_count == 0, "nothing is drawn a second later");
    rs64_look_toggle_input(0, 0);
    rs64_settings_reset();
}
