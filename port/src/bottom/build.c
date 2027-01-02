#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../quads.h"
#include "../settings.h"
#include "../gfx/hd_pack.h"
#include "../hash.h"
#include "art.h"
#include "build.h"
#include "draw.h"
#include "layout.h"
#include "logo.h"
#include "medal_page.h"
#include "page.h"
#include "page_hints.h"
#include "performance_page.h"
#include "placement.h"

#define PI 3.14159265f
#define VIEWBOX (800.0f / 720.0f)
#define RADAR_LEFT 40.0f
#define RADAR_TOP 140.0f
#define MAP_RADIUS (320.0f * VIEWBOX)
#define MAP_TEXELS 28.8f
#define MAP_SIZE 64
#define CIRCLE_SEGMENTS 192
#define MAP_SEGMENTS 128
#define CONE_SEGMENTS 16
#define MAX_LINES 8

#define BEZEL RS64_RGBA(0xFF, 0x8F, 0x20, 0xFF)
#define BEZEL_DARK RS64_RGBA(0x7A, 0x3E, 0x0A, 0xFF)
#define BEZEL_LIGHT RS64_RGBA(0xFF, 0xC2, 0x7A, 0xFF)
#define GLINT RS64_RGBA(0xFF, 0xD9, 0xA8, 0xFF)
#define ARROW RS64_RGBA(0xE9, 0xE9, 0xE9, 0xFF)

static const u32 symbol_colours[3] = {
    RS64_RGBA(0x3C, 0xDE, 0x1F, 0xFF),
    RS64_RGBA(0xFF, 0xFF, 0x4A, 0xFF),
    RS64_RGBA(0xFE, 0x47, 0x3D, 0xFF),
};

static const char *const weapon_names[4] = {"MISSILES", "CLUSTER MISSILES", "TORPEDOES", "BOMBS"};

static int add_texture(Rs64GfxFrame *f, u32 *rgba, int w, int h, int wrap) {
    return rs64_quads_texture(f, rgba, w, h, wrap, rs64_quads_key(rgba, w, h));
}

static float around_x(float cx, float r, float angle) {
    return cx + r * sinf(angle);
}

static float around_y(float cy, float r, float angle) {
    return cy - r * cosf(angle);
}

static void arc(Rs64Quads *b, float cx, float cy, float r0, float r1, float from, float to, int segments, u32 c) {
    Rs64GfxDraw *d = rs64_quads_draw(b, -1);
    int i;

    for (i = 0; i < segments; i++) {
        float a0 = from + (to - from) * i / segments;
        float a1 = from + (to - from) * (i + 1) / segments;
        float ix0 = around_x(cx, r0, a0), iy0 = around_y(cy, r0, a0);
        float ox0 = around_x(cx, r1, a0), oy0 = around_y(cy, r1, a0);
        float ix1 = around_x(cx, r0, a1), iy1 = around_y(cy, r0, a1);
        float ox1 = around_x(cx, r1, a1), oy1 = around_y(cy, r1, a1);
        rs64_quads_vertex(b, d, ix0, iy0, 0, 0, c);
        rs64_quads_vertex(b, d, ox0, oy0, 0, 0, c);
        rs64_quads_vertex(b, d, ox1, oy1, 0, 0, c);
        rs64_quads_vertex(b, d, ix0, iy0, 0, 0, c);
        rs64_quads_vertex(b, d, ox1, oy1, 0, 0, c);
        rs64_quads_vertex(b, d, ix1, iy1, 0, 0, c);
    }
}

static void ring(Rs64Quads *b, float cx, float cy, float r0, float r1, u32 c) {
    arc(b, cx, cy, r0, r1, 0.0f, 2.0f * PI, CIRCLE_SEGMENTS, c);
}

static float vb_x(float x) {
    return RADAR_LEFT + x * VIEWBOX;
}

static float vb_y(float y) {
    return RADAR_TOP + y * VIEWBOX;
}

static void vb_rect(Rs64Quads *b, float x, float y, float w, float h, u32 c) {
    rs64_quads_rect(b, vb_x(x), vb_y(y), vb_x(x + w), vb_y(y + h), c);
}

static float vb_angle(float x, float y) {
    return atan2f(x - 360.0f, 360.0f - y);
}

static void vb_arc(Rs64Quads *b, float r, float stroke, float x0, float y0, float x1, float y1, u32 c) {
    arc(b, RS64_LAYOUT_RADAR_CX, RS64_LAYOUT_RADAR_CY, (r - stroke / 2) * VIEWBOX, (r + stroke / 2) * VIEWBOX,
        vb_angle(x0, y0), vb_angle(x1, y1), 24, c);
}

static int wrapped_text(Rs64Quads *b, int font, const char *s, int scale, float x, float y, int width, u32 c) {
    int starts[MAX_LINES];
    int lh = rs64_bottom_line_height(font, scale);
    int n = rs64_bottom_wrap(font, s, scale, width, starts, MAX_LINES);
    int total = (int)strlen(s);
    int i;

    if (n > MAX_LINES) {
        n = MAX_LINES;
    }
    for (i = 0; i < n; i++) {
        int end = i + 1 < n ? starts[i + 1] : total;
        while (end > starts[i] && (s[end - 1] == ' ' || s[end - 1] == '\n')) {
            end--;
        }
        rs64_bottom_text(b, font, s + starts[i], end - starts[i], scale, x, y + (float)i * lh, c);
    }
    return n;
}

static void use_pack(Rs64GfxFrame *f, int texture, u16 id) {
    Rs64GfxTexture *t = &f->textures[texture];
    Rs64BottomPackPart part;
    Rs64HdPackMeta meta;
    u32 found;

    if (rs64_hd_pack_wide_art_only() || !rs64_bottom_game_image_pack(id, &part)) {
        return;
    }
    found = rs64_hd_pack_find(part.key);
    if (found == 0 || !rs64_hd_pack_meta(found, &meta) || !rs64_hd_pack_format_supported(meta.vk_format)) {
        return;
    }
    t->key = rs64_hash_combine(t->key, ((u64)rs64_hd_pack_generation() << 32) | found);
    t->nearest = 0;
    t->n64_width = t->width;
    t->n64_height = part.sheet_height != 0 ? part.sheet_height : t->height;
    snprintf(t->hd_key, sizeof(t->hd_key), "%s", part.key);
}

static float strip_place(const Rs64GfxFrame *f, int texture, u16 id) {
    Rs64BottomPackPart part;

    return f->textures[texture].hd_key[0] != '\0' && rs64_bottom_game_image_pack(id, &part) ? part.y : 0.0f;
}

static int game_image(Rs64Quads *b, u16 id) {
    u16 w = 0, h = 0;
    int texture;
    u32 *rgba;

    if (id == 0xFFFF) {
        return -1;
    }
    rgba = rs64_bottom_game_image_copy(id, &w, &h);
    if (rgba == NULL) {
        return -1;
    }
    if (w == 0 || h == 0) {
        free(rgba);
        return -1;
    }
    texture = add_texture(b->f, rgba, w, h, 0);
    use_pack(b->f, texture, id);
    return texture;
}

static void image_fit(Rs64Quads *b, int texture, float cx, float cy, float size, u32 c) {
    const Rs64GfxTexture *t = &b->f->textures[texture];
    float scale = size / (float)(t->width > t->height ? t->width : t->height);
    float w = t->width * scale, h = t->height * scale;

    rs64_quads_image(b, texture, cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, c);
}

static float number(Rs64Quads *b, const Rs64BottomState *s, int value, float x, float y, float height) {
    char digits[4];
    int i;

    if (value < 0) {
        value = 0;
    }
    if (value > 99) {
        value = 99;
    }
    snprintf(digits, sizeof(digits), "%d", value);
    for (i = 0; digits[i]; i++) {
        u16 id = s->image_ids[RS64_IMAGE_DIGIT0 + digits[i] - '0'];
        int texture = game_image(b, id);
        const Rs64GfxTexture *t;
        Rs64GfxDraw *draw;
        float w, rows;
        if (texture < 0) {
            continue;
        }
        t = &b->f->textures[texture];
        w = t->width * height / t->height;
        draw = rs64_quads_draw(b, texture);
        rows = t->hd_key[0] != '\0' ? t->height - 1.0f : t->height;
        rs64_quads_quad(b, draw, x, y, x + w, y + height * rows / t->height, 0, 0, t->width, rows, WHITE);
        draw->picture_t[0] = strip_place(b->f, texture, id);
        x += w + height / 16;
    }
    return x;
}

static void map_vertex(Rs64Quads *b, Rs64GfxDraw *d, const Rs64BottomState *s, float hx, float hz, float r,
                       float angle) {
    float ox = r * sinf(angle);
    float oy = -r * cosf(angle);
    float k = MAP_TEXELS / MAP_RADIUS;

    rs64_quads_vertex(b, d, RS64_LAYOUT_RADAR_CX + ox, RS64_LAYOUT_RADAR_CY + oy, s->map_u + (ox * hz - oy * hx) * k,
                      s->map_v + (-oy * hz - ox * hx) * k, WHITE);
}

static void radar_map(Rs64Quads *b, const Rs64BottomState *s, float hx, float hz) {
    u32 *rgba = malloc(MAP_SIZE * MAP_SIZE * sizeof(u32));
    Rs64GfxDraw *d;
    int x, y, i;

    if (rgba == NULL) {
        return;
    }
    for (y = 0; y < MAP_SIZE; y++) {
        for (x = 0; x < MAP_SIZE; x++) {
            u8 pair = s->map[(y * 0x20 + x / 2) & 0x7FF];
            rgba[y * MAP_SIZE + x] = s->palette[x & 1 ? pair & 0xF : pair >> 4];
        }
    }
    d = rs64_quads_draw(b, add_texture(b->f, rgba, MAP_SIZE, MAP_SIZE, 1));
    for (i = 0; i < MAP_SEGMENTS; i++) {
        map_vertex(b, d, s, hx, hz, 0.0f, 0.0f);
        map_vertex(b, d, s, hx, hz, MAP_RADIUS, 2.0f * PI * i / MAP_SEGMENTS);
        map_vertex(b, d, s, hx, hz, MAP_RADIUS, 2.0f * PI * (i + 1) / MAP_SEGMENTS);
    }
}

static void radar_cone(Rs64Quads *b, const Rs64BottomState *s, float hx, float hz) {
    float centre = atan2f(s->cone_dir_x, s->cone_dir_z) - atan2f(hx, hz);
    float half = atan2f(114.0f, 300.0f);
    u32 inner = RS64_RGBA(0xFF, 0xFF, 0xFF, 0.55f * 255.0f * s->cone_alpha);
    u32 outer = RS64_RGBA(0xFF, 0xFF, 0xFF, 0.04f * 255.0f * s->cone_alpha);
    Rs64GfxDraw *d;
    int i;

    if (!(s->cone_alpha > 0.0f)) {
        return;
    }
    d = rs64_quads_draw(b, -1);
    for (i = 0; i < CONE_SEGMENTS; i++) {
        float a0 = centre - half + 2.0f * half * i / CONE_SEGMENTS;
        float a1 = centre - half + 2.0f * half * (i + 1) / CONE_SEGMENTS;
        rs64_quads_vertex(b, d, RS64_LAYOUT_RADAR_CX, RS64_LAYOUT_RADAR_CY, 0, 0, inner);
        rs64_quads_vertex(b, d, around_x(RS64_LAYOUT_RADAR_CX, MAP_RADIUS, a0),
                          around_y(RS64_LAYOUT_RADAR_CY, MAP_RADIUS, a0), 0, 0, outer);
        rs64_quads_vertex(b, d, around_x(RS64_LAYOUT_RADAR_CX, MAP_RADIUS, a1),
                          around_y(RS64_LAYOUT_RADAR_CY, MAP_RADIUS, a1), 0, 0, outer);
    }
}

static void arrow(Rs64Quads *b, float grow, u32 c) {
    static const float points[4][2] = {{360, 322}, {384, 384}, {360, 372}, {336, 384}};
    float x[4], y[4];
    Rs64GfxDraw *d;
    int i;

    for (i = 0; i < 4; i++) {
        x[i] = vb_x(360.0f + (points[i][0] - 360.0f) * grow);
        y[i] = vb_y(360.0f + (points[i][1] - 360.0f) * grow);
    }
    d = rs64_quads_draw(b, -1);
    rs64_quads_vertex(b, d, x[0], y[0], 0, 0, c);
    rs64_quads_vertex(b, d, x[1], y[1], 0, 0, c);
    rs64_quads_vertex(b, d, x[2], y[2], 0, 0, c);
    rs64_quads_vertex(b, d, x[0], y[0], 0, 0, c);
    rs64_quads_vertex(b, d, x[2], y[2], 0, 0, c);
    rs64_quads_vertex(b, d, x[3], y[3], 0, 0, c);
}

static void radar(Rs64Quads *b, const Rs64BottomState *s) {
    float hx = s->heading_x, hz = s->heading_z;
    float len = sqrtf(hx * hx + hz * hz);
    const float cx = RS64_LAYOUT_RADAR_CX, cy = RS64_LAYOUT_RADAR_CY;

    if (len > 0.0f) {
        hx /= len;
        hz /= len;
    } else {
        hx = 0.0f;
        hz = 1.0f;
    }
    radar_map(b, s, hx, hz);
    radar_cone(b, s, hx, hz);
    ring(b, cx, cy, 325.0f * VIEWBOX, 355.0f * VIEWBOX, BEZEL);
    ring(b, cx, cy, 354.5f * VIEWBOX, 357.5f * VIEWBOX, BEZEL_DARK);
    ring(b, cx, cy, 321.5f * VIEWBOX, 324.5f * VIEWBOX, BEZEL_LIGHT);
    vb_rect(b, 344, 14, 32, 18, BLACK);
    vb_rect(b, 344, 688, 32, 18, BLACK);
    vb_rect(b, 14, 344, 18, 32, BLACK);
    vb_rect(b, 688, 344, 18, 32, BLACK);
    vb_rect(b, 350, 0, 20, 10, BEZEL);
    vb_rect(b, 350, 710, 20, 10, BEZEL);
    vb_rect(b, 0, 350, 10, 20, BEZEL);
    vb_rect(b, 710, 350, 10, 20, BEZEL);
    vb_arc(b, 320, 10, 150, 118, 210, 78, GLINT);
    vb_arc(b, 320, 10, 600, 556, 560, 610, GLINT);
    arrow(b, 1.06f, BLACK);
    arrow(b, 1.0f, ARROW);
}

static void checkbox(Rs64Quads *b, float x, float y, float k, int done) {
    if (done) {
        rs64_quads_rect(b, x + 2 * k, y + 2 * k, x + 26 * k, y + 26 * k, DONE);
        rs64_bottom_line(b, x + 7 * k, y + 14 * k, x + 12 * k, y + 19 * k, 4 * k, BLACK);
        rs64_bottom_line(b, x + 12 * k, y + 19 * k, x + 21 * k, y + 9 * k, 4 * k, BLACK);
        return;
    }
    rs64_quads_rect(b, x + 1 * k, y + 1 * k, x + 27 * k, y + 5 * k, GOLD);
    rs64_quads_rect(b, x + 1 * k, y + 23 * k, x + 27 * k, y + 27 * k, GOLD);
    rs64_quads_rect(b, x + 1 * k, y + 5 * k, x + 5 * k, y + 23 * k, GOLD);
    rs64_quads_rect(b, x + 23 * k, y + 5 * k, x + 27 * k, y + 23 * k, GOLD);
}

typedef struct {
    int scale;
    int checkbox, text_x, text_w, pad, rule;
} Entries;

static Entries entries_at(int scale, int heading, Rs64Box o) {
    Entries e;

    e.scale = scale;
    e.checkbox = RS64_LAYOUT_CHECKBOX * scale / RS64_OBJECTIVE_SCALE;
    e.text_x = o.x + e.checkbox + RS64_LAYOUT_CHECKBOX_GAP * scale / RS64_OBJECTIVE_SCALE;
    e.text_w = o.x + o.w - e.text_x;
    e.pad = RS64_LAYOUT_ENTRY_PAD * scale / RS64_OBJECTIVE_SCALE;
    e.rule = RS64_LAYOUT_RULE_H * heading / RS64_HEADING_SCALE;
    return e;
}

static const char *objective_words(const Rs64BottomState *s, int i) {
    const char *words = s->objectives[i].hidden ? NULL : s->objective_text[i];

    return words == NULL || words[0] == '\0' ? NULL : words;
}

static int objective_lines(const Entries *e, const char *words) {
    int starts[MAX_LINES];

    return rs64_bottom_wrap(RS64_OBJECTIVE_FONT, words, e->scale, e->text_w, starts, MAX_LINES);
}

static int entry_height(const Entries *e, int lines) {
    int body = lines * rs64_bottom_line_height(RS64_OBJECTIVE_FONT, e->scale);

    return e->pad * 2 + (body > e->checkbox ? body : e->checkbox);
}

static int entries_fit(const Rs64BottomState *s, const Entries *e, int room) {
    int i;

    for (i = 0; i < s->objective_count && i < 4; i++) {
        const char *words = objective_words(s, i);
        int lines = words == NULL ? 0 : objective_lines(e, words);
        if (lines > MAX_LINES) {
            return 0;
        }
        room -= words == NULL ? 0 : entry_height(e, lines) + e->rule;
    }
    return room >= 0;
}

static void objectives(Rs64Quads *b, const Rs64BottomState *s, int layout) {
    Rs64Box o = rs64_bottom_box(layout, RS64_HUD_OBJECTIVES);
    int large = layout == RS64_BOTTOM_NO_RADAR ? 2 : 1;
    int heading = RS64_HEADING_SCALE * large;
    int y = o.y + RS64_LAYOUT_RULE_Y * large;
    Entries e = entries_at(RS64_OBJECTIVE_SCALE * large, heading, o);
    int lh;
    int i;

    rs64_bottom_text(b, RS64_HEADING_FONT, "OBJECTIVES", 10, heading, o.x, o.y + RS64_LAYOUT_HEADING_TOP * large, GOLD);
    rs64_quads_rect(b, o.x, y, o.x + o.w, y + e.rule, RULE);
    y += e.rule;
    while (e.scale > RS64_OBJECTIVE_SCALE && !entries_fit(s, &e, o.y + o.h - y)) {
        e = entries_at(e.scale - 1, heading, o);
    }
    lh = rs64_bottom_line_height(RS64_OBJECTIVE_FONT, e.scale);
    for (i = 0; i < s->objective_count && i < 4; i++) {
        const char *words = objective_words(s, i);
        int done = s->objectives[i].done != 0;
        int lines, entry;

        if (words == NULL) {
            continue;
        }
        lines = objective_lines(&e, words);
        entry = entry_height(&e, lines > MAX_LINES ? MAX_LINES : lines);
        if (y + entry + e.rule > o.y + o.h) {
            break;
        }
        checkbox(b, o.x, y + e.pad + (lh - e.checkbox) / 2.0f, (float)e.scale / RS64_OBJECTIVE_SCALE, done);
        wrapped_text(b, RS64_OBJECTIVE_FONT, words, e.scale, e.text_x, y + e.pad, e.text_w, done ? DONE : GOLD);
        y += entry;
        rs64_quads_rect(b, o.x, y, o.x + o.w, y + e.rule, RULE);
        y += e.rule;
    }
}

static int raised(int layout) {
    return layout == RS64_BOTTOM_NO_RADAR ? RS64_LAYOUT_RAISE : 0;
}

static void shields(Rs64Quads *b, const Rs64BottomState *s, int layout) {
    Rs64Box sh = rs64_bottom_box(layout, RS64_HUD_SHIELDS);
    int craft = game_image(b, s->image_ids[RS64_IMAGE_CRAFT]);
    float cx = sh.x + sh.w / 2.0f, cy = sh.y + sh.h / 2.0f;

    if (craft >= 0) {
        image_fit(b, craft, cx, cy, RS64_LAYOUT_CRAFT_SIZE, s->shield_lower);
        image_fit(b, craft, cx, cy, RS64_LAYOUT_CRAFT_SIZE / 1.125f, s->shield_upper);
    }
    rs64_bottom_text(b, RS64_OBJECTIVE_FONT, "SHIELDS", 7, RS64_OBJECTIVE_SCALE, RS64_LAYOUT_LABEL_X,
                     RS64_LAYOUT_SHIELDS_LABEL_Y - raised(layout), GOLD);
}

static void lives(Rs64Quads *b, const Rs64BottomState *s, int layout) {
    Rs64Box lv = rs64_bottom_box(layout, RS64_HUD_LIVES);
    int lh = rs64_bottom_line_height(RS64_OBJECTIVE_FONT, RS64_OBJECTIVE_SCALE);
    float x = number(b, s, s->lives, lv.x, lv.y, RS64_LAYOUT_LIVES_DIGIT_H);

    rs64_bottom_text(b, RS64_OBJECTIVE_FONT, "LIVES", 5, RS64_OBJECTIVE_SCALE, x + 8, lv.y + (RS64_LAYOUT_LIVES_DIGIT_H - lh) / 2.0f,
         GOLD);
}

static void weapon(Rs64Quads *b, const Rs64BottomState *s, int layout) {
    Rs64Box wb = rs64_bottom_box(layout, RS64_HUD_WEAPON);
    int level = s->weapon_level < 0 ? 0 : s->weapon_level > 2 ? 2 : s->weapon_level;
    int icon = game_image(b, s->image_ids[RS64_IMAGE_WEAPON]);
    const char *name = s->weapon_id >= 0 && s->weapon_id < 4 ? weapon_names[s->weapon_id] : weapon_names[0];
    float cy = RS64_LAYOUT_RING_CY - raised(layout);
    int i;

    for (i = 0; i <= level; i++) {
        float r = RS64_LAYOUT_RING_R - i * RS64_LAYOUT_RING_STEP;
        ring(b, RS64_LAYOUT_RING_CX, cy, r - RS64_LAYOUT_RING_STROKE, r, s->weapon_ring);
    }
    if (icon >= 0) {
        image_fit(b, icon, RS64_LAYOUT_RING_CX, cy, RS64_LAYOUT_ICON_SIZE, symbol_colours[level]);
    }
    wrapped_text(b, RS64_OBJECTIVE_FONT, name, RS64_OBJECTIVE_SCALE, RS64_LAYOUT_LABEL_X,
                 RS64_LAYOUT_WEAPON_NAME_Y - raised(layout), wb.x + wb.w - RS64_LAYOUT_LABEL_X, GOLD);
    if (s->weapon_ammo >= 0) {
        number(b, s, s->weapon_ammo, RS64_LAYOUT_LABEL_X, RS64_LAYOUT_AMMO_Y - raised(layout), RS64_LAYOUT_AMMO_DIGIT_H);
    }
}

static float logo_share(const Rs64BottomState *s) {
    if (!s->in_mission || s->exit_fade >= 1.0f || s->logo >= 1.0f) {
        return 1.0f;
    }
    return 1.0f - (1.0f - s->logo) * (1.0f - s->exit_fade);
}

static void logo(Rs64Quads *b, float share) {
    int on = rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON;
    int texture = on && share > 0.0f ? rs64_bottom_logo_texture(b->f) : -1;

    if (texture < 0) {
        return;
    }
    b->opacity = share;
    rs64_quads_image(b, texture, RS64_LAYOUT_LOGO_X, RS64_LAYOUT_LOGO_Y, RS64_LAYOUT_LOGO_X + RS64_LAYOUT_LOGO_W,
                     RS64_LAYOUT_LOGO_Y + RS64_LAYOUT_LOGO_H, WHITE);
}

static void flight_page(Rs64Quads *b, const Rs64BottomState *s) {
    int layout = rs64_hud_wants_bottom(RS64_HUD_RADAR) ? RS64_BOTTOM_WITH_RADAR : RS64_BOTTOM_NO_RADAR;

    if (s->has_radar && layout == RS64_BOTTOM_WITH_RADAR) {
        radar(b, s);
    }
    objectives(b, s, layout);
    if (rs64_hud_wants_bottom(RS64_HUD_SHIELDS)) {
        shields(b, s, layout);
    }
    if (rs64_hud_wants_bottom(RS64_HUD_LIVES)) {
        lives(b, s, layout);
    }
    if (s->has_weapon && rs64_hud_wants_bottom(RS64_HUD_WEAPON)) {
        weapon(b, s, layout);
    }
}

static void performance_page(Rs64Quads *b) {
    Rs64Performance now;

    rs64_performance_read(&now);
    rs64_performance_page_draw(b, &now);
}

static void page_hints(Rs64Quads *b, const Rs64BottomState *s, int page) {
    if (s->can_turn) {
        rs64_page_hints_draw(b, page, s->has_medals);
    }
}

static void pages(Rs64Quads *b, const Rs64BottomState *s) {
    static const Rs64Setting settings[RS64_PAGES] = {
        [RS64_PAGE_PERFORMANCE] = RS64_SET_PERFORMANCE_PAGE,
        [RS64_PAGE_MEDALS] = RS64_SET_MEDAL_PAGE,
    };
    float whole = b->opacity;

    if (s->page != RS64_PAGE_FLIGHT && (rs64_settings_get(settings[s->page]) != 0 || s->page_drops != rs64_bottom_page_drops())) {
        flight_page(b, s);
        page_hints(b, s, RS64_PAGE_FLIGHT);
        return;
    }
    if (s->page_dark >= 1.0f) {
        return;
    }
    b->opacity = whole * (1.0f - s->page_dark);
    if (s->page == RS64_PAGE_MEDALS) {
        rs64_medal_page_draw(b, &s->medals);
    } else if (s->page == RS64_PAGE_PERFORMANCE) {
        performance_page(b);
    } else {
        flight_page(b, s);
    }
    page_hints(b, s, s->page);
}

void rs64_bottom_build(const Rs64BottomState *s, Rs64GfxFrame *f) {
    float share = logo_share(s);
    Rs64Quads b;

    rs64_quads_begin(&b, f, RS64_BOTTOM_W, RS64_BOTTOM_H,
                     s->hud_opacity < 0.0f ? 0.0f : s->hud_opacity > 1.0f ? 1.0f : s->hud_opacity);
    if (share >= 1.0f) {
        logo(&b, share);
        return;
    }
    pages(&b, s);
    if (s->exit_fade > 0.0f) {
        b.opacity = s->exit_fade;
        rs64_quads_rect(&b, 0, 0, RS64_BOTTOM_W, RS64_BOTTOM_H, BLACK);
    }
    logo(&b, share);
}
