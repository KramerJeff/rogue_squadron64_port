#include <string.h>

#include "drawer.h"
#include "ui_font.h"

#define WIDTH 590.0f
#define HEIGHT 720.0f
#define HEAD_H 76.0f
#define TABS_H 54.0f
#define LIST_Y (HEAD_H + TABS_H + 8.0f)
#define ROW_H 46.0f
#define EDGE 10.0f
#define PAD 14.0f

#define SLATE RS64_RGBA(24, 34, 44, 240)
#define HEAD RS64_RGBA(36, 51, 64, 255)
#define CELL RS64_RGBA(64, 86, 106, 255)
#define PAPER RS64_RGBA(243, 236, 220, 255)
#define DIM RS64_RGBA(169, 180, 186, 255)
#define AMBER RS64_RGBA(240, 180, 28, 255)
#define ORANGE RS64_RGBA(255, 140, 30, 255)
#define INK RS64_RGBA(32, 24, 0, 255)
#define INK_DIM RS64_RGBA(92, 71, 8, 255)

enum { NAME, ROW, HELP, SMALL, KEY };
enum { SHAPES, TEXT };

static const float points[RS64_UI_FONT_SIZES] = {27.0f, 23.0f, 20.0f, 18.0f, 16.0f};

typedef struct {
    Rs64Quads *b;
    Rs64GfxDraw *d;
    const Rs64PanelView *view;
    float k;
    int pass;
} Pen;

static float scale_for(int w, int h) {
    float tall = (float)h / HEIGHT;
    float wide = (float)w / WIDTH;
    return tall < wide ? tall : wide;
}

int rs64_drawer_width(int w, int h) {
    return (int)(WIDTH * scale_for(w, h) + 0.5f);
}

static void box(Pen *p, float x0, float y0, float x1, float y1, u32 c) {
    if (p->pass == SHAPES) {
        rs64_quads_quad(p->b, p->d, (float)(int)(x0 * p->k + 0.5f), (float)(int)(y0 * p->k + 0.5f),
                        (float)(int)(x1 * p->k + 0.5f), (float)(int)(y1 * p->k + 0.5f), 0, 0, 0, 0, c);
    }
}

static void arrow(Pen *p, float x, float y, float dir, u32 c) {
    if (p->pass == SHAPES) {
        rs64_quads_vertex(p->b, p->d, (x - 4.0f * dir) * p->k, (y - 6.0f) * p->k, 0, 0, c);
        rs64_quads_vertex(p->b, p->d, (x - 4.0f * dir) * p->k, (y + 6.0f) * p->k, 0, 0, c);
        rs64_quads_vertex(p->b, p->d, (x + 4.0f * dir) * p->k, y * p->k, 0, 0, c);
    }
}

static float width(const Pen *p, int size, const char *s) {
    return rs64_ui_font_width(size, s, (int)strlen(s)) / p->k;
}

static void put_n(Pen *p, int size, const char *s, int n, float x, float middle, u32 c) {
    if (p->pass == TEXT) {
        rs64_ui_font_draw(p->b, p->d, size, s, n, x * p->k, (middle + points[size] * 0.35f) * p->k, c);
    }
}

static void put(Pen *p, int size, const char *s, float x, float middle, u32 c) {
    put_n(p, size, s, (int)strlen(s), x, middle, c);
}

static void value(Pen *p, int size, const char *s, float right, float middle, int arrows, u32 c) {
    if (arrows) {
        float left = right - 14.0f - width(p, size, s);
        arrow(p, right - 4.0f, middle, 1.0f, c);
        arrow(p, left - 10.0f, middle, -1.0f, c);
        right -= 14.0f;
    }
    put(p, size, s, right - width(p, size, s), middle, c);
}

static float key(Pen *p, const char *s, float x, float middle) {
    float w = (s != NULL ? width(p, KEY, s) : 26.0f) + 18.0f;
    box(p, x, middle - 14.0f, x + w, middle + 14.0f, DIM);
    box(p, x + 2.0f, middle - 12.0f, x + w - 2.0f, middle + 12.0f, HEAD);
    if (s != NULL) {
        put(p, KEY, s, x + 9.0f, middle, PAPER);
    } else {
        arrow(p, x + 14.0f, middle, -1.0f, PAPER);
        arrow(p, x + w - 14.0f, middle, 1.0f, PAPER);
    }
    return x + w;
}

static void head(Pen *p) {
    int on = p->view->mode == RS64_PANEL_LIST && p->view->selected == RS64_PANEL_PROFILE_ROW;
    box(p, 0, 0, WIDTH, HEAD_H, on ? AMBER : HEAD);
    put(p, HELP, "Profile", EDGE + PAD, HEAD_H / 2, on ? INK_DIM : DIM);
    value(p, NAME, p->view->profile, WIDTH - EDGE - PAD, HEAD_H / 2, on, on ? INK : PAPER);
}

static void tabs(Pen *p) {
    float middle = HEAD_H + TABS_H / 2;
    float left = key(p, "LB", 12.0f, middle);
    float keys = left - 12.0f;
    float room = WIDTH - 24.0f - 2.0f * keys;
    float x;
    int i;
    for (i = 0; i < RS64_PANEL_PAGES; i++) {
        room -= width(p, SMALL, rs64_panel_page_name(i));
    }
    room /= RS64_PANEL_PAGES + 1;
    x = left + room;
    for (i = 0; i < RS64_PANEL_PAGES; i++) {
        const char *s = rs64_panel_page_name(i);
        float w = width(p, SMALL, s);
        put(p, SMALL, s, x, middle, i == p->view->page ? PAPER : DIM);
        if (i == p->view->page) {
            box(p, x - 4.0f, HEAD_H + TABS_H - 5.0f, x + w + 4.0f, HEAD_H + TABS_H, AMBER);
        }
        x += w + room;
    }
    key(p, "RB", WIDTH - 12.0f - keys, middle);
}

static void row(Pen *p, int i, float x0, float x1, float y, int size) {
    const Rs64PanelRow *r = &p->view->rows[i];
    int on = i == p->view->selected;
    float pad = size == ROW ? PAD : 9.0f;
    if (on) {
        box(p, x0, y, x1, y + ROW_H, AMBER);
    }
    put(p, size, r->label, x0 + pad, y + ROW_H / 2, on ? INK : PAPER);
    value(p, size, r->value, x1 - pad, y + ROW_H / 2, on && r->steps, on ? INK : PAPER);
}

static void rows(Pen *p) {
    int half = (p->view->count + 1) / 2;
    int i;
    for (i = 0; i < p->view->count; i++) {
        if (p->view->mode == RS64_PANEL_LIST && p->view->page == RS64_PANEL_CONTROLS) {
            float x = i < half ? EDGE : WIDTH / 2 + 2.0f;
            row(p, i, x, x + WIDTH / 2 - EDGE - 2.0f, LIST_Y + (float)(i % half) * ROW_H, SMALL);
        } else {
            row(p, i, EDGE, WIDTH - EDGE, (p->view->mode == RS64_PANEL_LIST ? LIST_Y : HEAD_H + 8.0f) + (float)i * ROW_H,
                ROW);
        }
    }
}

static void letters(Pen *p) {
    int i;
    for (i = 0; i < RS64_PROFILE_NAME_MAX; i++) {
        float x = 13.0f + (float)i * 43.6f;
        char s[2] = {p->view->name[i], '\0'};
        int on = i == p->view->cursor;
        box(p, x, HEAD_H + 26.0f, x + 40.0f, HEAD_H + 82.0f, on ? AMBER : CELL);
        put(p, NAME, s, x + 20.0f - width(p, NAME, s) / 2, HEAD_H + 54.0f, on ? INK : PAPER);
    }
}

static int wrap(const Pen *p, const char *s, float room) {
    int fits = 0;
    int i;
    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] == ' ' && rs64_ui_font_width(HELP, s, i) / p->k <= room) {
            fits = i;
        }
    }
    return fits == 0 || rs64_ui_font_width(HELP, s, i) / p->k <= room ? i : fits;
}

static void help(Pen *p) {
    const char *lines[4];
    int length[4];
    const char *s = p->view->help;
    int n = 0;
    int i;
    while (*s != '\0' && n < 3) {
        lines[n] = s;
        length[n] = wrap(p, s, WIDTH - 48.0f);
        s += length[n++];
        s += *s == ' ';
    }
    if (p->view->note[0] != '\0') {
        lines[n] = p->view->note;
        length[n++] = (int)strlen(p->view->note);
    }
    for (i = 0; i < n; i++) {
        put_n(p, HELP, lines[i], length[i], 24.0f, HEIGHT - 58.0f - ((float)(n - i) - 0.5f) * 27.0f,
              lines[i] == p->view->note ? ORANGE : PAPER);
    }
}

static float hint(Pen *p, const char *button, const char *what, float x) {
    x = key(p, button, x, HEIGHT - 27.0f) + 8.0f;
    put(p, SMALL, what, x, HEIGHT - 27.0f, DIM);
    return x + width(p, SMALL, what) + 22.0f;
}

static void foot(Pen *p) {
    float x = 24.0f;
    if (p->view->capturing) {
        hint(p, "Select", "Cancel", x);
    } else if (p->view->mode == RS64_PANEL_RENAME) {
        hint(p, "B", "Cancel", hint(p, "A", "Save name", x));
    } else if (p->view->mode != RS64_PANEL_LIST) {
        hint(p, "B", "Back", hint(p, "A", "Choose", x));
    } else {
        hint(p, "B", "Close", hint(p, "X", "Profile menu", hint(p, NULL, "Change", x)));
    }
}

static void draw(Pen *p) {
    box(p, 0, 0, WIDTH, HEIGHT, SLATE);
    head(p);
    if (p->view->mode == RS64_PANEL_LIST) {
        tabs(p);
    }
    if (p->view->mode == RS64_PANEL_RENAME) {
        letters(p);
    } else {
        rows(p);
    }
    help(p);
    foot(p);
}

void rs64_drawer_build(Rs64Quads *b, const Rs64PanelView *view, int w, int h) {
    int sizes[RS64_UI_FONT_SIZES];
    int texture;
    int i;
    Pen p = {b, NULL, view, scale_for(w, h), SHAPES};
    for (i = 0; i < RS64_UI_FONT_SIZES; i++) {
        sizes[i] = (int)(points[i] * p.k + 0.5f);
        sizes[i] = sizes[i] < 1 ? 1 : sizes[i];
    }
    texture = rs64_ui_font_texture(b->f, sizes);
    if (texture < 0) {
        return;
    }
    p.d = rs64_quads_draw(b, -1);
    draw(&p);
    p.pass = TEXT;
    p.d = rs64_quads_draw(b, texture);
    draw(&p);
}
