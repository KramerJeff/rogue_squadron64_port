#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../hash.h"
#include "art.h"
#include "draw.h"

#define MAX_LINE 160
#define TEXT_CACHE 64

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

void rs64_bottom_line(Rs64Quads *b, float x0, float y0, float x1, float y1, float width, u32 c) {
    Rs64GfxDraw *d = rs64_quads_draw(b, -1);
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    float nx, ny;

    if (len <= 0.0f) {
        return;
    }
    nx = -dy / len * width / 2;
    ny = dx / len * width / 2;
    rs64_quads_vertex(b, d, x0 + nx, y0 + ny, 0, 0, c);
    rs64_quads_vertex(b, d, x1 + nx, y1 + ny, 0, 0, c);
    rs64_quads_vertex(b, d, x1 - nx, y1 - ny, 0, 0, c);
    rs64_quads_vertex(b, d, x0 + nx, y0 + ny, 0, 0, c);
    rs64_quads_vertex(b, d, x1 - nx, y1 - ny, 0, 0, c);
    rs64_quads_vertex(b, d, x0 - nx, y0 - ny, 0, 0, c);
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
    t->key = rs64_quads_key(rgba, w, h);
    t->rgba = rgba;
    return t;
}

int rs64_bottom_text(Rs64Quads *b, int font, const char *s, int len, int scale, float x, float y, u32 c) {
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
    rs64_quads_image(b, rs64_quads_texture(b->f, rgba, w, h, 0, t->key), x, y, x + (float)w * scale,
                     y + (float)h * scale, c);
    return h * scale;
}
