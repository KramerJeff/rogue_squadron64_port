#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../byte_order.h"
#include "art.h"
#include "draw.h"
#include "layout.h"
#include "medal_page.h"

#define PIXELS (RS64_MEDAL_ICON_W * RS64_MEDAL_ICON_H)
#define HEADER 12
#define FORMAT_ARGB1555 0x8002
#define ROWS 5
#define LAST_SECOND (99 * 60 + 59)

#define CROSS RS64_RGBA(0xFE, 0x47, 0x3D, 0xFF)
#define ICON_LOST RS64_RGBA(0xFF, 0xFF, 0xFF, 0x73)

static const char *const icon_assets[RS64_MEDAL_COUNT] = {"fonts/m_bronze", "fonts/m_silver", "fonts/m_gold"};
static const char *const place_names[RS64_MEDAL_COUNT] = {"3RD", "2ND", "1ST"};
static const struct {
    const char *name;
    int measure;
} rows[ROWS] = {
    {"TIME", RS64_MEASURE_TIME},   {"ACCURACY", RS64_MEASURE_ACCURACY}, {"KILLS", RS64_MEASURE_KILLS},
    {"SAVED", RS64_MEASURE_SAVED}, {"BONUS", RS64_MEASURE_BONUS},
};

static u32 *icons[RS64_MEDAL_COUNT];

u32 *rs64_medal_icon_decode(const u8 *data, u32 size) {
    u32 *rgba;
    int i;

    if (data == NULL || size < HEADER + PIXELS * 2 || be16(data) != FORMAT_ARGB1555 ||
        be16(data + 4) != RS64_MEDAL_ICON_W || be16(data + 6) != RS64_MEDAL_ICON_H) {
        return NULL;
    }
    rgba = malloc(PIXELS * sizeof(*rgba));
    if (rgba == NULL) {
        return NULL;
    }
    for (i = 0; i < PIXELS; i++) {
        u16 p = be16(data + HEADER + i * 2);
        int r = p >> 10 & 31, g = p >> 5 & 31, b = p & 31;

        rgba[i] = p >> 15 ? RS64_RGBA(r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, 0xFF) : 0;
    }
    return rgba;
}

void rs64_medal_icons_load(void) {
    int k;

    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        u8 *data = NULL;
        u32 size = 0;

        free(icons[k]);
        icons[k] = NULL;
        if (rs64_bottom_rom_asset(icon_assets[k], &data, &size)) {
            icons[k] = rs64_medal_icon_decode(data, size);
            free(data);
        }
        if (icons[k] == NULL) {
            fprintf(stderr, "rs64: no %s in the ROM for the medal page\n", icon_assets[k]);
        }
    }
}

static float column(int k) {
    return RS64_LAYOUT_MEDAL_X + (float)k * RS64_LAYOUT_MEDAL_W;
}

static void put(Rs64Quads *b, const char *s, float x, float y, int scale, u32 c) {
    rs64_bottom_text(b, RS64_NUMBER_FONT, s, (int)strlen(s), scale, x, y, c);
}

static void put_right(Rs64Quads *b, const char *s, float right, float y, u32 c) {
    put(b, s, right - rs64_bottom_text_width(RS64_NUMBER_FONT, s, RS64_NUMBER_SCALE), y, RS64_NUMBER_SCALE, c);
}

static void put_middle(Rs64Quads *b, const char *s, float middle, float y, int scale, u32 c) {
    put(b, s, middle - rs64_bottom_text_width(RS64_NUMBER_FONT, s, scale) / 2.0f, y, scale, c);
}

static void icon(Rs64Quads *b, int k, int lost) {
    float x0 = column(k) + (RS64_LAYOUT_MEDAL_W - RS64_LAYOUT_MEDAL_ICON_W) / 2.0f;
    float y0 = RS64_LAYOUT_MEDAL_ICON_Y;
    float x1 = x0 + RS64_LAYOUT_MEDAL_ICON_W, y1 = y0 + RS64_LAYOUT_MEDAL_ICON_H;
    u32 *rgba = icons[k] != NULL ? malloc(PIXELS * sizeof(*rgba)) : NULL;

    if (rgba != NULL) {
        memcpy(rgba, icons[k], PIXELS * sizeof(*rgba));
        rs64_quads_image(b, rs64_quads_texture(b->f, rgba, RS64_MEDAL_ICON_W, RS64_MEDAL_ICON_H, 0,
                                               rs64_quads_key(rgba, RS64_MEDAL_ICON_W, RS64_MEDAL_ICON_H)),
                         x0, y0, x1, y1, lost ? ICON_LOST : WHITE);
    }
    if (lost) {
        rs64_bottom_line(b, x0, y0 + 12, x1, y1 - 12, 10, CROSS);
        rs64_bottom_line(b, x0, y1 - 12, x1, y0 + 12, 10, CROSS);
    }
}

static void frame(Rs64Quads *b, int k) {
    float x0 = column(k) + 4, x1 = column(k) + RS64_LAYOUT_MEDAL_W - 4;
    float y0 = RS64_LAYOUT_MEDAL_ICON_Y - 14, y1 = RS64_LAYOUT_MEDAL_BOTTOM;

    rs64_quads_rect(b, x0, y0, x1, y0 + 4, GOLD);
    rs64_quads_rect(b, x0, y1 - 4, x1, y1, GOLD);
    rs64_quads_rect(b, x0, y0 + 4, x0 + 4, y1 - 4, GOLD);
    rs64_quads_rect(b, x1 - 4, y0 + 4, x1, y1 - 4, GOLD);
}

static void mark(Rs64Quads *b, int k, float y, Rs64MedalState state) {
    float x = column(k) + RS64_LAYOUT_MEDAL_MARK;

    if (state == RS64_MEDAL_MET) {
        rs64_bottom_line(b, x, y + 32, x + 11, y + 43, 7, WHITE);
        rs64_bottom_line(b, x + 9, y + 43, x + 32, y + 17, 7, WHITE);
    } else if (state == RS64_MEDAL_LOST) {
        rs64_bottom_line(b, x + 2, y + 16, x + 30, y + 44, 7, DONE);
        rs64_bottom_line(b, x + 2, y + 44, x + 30, y + 16, 7, DONE);
    }
}

static void amount(char *out, size_t size, int measure, u32 value) {
    if (measure == RS64_MEASURE_TIME) {
        value = value > LAST_SECOND ? LAST_SECOND : value;
        snprintf(out, size, "%u:%02u", value / 60, value % 60);
    } else {
        snprintf(out, size, measure == RS64_MEASURE_ACCURACY ? "%u%%" : "%u", value);
    }
}

static void now(Rs64Quads *b, const Rs64Medals *m, int measure, float y) {
    char s[16];

    amount(s, sizeof(s), measure, m->now[measure]);
    put_right(b, s, RS64_LAYOUT_MEDAL_NOW_RIGHT, y, WHITE);
}

static void target(Rs64Quads *b, const Rs64Medal *medal, int k, int measure, float y) {
    u32 value = medal->measure[measure].target;
    Rs64MedalState state = medal->measure[measure].state;
    float right = column(k) + RS64_LAYOUT_MEDAL_NUMBER_RIGHT;
    char s[16];

    if (value == 0) {
        put_right(b, "-", right, y, DONE);
        return;
    }
    amount(s, sizeof(s), measure, value);
    put_right(b, s, right, y, state == RS64_MEDAL_MET ? WHITE : state == RS64_MEDAL_LOST ? DONE : GOLD);
    mark(b, k, y, state);
}

static float row(Rs64Quads *b, int at, const char *name) {
    float top = RS64_LAYOUT_MEDAL_ROWS_Y + (float)at * RS64_LAYOUT_MEDAL_ROW_H;
    float y = top + RS64_LAYOUT_MEDAL_ROW_PAD;

    rs64_quads_rect(b, RS64_LAYOUT_MEDAL_LEFT, top, RS64_LAYOUT_MEDAL_RIGHT, top + RS64_LAYOUT_RULE_H, RULE);
    put(b, name, RS64_LAYOUT_MEDAL_LEFT, y, RS64_NUMBER_SCALE, GOLD);
    return y;
}

static void by_targets(Rs64Quads *b, const Rs64Medals *m) {
    int i, k;

    for (i = 0; i < ROWS; i++) {
        float y = row(b, i, rows[i].name);

        now(b, m, rows[i].measure, y);
        for (k = 0; k < RS64_MEDAL_COUNT; k++) {
            target(b, &m->medal[k], k, rows[i].measure, y);
        }
    }
}

static void by_place(Rs64Quads *b, const Rs64Medals *m) {
    const char *note = "YOUR PLACE DECIDES";
    float y;
    int k;

    now(b, m, RS64_MEASURE_TIME, row(b, 0, "TIME"));
    y = row(b, 1, "PLACE");
    put_right(b, m->place > 0 && m->place <= RS64_MEDAL_COUNT ? place_names[m->place - 1] : "-",
              RS64_LAYOUT_MEDAL_NOW_RIGHT, y, WHITE);
    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        put_right(b, place_names[k], column(k) + RS64_LAYOUT_MEDAL_NUMBER_RIGHT, y, GOLD);
    }
    put_middle(b, note, RS64_BOTTOM_W / 2.0f, RS64_LAYOUT_MEDAL_NOTE_Y, RS64_NUMBER_SCALE, GOLD);
}

void rs64_medal_page_draw(Rs64Quads *b, const Rs64Medals *m) {
    int k;

    if (m->rule == RS64_MEDALS_NONE) {
        return;
    }
    rs64_bottom_text(b, RS64_HEADING_FONT, "MEDALS", 6, RS64_HEADING_SCALE, RS64_LAYOUT_MEDAL_LEFT,
                     RS64_LAYOUT_MEDAL_TITLE_Y, GOLD);
    put_right(b, "NOW", RS64_LAYOUT_MEDAL_NOW_RIGHT, RS64_LAYOUT_MEDAL_NOW_Y, WHITE);
    for (k = 0; k < RS64_MEDAL_COUNT; k++) {
        Rs64MedalState state = m->medal[k].state;
        float middle = column(k) + RS64_LAYOUT_MEDAL_W / 2.0f;

        icon(b, k, state == RS64_MEDAL_LOST && m->rule == RS64_MEDALS_BY_TARGETS);
        if (state == RS64_MEDAL_MET) {
            frame(b, k);
            put_middle(b, "MET", middle, RS64_LAYOUT_MEDAL_WORD_Y, RS64_WORD_SCALE, WHITE);
        }
    }
    if (m->rule == RS64_MEDALS_BY_PLACE) {
        by_place(b, m);
    } else {
        by_targets(b, m);
    }
}
