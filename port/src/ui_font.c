#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ui_font.h"

#define ATLAS_W 1024
#define HEADER 16
#define ENTRY 16
#define GAP 1
#define SETS 2
#define MIDDLE 127.5f

typedef struct {
    int left, top, width, rows;
    const unsigned char *pixels;
    float advance;
} Master;

typedef struct {
    int s, t, w, h, left, top;
    float advance;
} Glyph;

extern const unsigned char rs64_ui_font_file[];

typedef struct {
    Glyph glyphs[RS64_UI_FONT_SIZES][RS64_UI_FONT_GLYPHS];
    int built[RS64_UI_FONT_SIZES];
    u32 *atlas;
    int atlas_h;
    u64 atlas_key;
} Set;

static Set sets[SETS];
static Set *set = &sets[0];

static unsigned read16(const unsigned char *p) {
    return p[0] | (unsigned)p[1] << 8;
}

static unsigned read32(const unsigned char *p) {
    return read16(p) | read16(p + 2) << 16;
}

static float em(void) {
    return (float)read16(rs64_ui_font_file + 4);
}

static Master master(int g) {
    const unsigned char *e = rs64_ui_font_file + HEADER + g * ENTRY;
    Master m;
    m.pixels = rs64_ui_font_file + read32(rs64_ui_font_file + 8) + read32(e);
    m.left = (s16)read16(e + 4);
    m.top = (s16)read16(e + 6);
    m.width = (int)read16(e + 8);
    m.rows = (int)read16(e + 10);
    m.advance = (float)read32(e + 12) / 65536.0f;
    return m;
}

static float overlap(float a0, float a1, int cell) {
    float lo = a0 > (float)cell ? a0 : (float)cell;
    float hi = a1 < (float)(cell + 1) ? a1 : (float)(cell + 1);
    return hi > lo ? hi - lo : 0.0f;
}

static float texel(const Master *m, int x, int y) {
    return x >= 0 && y >= 0 && x < m->width && y < m->rows ? (float)m->pixels[y * m->width + x] : 0.0f;
}

static u32 enlarged(const Master *m, float x, float y, float step) {
    int s = (int)floorf(x - 0.5f), t = (int)floorf(y - 0.5f);
    float right = x - 0.5f - (float)s, down = y - 0.5f - (float)t;
    float top = texel(m, s, t) * (1.0f - right) + texel(m, s + 1, t) * right;
    float bottom = texel(m, s, t + 1) * (1.0f - right) + texel(m, s + 1, t + 1) * right;
    float a = (top * (1.0f - down) + bottom * down - MIDDLE) / step + MIDDLE;

    return a <= 0.0f ? 0 : a >= 255.0f ? 255 : (u32)(a + 0.5f);
}

static u32 sample(const Master *m, float x0, float y0, float step) {
    float x1 = x0 + step;
    float y1 = y0 + step;
    float sum = 0.0f;
    int x, y;
    if (step < 1.0f) {
        return enlarged(m, x0 + step / 2.0f, y0 + step / 2.0f, step);
    }
    for (y = (int)floorf(y0) > 0 ? (int)floorf(y0) : 0; y < m->rows && (float)y < y1; y++) {
        float tall = overlap(y0, y1, y);
        for (x = (int)floorf(x0) > 0 ? (int)floorf(x0) : 0; x < m->width && (float)x < x1; x++) {
            sum += tall * overlap(x0, x1, x) * (float)m->pixels[y * m->width + x];
        }
    }
    return (u32)(sum / (step * step) + 0.5f);
}

static void measure(const Master *m, float k, Glyph *g) {
    int right = (int)ceilf((float)(m->left + m->width) * k);
    int bottom = (int)ceilf((float)(m->rows - m->top) * k);
    g->left = (int)floorf((float)m->left * k);
    g->top = (int)ceilf((float)m->top * k);
    g->w = m->width > 0 ? right - g->left : 0;
    g->h = m->rows > 0 ? bottom + g->top : 0;
    g->advance = m->advance * k;
}

static int place(const int sizes[RS64_UI_FONT_SIZES]) {
    int s = 0, t = 0, row = 0;
    int i, g;
    for (i = 0; i < RS64_UI_FONT_SIZES; i++) {
        for (g = 0; g < RS64_UI_FONT_GLYPHS; g++) {
            Master m = master(g);
            Glyph *out = &set->glyphs[i][g];
            measure(&m, (float)sizes[i] / em(), out);
            if (s + out->w > ATLAS_W) {
                s = 0;
                t += row + GAP;
                row = 0;
            }
            out->s = s;
            out->t = t;
            s += out->w + GAP;
            row = out->h > row ? out->h : row;
        }
    }
    return t + row + GAP;
}

static void paint(const int sizes[RS64_UI_FONT_SIZES]) {
    int i, g, x, y;
    for (i = 0; i < RS64_UI_FONT_SIZES; i++) {
        float step = em() / (float)sizes[i];
        for (g = 0; g < RS64_UI_FONT_GLYPHS; g++) {
            Master m = master(g);
            const Glyph *out = &set->glyphs[i][g];
            for (y = 0; y < out->h; y++) {
                for (x = 0; x < out->w; x++) {
                    u32 a = sample(&m, (float)(out->left + x) * step - (float)m.left,
                                   (float)m.top - (float)(out->top - y) * step, step);
                    set->atlas[(out->t + y) * ATLAS_W + out->s + x] = a > 0 ? 0xFFFFFFu | a << 24 : 0;
                }
            }
        }
    }
}

static int rebuild(const int sizes[RS64_UI_FONT_SIZES]) {
    int h = place(sizes);
    u32 *p = realloc(set->atlas, (size_t)ATLAS_W * h * 4);
    if (p == NULL) {
        memset(set->built, 0, sizeof(set->built));
        return 0;
    }
    set->atlas = p;
    set->atlas_h = h;
    memset(set->atlas, 0, (size_t)ATLAS_W * h * 4);
    paint(sizes);
    set->atlas_key = rs64_quads_key(set->atlas, ATLAS_W, h);
    memcpy(set->built, sizes, sizeof(set->built));
    return 1;
}

int rs64_ui_font_texture(Rs64GfxFrame *f, const int sizes[RS64_UI_FONT_SIZES]) {
    u32 *copy;
    if (memcmp(set->built, sizes, sizeof(set->built)) != 0) {
        set = set == &sets[0] ? &sets[1] : &sets[0];
        if (memcmp(set->built, sizes, sizeof(set->built)) != 0 && !rebuild(sizes)) {
            return -1;
        }
    }
    copy = malloc((size_t)ATLAS_W * set->atlas_h * 4);
    if (copy == NULL) {
        return -1;
    }
    memcpy(copy, set->atlas, (size_t)ATLAS_W * set->atlas_h * 4);
    return rs64_quads_texture(f, copy, ATLAS_W, set->atlas_h, 0, set->atlas_key);
}

static const Glyph *glyph(int size, char c) {
    int g = (unsigned char)c - RS64_UI_FONT_FIRST;
    return &set->glyphs[size][g >= 0 && g < RS64_UI_FONT_GLYPHS ? g : 0];
}

float rs64_ui_font_width(int size, const char *text, int length) {
    float w = 0.0f;
    int i;
    for (i = 0; i < length && text[i] != '\0'; i++) {
        w += glyph(size, text[i])->advance;
    }
    return w;
}

void rs64_ui_font_draw(Rs64Quads *b, Rs64GfxDraw *d, int size, const char *text, int length, float x, float baseline,
                       u32 colour) {
    float base = floorf(baseline + 0.5f);
    int i;
    for (i = 0; i < length && text[i] != '\0'; i++) {
        const Glyph *g = glyph(size, text[i]);
        float left = floorf(x + 0.5f) + (float)g->left;
        float top = base - (float)g->top;
        if (g->w > 0 && g->h > 0) {
            rs64_quads_quad(b, d, left, top, left + (float)g->w, top + (float)g->h, (float)g->s, (float)g->t,
                            (float)(g->s + g->w), (float)(g->t + g->h), colour);
        }
        x += g->advance;
    }
}
