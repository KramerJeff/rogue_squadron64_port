#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hash.h"
#include "art.h"
#include "build.h"
#include "layout.h"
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
#define MAX_LINE 160
#define MAX_LINES 8
#define TEXT_CACHE 64

#define BEZEL RS64_RGBA(0xFF, 0x8F, 0x20, 0xFF)
#define BEZEL_DARK RS64_RGBA(0x7A, 0x3E, 0x0A, 0xFF)
#define BEZEL_LIGHT RS64_RGBA(0xFF, 0xC2, 0x7A, 0xFF)
#define GLINT RS64_RGBA(0xFF, 0xD9, 0xA8, 0xFF)
#define ARROW RS64_RGBA(0xE9, 0xE9, 0xE9, 0xFF)
#define BLACK RS64_RGBA(0x00, 0x00, 0x00, 0xFF)
#define WHITE RS64_RGBA(0xFF, 0xFF, 0xFF, 0xFF)
#define GOLD RS64_RGBA(0xE1, 0xAF, 0x00, 0xFF)
#define DONE RS64_RGBA(0xA0, 0x7D, 0x00, 0xFF)
#define RULE RS64_RGBA(0x4A, 0x3A, 0x00, 0xFF)

static const u32 symbol_colours[3] = {
    RS64_RGBA(0x3C, 0xDE, 0x1F, 0xFF),
    RS64_RGBA(0xFF, 0xFF, 0x4A, 0xFF),
    RS64_RGBA(0xFE, 0x47, 0x3D, 0xFF),
};

static const char *const weapon_names[4] = {"MISSILES", "CLUSTER MISSILES", "TORPEDOES", "BOMBS"};

typedef struct {
    Rs64GfxFrame *f;
    float opacity;
} Builder;

typedef struct {
    int font;
    int len;
    char s[MAX_LINE];
    u64 layout;
    int w, h;
    u64 key;
    u32 *rgba;
} CachedText;

static CachedText text_cache[TEXT_CACHE];
static u32 text_next;
static unsigned text_composed;

unsigned rs64_bottom_text_composed(void) {
    return text_composed;
}

static void frame_clear(Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->texture_count; i++) {
        free(f->textures[i].rgba);
        f->textures[i].rgba = NULL;
    }
    f->vertex_count = 0;
    f->draw_count = 0;
    f->texture_count = 0;
    f->cimg = 0;
    f->width = RS64_BOTTOM_W;
    f->height = RS64_BOTTOM_H;
    f->commands = 0;
    f->unknown = 0;
    f->errors = 0;
    f->lit_reported = 0;
    memset(&f->vi, 0, sizeof(f->vi));
}

static int add_texture_keyed(Rs64GfxFrame *f, u32 *rgba, int w, int h, int wrap, u64 key) {
    Rs64GfxTexture *t;

    if (f->texture_count == f->texture_cap) {
        u32 cap = f->texture_cap ? f->texture_cap * 2 : 32;
        Rs64GfxTexture *p = realloc(f->textures, cap * sizeof(*p));
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for bottom screen textures\n");
            abort();
        }
        f->textures = p;
        f->texture_cap = cap;
    }
    t = &f->textures[f->texture_count];
    memset(t, 0, sizeof(*t));
    t->width = (u16)w;
    t->height = (u16)h;
    t->clamp_s = t->clamp_t = (u8)!wrap;
    t->nearest = 1;
    t->rgba = rgba;
    t->key = key;
    return (int)f->texture_count++;
}

static u64 texture_key(const u32 *rgba, int w, int h) {
    return rs64_hash_bytes(((u64)w << 32) ^ (u64)h, rgba, (size_t)w * h * 4);
}

static int add_texture(Rs64GfxFrame *f, u32 *rgba, int w, int h, int wrap) {
    return add_texture_keyed(f, rgba, w, h, wrap, texture_key(rgba, w, h));
}

static Rs64GfxDraw *open_draw(Builder *b, int texture) {
    static const Gfx shade = gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE);
    static const Gfx modulate = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    const Gfx *cc = texture >= 0 ? &modulate : &shade;
    Rs64GfxDraw *d = rs64_gfx_frame_add_draw(b->f);

    memset(d, 0, sizeof(*d));
    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = G_RM_XLU_SURF | G_RM_XLU_SURF2;
    d->combine_hi = cc->words.w0 & 0xFFFFFF;
    d->combine_lo = cc->words.w1;
    d->texture_count = texture >= 0 ? 1 : 0;
    d->texture[0] = texture;
    d->texture[1] = -1;
    d->screen_space = 1;
    d->st_in_texels = 1;
    d->first_vertex = b->f->vertex_count;
    return d;
}

static void vert(Builder *b, Rs64GfxDraw *d, float x, float y, float s, float t, u32 c) {
    Rs64GfxVertex *v = rs64_gfx_frame_add_vertices(b->f, 1);
    float a = (float)(c >> 24) * b->opacity;

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1.0f;
    v->s = s;
    v->t = t;
    v->r = (u8)c;
    v->g = (u8)(c >> 8);
    v->b = (u8)(c >> 16);
    v->a = (u8)(a < 0.0f ? 0.0f : a > 255.0f ? 255.0f : a);
    d->vertex_count++;
}

static void quad(Builder *b, Rs64GfxDraw *d, float x0, float y0, float x1, float y1, float s1, float t1, u32 c) {
    vert(b, d, x0, y0, 0, 0, c);
    vert(b, d, x1, y0, s1, 0, c);
    vert(b, d, x1, y1, s1, t1, c);
    vert(b, d, x0, y0, 0, 0, c);
    vert(b, d, x1, y1, s1, t1, c);
    vert(b, d, x0, y1, 0, t1, c);
}

static void rect(Builder *b, float x0, float y0, float x1, float y1, u32 c) {
    quad(b, open_draw(b, -1), x0, y0, x1, y1, 0, 0, c);
}

static void image(Builder *b, int texture, float x0, float y0, float x1, float y1, u32 c) {
    const Rs64GfxTexture *t = &b->f->textures[texture];
    quad(b, open_draw(b, texture), x0, y0, x1, y1, t->width, t->height, c);
}

static float around_x(float cx, float r, float angle) {
    return cx + r * sinf(angle);
}

static float around_y(float cy, float r, float angle) {
    return cy - r * cosf(angle);
}

static void arc(Builder *b, float cx, float cy, float r0, float r1, float from, float to, int segments, u32 c) {
    Rs64GfxDraw *d = open_draw(b, -1);
    int i;

    for (i = 0; i < segments; i++) {
        float a0 = from + (to - from) * i / segments;
        float a1 = from + (to - from) * (i + 1) / segments;
        float ix0 = around_x(cx, r0, a0), iy0 = around_y(cy, r0, a0);
        float ox0 = around_x(cx, r1, a0), oy0 = around_y(cy, r1, a0);
        float ix1 = around_x(cx, r0, a1), iy1 = around_y(cy, r0, a1);
        float ox1 = around_x(cx, r1, a1), oy1 = around_y(cy, r1, a1);
        vert(b, d, ix0, iy0, 0, 0, c);
        vert(b, d, ox0, oy0, 0, 0, c);
        vert(b, d, ox1, oy1, 0, 0, c);
        vert(b, d, ix0, iy0, 0, 0, c);
        vert(b, d, ox1, oy1, 0, 0, c);
        vert(b, d, ix1, iy1, 0, 0, c);
    }
}

static void ring(Builder *b, float cx, float cy, float r0, float r1, u32 c) {
    arc(b, cx, cy, r0, r1, 0.0f, 2.0f * PI, CIRCLE_SEGMENTS, c);
}

static void line(Builder *b, float x0, float y0, float x1, float y1, float width, u32 c) {
    Rs64GfxDraw *d = open_draw(b, -1);
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    float nx, ny;

    if (len <= 0.0f) {
        return;
    }
    nx = -dy / len * width / 2;
    ny = dx / len * width / 2;
    vert(b, d, x0 + nx, y0 + ny, 0, 0, c);
    vert(b, d, x1 + nx, y1 + ny, 0, 0, c);
    vert(b, d, x1 - nx, y1 - ny, 0, 0, c);
    vert(b, d, x0 + nx, y0 + ny, 0, 0, c);
    vert(b, d, x1 - nx, y1 - ny, 0, 0, c);
    vert(b, d, x0 - nx, y0 - ny, 0, 0, c);
}

static float vb_x(float x) {
    return RADAR_LEFT + x * VIEWBOX;
}

static float vb_y(float y) {
    return RADAR_TOP + y * VIEWBOX;
}

static void vb_rect(Builder *b, float x, float y, float w, float h, u32 c) {
    rect(b, vb_x(x), vb_y(y), vb_x(x + w), vb_y(y + h), c);
}

static float vb_angle(float x, float y) {
    return atan2f(x - 360.0f, 360.0f - y);
}

static void vb_arc(Builder *b, float r, float stroke, float x0, float y0, float x1, float y1, u32 c) {
    arc(b, RS64_LAYOUT_RADAR_CX, RS64_LAYOUT_RADAR_CY, (r - stroke / 2) * VIEWBOX, (r + stroke / 2) * VIEWBOX,
        vb_angle(x0, y0), vb_angle(x1, y1), 24, c);
}

static CachedText *find_text(int font, const char *s, int len, u64 layout, int w, int h) {
    u32 i;

    for (i = 0; i < TEXT_CACHE; i++) {
        CachedText *t = &text_cache[i];
        if (t->rgba != NULL && t->font == font && t->len == len && t->layout == layout && t->w == w && t->h == h &&
            memcmp(t->s, s, (size_t)len) == 0) {
            return t;
        }
    }
    return NULL;
}

static CachedText *compose_text(int font, const char *s, int len, u64 layout, const Rs64BottomImage *glyphs,
                                const int *at, int count, int w, int h) {
    CachedText *t;
    u32 *rgba = calloc((size_t)w * h, sizeof(u32));
    int i;

    if (rgba == NULL) {
        return NULL;
    }
    text_composed++;
    for (i = 0; i < count; i++) {
        int gx, gy;
        for (gy = 0; gy < glyphs[i].height; gy++) {
            for (gx = 0; gx < glyphs[i].width; gx++) {
                u32 p = glyphs[i].rgba[gy * glyphs[i].width + gx];
                u32 *dst = &rgba[gy * w + at[i] + gx];
                if ((p >> 24) > (*dst >> 24)) {
                    *dst = p;
                }
            }
        }
    }
    t = &text_cache[text_next++ % TEXT_CACHE];
    free(t->rgba);
    t->font = font;
    t->len = len;
    memcpy(t->s, s, (size_t)len);
    t->layout = layout;
    t->w = w;
    t->h = h;
    t->key = texture_key(rgba, w, h);
    t->rgba = rgba;
    return t;
}

static int text(Builder *b, int font, const char *s, int len, int scale, float x, float y, u32 c) {
    Rs64BottomImage glyphs[MAX_LINE];
    int at[MAX_LINE];
    int count = 0;
    int pen = 0;
    int w = 0;
    int h = 0;
    int i;
    u64 layout = (u64)font;
    CachedText *t;
    u32 *rgba;

    if (len > MAX_LINE) {
        len = MAX_LINE;
    }
    for (i = 0; i < len; i++) {
        Rs64BottomImage g;
        int advance;
        if (rs64_bottom_glyph(font, (unsigned char)s[i], &g, &advance)) {
            glyphs[count] = g;
            at[count] = pen;
            count++;
            w = pen + g.width > w ? pen + g.width : w;
            h = g.height > h ? g.height : h;
            layout = rs64_hash_combine(layout, (u64)(uintptr_t)g.rgba);
            layout = rs64_hash_combine(layout, ((u64)g.width << 48) ^ ((u64)g.height << 32) ^ (u32)pen);
        }
        pen += advance;
    }
    if (count == 0 || w <= 0 || h <= 0) {
        return 0;
    }
    t = find_text(font, s, len, layout, w, h);
    if (t == NULL) {
        t = compose_text(font, s, len, layout, glyphs, at, count, w, h);
    }
    if (t == NULL) {
        return 0;
    }
    rgba = malloc((size_t)w * h * sizeof(u32));
    if (rgba == NULL) {
        return 0;
    }
    memcpy(rgba, t->rgba, (size_t)w * h * sizeof(u32));
    image(b, add_texture_keyed(b->f, rgba, w, h, 0, t->key), x, y, x + (float)w * scale, y + (float)h * scale, c);
    return h * scale;
}

static int wrapped_text(Builder *b, int font, const char *s, int scale, float x, float y, int width, u32 c) {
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
        text(b, font, s + starts[i], end - starts[i], scale, x, y + (float)i * lh, c);
    }
    return n;
}

static int game_image(Builder *b, u16 id) {
    u16 w = 0, h = 0;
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
    return add_texture(b->f, rgba, w, h, 0);
}

static void image_fit(Builder *b, int texture, float cx, float cy, float size, u32 c) {
    const Rs64GfxTexture *t = &b->f->textures[texture];
    float scale = size / (float)(t->width > t->height ? t->width : t->height);
    float w = t->width * scale, h = t->height * scale;

    image(b, texture, cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, c);
}

static float number(Builder *b, const Rs64BottomState *s, int value, float x, float y, float height) {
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
        int texture = game_image(b, s->image_ids[RS64_IMAGE_DIGIT0 + digits[i] - '0']);
        const Rs64GfxTexture *t;
        float w;
        if (texture < 0) {
            continue;
        }
        t = &b->f->textures[texture];
        w = t->width * height / t->height;
        image(b, texture, x, y, x + w, y + height, WHITE);
        x += w + height / 16;
    }
    return x;
}

static void map_vertex(Builder *b, Rs64GfxDraw *d, const Rs64BottomState *s, float hx, float hz, float r, float angle) {
    float ox = r * sinf(angle);
    float oy = -r * cosf(angle);
    float k = MAP_TEXELS / MAP_RADIUS;

    vert(b, d, RS64_LAYOUT_RADAR_CX + ox, RS64_LAYOUT_RADAR_CY + oy, s->map_u + (ox * hz - oy * hx) * k,
         s->map_v + (-oy * hz - ox * hx) * k, WHITE);
}

static void radar_map(Builder *b, const Rs64BottomState *s, float hx, float hz) {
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
    d = open_draw(b, add_texture(b->f, rgba, MAP_SIZE, MAP_SIZE, 1));
    for (i = 0; i < MAP_SEGMENTS; i++) {
        map_vertex(b, d, s, hx, hz, 0.0f, 0.0f);
        map_vertex(b, d, s, hx, hz, MAP_RADIUS, 2.0f * PI * i / MAP_SEGMENTS);
        map_vertex(b, d, s, hx, hz, MAP_RADIUS, 2.0f * PI * (i + 1) / MAP_SEGMENTS);
    }
}

static void radar_cone(Builder *b, const Rs64BottomState *s, float hx, float hz) {
    float centre = atan2f(s->cone_dir_x, s->cone_dir_z) - atan2f(hx, hz);
    float half = atan2f(114.0f, 300.0f);
    u32 inner = RS64_RGBA(0xFF, 0xFF, 0xFF, 0.55f * 255.0f * s->cone_alpha);
    u32 outer = RS64_RGBA(0xFF, 0xFF, 0xFF, 0.04f * 255.0f * s->cone_alpha);
    Rs64GfxDraw *d;
    int i;

    if (!(s->cone_alpha > 0.0f)) {
        return;
    }
    d = open_draw(b, -1);
    for (i = 0; i < CONE_SEGMENTS; i++) {
        float a0 = centre - half + 2.0f * half * i / CONE_SEGMENTS;
        float a1 = centre - half + 2.0f * half * (i + 1) / CONE_SEGMENTS;
        vert(b, d, RS64_LAYOUT_RADAR_CX, RS64_LAYOUT_RADAR_CY, 0, 0, inner);
        vert(b, d, around_x(RS64_LAYOUT_RADAR_CX, MAP_RADIUS, a0), around_y(RS64_LAYOUT_RADAR_CY, MAP_RADIUS, a0), 0, 0,
             outer);
        vert(b, d, around_x(RS64_LAYOUT_RADAR_CX, MAP_RADIUS, a1), around_y(RS64_LAYOUT_RADAR_CY, MAP_RADIUS, a1), 0, 0,
             outer);
    }
}

static void arrow(Builder *b, float grow, u32 c) {
    static const float points[4][2] = {{360, 322}, {384, 384}, {360, 372}, {336, 384}};
    float x[4], y[4];
    Rs64GfxDraw *d;
    int i;

    for (i = 0; i < 4; i++) {
        x[i] = vb_x(360.0f + (points[i][0] - 360.0f) * grow);
        y[i] = vb_y(360.0f + (points[i][1] - 360.0f) * grow);
    }
    d = open_draw(b, -1);
    vert(b, d, x[0], y[0], 0, 0, c);
    vert(b, d, x[1], y[1], 0, 0, c);
    vert(b, d, x[2], y[2], 0, 0, c);
    vert(b, d, x[0], y[0], 0, 0, c);
    vert(b, d, x[2], y[2], 0, 0, c);
    vert(b, d, x[3], y[3], 0, 0, c);
}

static void radar(Builder *b, const Rs64BottomState *s) {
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

static void checkbox(Builder *b, float x, float y, int done) {
    if (done) {
        rect(b, x + 2, y + 2, x + 26, y + 26, DONE);
        line(b, x + 7, y + 14, x + 12, y + 19, 4, BLACK);
        line(b, x + 12, y + 19, x + 21, y + 9, 4, BLACK);
        return;
    }
    rect(b, x + 1, y + 1, x + 27, y + 5, GOLD);
    rect(b, x + 1, y + 23, x + 27, y + 27, GOLD);
    rect(b, x + 1, y + 5, x + 5, y + 23, GOLD);
    rect(b, x + 23, y + 5, x + 27, y + 23, GOLD);
}

static void objectives(Builder *b, const Rs64BottomState *s) {
    Rs64Box o = rs64_bottom_box(RS64_HUD_OBJECTIVES);
    int lh = rs64_bottom_line_height(RS64_OBJECTIVE_FONT, RS64_OBJECTIVE_SCALE);
    int text_x = o.x + RS64_LAYOUT_CHECKBOX + RS64_LAYOUT_CHECKBOX_GAP;
    int y = RS64_LAYOUT_RULE_Y;
    int i;

    text(b, RS64_HEADING_FONT, "OBJECTIVES", 10, RS64_HEADING_SCALE, o.x, RS64_LAYOUT_HEADING_TOP, GOLD);
    rect(b, o.x, y, o.x + o.w, y + RS64_LAYOUT_RULE_H, RULE);
    y += RS64_LAYOUT_RULE_H;
    for (i = 0; i < s->objective_count && i < 4; i++) {
        const char *words = s->objectives[i].hidden ? NULL : s->objective_text[i];
        int done = s->objectives[i].done != 0;
        int starts[MAX_LINES];
        int lines, body, entry;

        if (words == NULL || words[0] == '\0') {
            continue;
        }
        lines = rs64_bottom_wrap(RS64_OBJECTIVE_FONT, words, RS64_OBJECTIVE_SCALE, o.x + o.w - text_x, starts, MAX_LINES);
        lines = lines > MAX_LINES ? MAX_LINES : lines;
        body = lines * lh > RS64_LAYOUT_CHECKBOX ? lines * lh : RS64_LAYOUT_CHECKBOX;
        entry = RS64_LAYOUT_ENTRY_PAD * 2 + body;
        if (y + entry + RS64_LAYOUT_RULE_H > o.y + o.h) {
            break;
        }
        checkbox(b, o.x, y + RS64_LAYOUT_ENTRY_PAD + (lh - RS64_LAYOUT_CHECKBOX) / 2.0f, done);
        wrapped_text(b, RS64_OBJECTIVE_FONT, words, RS64_OBJECTIVE_SCALE, text_x, y + RS64_LAYOUT_ENTRY_PAD,
                     o.x + o.w - text_x, done ? DONE : GOLD);
        y += entry;
        rect(b, o.x, y, o.x + o.w, y + RS64_LAYOUT_RULE_H, RULE);
        y += RS64_LAYOUT_RULE_H;
    }
}

static void shields(Builder *b, const Rs64BottomState *s) {
    Rs64Box sh = rs64_bottom_box(RS64_HUD_SHIELDS);
    int craft = game_image(b, s->image_ids[RS64_IMAGE_CRAFT]);
    float cx = sh.x + sh.w / 2.0f, cy = sh.y + sh.h / 2.0f;

    if (craft >= 0) {
        image_fit(b, craft, cx, cy, RS64_LAYOUT_CRAFT_SIZE, s->shield_lower);
        image_fit(b, craft, cx, cy, RS64_LAYOUT_CRAFT_SIZE / 1.125f, s->shield_upper);
    }
    text(b, RS64_OBJECTIVE_FONT, "SHIELDS", 7, RS64_OBJECTIVE_SCALE, RS64_LAYOUT_LABEL_X, RS64_LAYOUT_SHIELDS_LABEL_Y,
         GOLD);
}

static void lives(Builder *b, const Rs64BottomState *s) {
    Rs64Box lv = rs64_bottom_box(RS64_HUD_LIVES);
    int lh = rs64_bottom_line_height(RS64_OBJECTIVE_FONT, RS64_OBJECTIVE_SCALE);
    float x = number(b, s, s->lives, lv.x, lv.y, RS64_LAYOUT_LIVES_DIGIT_H);

    text(b, RS64_OBJECTIVE_FONT, "LIVES", 5, RS64_OBJECTIVE_SCALE, x + 8, lv.y + (RS64_LAYOUT_LIVES_DIGIT_H - lh) / 2.0f,
         GOLD);
}

static void weapon(Builder *b, const Rs64BottomState *s) {
    Rs64Box wb = rs64_bottom_box(RS64_HUD_WEAPON);
    int level = s->weapon_level < 0 ? 0 : s->weapon_level > 2 ? 2 : s->weapon_level;
    int icon = game_image(b, s->image_ids[RS64_IMAGE_WEAPON]);
    const char *name = s->weapon_id >= 0 && s->weapon_id < 4 ? weapon_names[s->weapon_id] : weapon_names[0];
    int i;

    for (i = 0; i <= level; i++) {
        float r = RS64_LAYOUT_RING_R - i * RS64_LAYOUT_RING_STEP;
        ring(b, RS64_LAYOUT_RING_CX, RS64_LAYOUT_RING_CY, r - RS64_LAYOUT_RING_STROKE, r, s->weapon_ring);
    }
    if (icon >= 0) {
        image_fit(b, icon, RS64_LAYOUT_RING_CX, RS64_LAYOUT_RING_CY, RS64_LAYOUT_ICON_SIZE, symbol_colours[level]);
    }
    wrapped_text(b, RS64_OBJECTIVE_FONT, name, RS64_OBJECTIVE_SCALE, RS64_LAYOUT_LABEL_X, RS64_LAYOUT_WEAPON_NAME_Y,
                 wb.x + wb.w - RS64_LAYOUT_LABEL_X, GOLD);
    if (s->weapon_ammo >= 0) {
        number(b, s, s->weapon_ammo, RS64_LAYOUT_LABEL_X, RS64_LAYOUT_AMMO_Y, RS64_LAYOUT_AMMO_DIGIT_H);
    }
}

void rs64_bottom_build(const Rs64BottomState *s, Rs64GfxFrame *f) {
    Builder b;

    frame_clear(f);
    if (!s->in_mission) {
        return;
    }
    b.f = f;
    b.opacity = s->hud_opacity < 0.0f ? 0.0f : s->hud_opacity > 1.0f ? 1.0f : s->hud_opacity;
    if (s->has_radar) {
        radar(&b, s);
    }
    objectives(&b, s);
    shields(&b, s);
    lives(&b, s);
    if (s->has_weapon) {
        weapon(&b, s);
    }
}
