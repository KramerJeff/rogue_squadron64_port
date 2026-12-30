#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ui_font.h"
#include "draw.h"
#include "layout.h"
#include "logo.h"
#include "performance_page.h"

#define LEFT 60.0f
#define RIGHT 1180.0f
#define LOGO_Y 44.0f
#define CHIP_BASE 192.0f
#define GRAPH_X 400.0f
#define GRAPH_TOP 240.0f
#define GRAPH_FLOOR 502.0f
#define GRAPH_TARGETS 2.0f
#define BAR_STEP ((RIGHT - GRAPH_X) / RS64_FRAME_BARS)
#define BAR_W 9.0f
#define DASH 12.0f
#define PACE_BASE 616.0f
#define DIVIDER_Y 700.0f
#define CELL_W 320.0f
#define CELL_STEP 400.0f
#define LABEL_DROP 42.0f
#define METER_DROP 62.0f
#define METER_H 10.0f
#define ROW_1 770.0f
#define ROW_2 920.0f
#define HOT_TENTHS 900
#define FULL_TENTHS 1000

#define RED RS64_RGBA(0xFE, 0x47, 0x3D, 0xFF)
#define ORANGE RS64_RGBA(0xFF, 0x8F, 0x20, 0xFF)
#define GREEN RS64_RGBA(0x3C, 0xDE, 0x1F, 0xFF)
#define TARGET RS64_RGBA(0x5A, 0xB4, 0xE8, 0xFF)
#define DIM RS64_RGBA(0xB4, 0xAA, 0x90, 0xFF)
#define CHIP RS64_RGBA(0x32, 0x2A, 0x10, 0xFF)

enum { BIG, VALUE, TITLE, UNIT, LABEL };
enum { SHAPES, TEXT };

static const int sizes[RS64_UI_FONT_SIZES] = {128, 48, 40, 32, 28};

typedef struct {
    Rs64Quads *b;
    Rs64GfxDraw *d;
    int pass;
    int has_logo;
} Pen;

static void box(Pen *p, float x0, float y0, float x1, float y1, u32 c) {
    if (p->pass == SHAPES && x1 > x0 && y1 > y0) {
        rs64_quads_quad(p->b, p->d, roundf(x0), roundf(y0), roundf(x1), roundf(y1), 0, 0, 0, 0, c);
    }
}

static float put(Pen *p, int size, const char *s, float x, float base, u32 c) {
    int n = (int)strlen(s);

    if (p->pass == TEXT && n > 0) {
        rs64_ui_font_draw(p->b, p->d, size, s, n, x, base, c);
    }
    return x + rs64_ui_font_width(size, s, n);
}

static float chip(Pen *p, const char *s, float x, float base) {
    float end;

    if (s[0] == '\0') {
        return x;
    }
    end = put(p, LABEL, s, x + 16.0f, base, WHITE) + 16.0f;
    box(p, x, base - 30.0f, end, base + 14.0f, CHIP);
    return end + 14.0f;
}

static void degree(Pen *p, float x, float y, u32 c) {
    int i;

    if (p->pass != SHAPES) {
        return;
    }
    for (i = 0; i < 24; i++) {
        float a = 6.2831853f * (float)i / 24.0f, b = 6.2831853f * (float)(i + 1) / 24.0f;

        rs64_quads_vertex(p->b, p->d, x + 7.0f * cosf(a), y + 7.0f * sinf(a), 0, 0, c);
        rs64_quads_vertex(p->b, p->d, x + 4.0f * cosf(a), y + 4.0f * sinf(a), 0, 0, c);
        rs64_quads_vertex(p->b, p->d, x + 7.0f * cosf(b), y + 7.0f * sinf(b), 0, 0, c);
        rs64_quads_vertex(p->b, p->d, x + 7.0f * cosf(b), y + 7.0f * sinf(b), 0, 0, c);
        rs64_quads_vertex(p->b, p->d, x + 4.0f * cosf(a), y + 4.0f * sinf(a), 0, 0, c);
        rs64_quads_vertex(p->b, p->d, x + 4.0f * cosf(b), y + 4.0f * sinf(b), 0, 0, c);
    }
}

static float share(int part, int whole) {
    float s = part > 0 && whole > 0 ? (float)part / (float)whole : 0.0f;

    return s < 1.0f ? s : 1.0f;
}

static void meter(Pen *p, float x, float base, float part, u32 c) {
    float y = base + METER_DROP;

    box(p, x, y, x + CELL_W, y + METER_H, RULE);
    box(p, x, y, x + CELL_W * part, y + METER_H, c);
}

static void with_unit(Pen *p, const char *value, const char *unit, float x, float base, u32 c) {
    float end = put(p, VALUE, value, x, base, c);

    if (strcmp(value, "-") != 0) {
        put(p, UNIT, unit, end, base, c);
    }
}

static void header(Pen *p, const Rs64Performance *now) {
    if (!p->has_logo) {
        put(p, TITLE, "Rogue Squadron", LEFT, LOGO_Y + 62.0f, GOLD);
    }
    chip(p, now->profile, chip(p, now->gpu, LEFT, CHIP_BASE), CHIP_BASE);
}

static void speed(Pen *p, const Rs64Performance *now) {
    char s[32];

    snprintf(s, sizeof(s), now->frames.fps >= 0 ? "%d" : "-", now->frames.fps);
    put(p, BIG, s, LEFT, 400.0f, GOLD);
    put(p, LABEL, "FPS", LEFT, 456.0f, DIM);
    snprintf(s, sizeof(s), "%d FPS setting", now->target_fps);
    chip(p, s, LEFT, 506.0f);
}

static float graph_y(const Rs64Performance *now, float ms) {
    float up = ms / (now->target_ms * GRAPH_TARGETS);

    return GRAPH_FLOOR - (up < 1.0f ? up : 1.0f) * (GRAPH_FLOOR - GRAPH_TOP);
}

static void graph(Pen *p, const Rs64Performance *now) {
    float x = RIGHT - (float)now->frames.bars * BAR_STEP;
    float y;
    int i;

    for (i = 0; i < now->frames.bars; i++, x += BAR_STEP) {
        float ms = now->frames.bar_ms[i];
        u32 c = ms > now->target_ms * 3.0f ? RED : ms > now->target_ms * 1.5f ? ORANGE : GOLD;

        box(p, x + 2.0f, graph_y(now, ms), x + 2.0f + BAR_W, GRAPH_FLOOR, c);
    }
    box(p, GRAPH_X, GRAPH_FLOOR, RIGHT, GRAPH_FLOOR + 2.0f, RULE);
    y = graph_y(now, now->target_ms);
    box(p, GRAPH_X, y - 2.0f, RIGHT, y + 1.0f, TARGET);
    if (now->frames.frames > 0) {
        y = graph_y(now, now->frames.average_ms);
        for (x = GRAPH_X; x < RIGHT; x += 2.0f * DASH) {
            box(p, x, y - 1.0f, x + DASH, y + 1.0f, WHITE);
        }
    }
    put(p, LABEL, "Last 30 s", GRAPH_X, 540.0f, DIM);
}

static void pace(Pen *p, const Rs64Performance *now) {
    const Rs64FrameHistory *f = &now->frames;
    u32 c = f->frames == 0 ? WHITE : f->on_pace >= 95 ? GREEN : f->on_pace >= 80 ? ORANGE : RED;
    char s[32];

    snprintf(s, sizeof(s), f->frames > 0 ? "%d%%" : "-", f->on_pace);
    put(p, VALUE, s, GRAPH_X, PACE_BASE, c);
    put(p, LABEL, "On pace", GRAPH_X, PACE_BASE + LABEL_DROP, DIM);
    snprintf(s, sizeof(s), f->frames > 0 ? "%.1f" : "-", f->average_ms);
    with_unit(p, s, " ms", 690.0f, PACE_BASE, WHITE);
    put(p, LABEL, "Frame", 690.0f, PACE_BASE + LABEL_DROP, DIM);
    snprintf(s, sizeof(s), f->frames > 0 ? "%d" : "-", f->low_fps);
    put(p, VALUE, s, 940.0f, PACE_BASE, WHITE);
    put(p, LABEL, "1% low", 940.0f, PACE_BASE + LABEL_DROP, DIM);
}

static void graphics_chip(Pen *p, const Rs64DeviceStats *d, float x, float base) {
    char s[32], unit[48] = "", label[32] = "GPU";

    snprintf(s, sizeof(s), d->gpu_load >= 0 ? "%d%%" : "-", d->gpu_load);
    if (d->gpu_mhz >= 0 && d->gpu_max_mhz >= 0) {
        snprintf(unit, sizeof(unit), " %d/%d MHz", d->gpu_mhz, d->gpu_max_mhz);
    }
    with_unit(p, s, unit, x, base, WHITE);
    if (d->gpu_mb >= 0) {
        snprintf(label, sizeof(label), "GPU | %.1f GB", d->gpu_mb / 1024.0);
    }
    put(p, LABEL, label, x, base + LABEL_DROP, DIM);
    meter(p, x, base, share(d->gpu_load, 100), GOLD);
}

static void processor(Pen *p, const Rs64DeviceStats *d, float x, float base) {
    char s[32], unit[32] = " GHz";

    snprintf(s, sizeof(s), d->cpu_mhz >= 0 ? "%.1f" : "-", d->cpu_mhz / 1000.0);
    if (d->cpu_max_mhz >= 0) {
        snprintf(unit, sizeof(unit), "/%.1f GHz", d->cpu_max_mhz / 1000.0);
    }
    with_unit(p, s, unit, x, base, WHITE);
    put(p, LABEL, "CPU", x, base + LABEL_DROP, DIM);
    meter(p, x, base, share(d->cpu_mhz, d->cpu_max_mhz), GOLD);
}

static void temperature(Pen *p, const Rs64DeviceStats *d, float x, float base) {
    int hot = d->temp_tenths >= HOT_TENTHS;
    float end;
    char s[16];

    snprintf(s, sizeof(s), d->temp_tenths >= 0 ? "%d" : "-", d->temp_tenths / 10);
    end = put(p, VALUE, s, x, base, hot ? RED : WHITE);
    if (d->temp_tenths >= 0) {
        degree(p, end + 10.0f, base - 27.0f, hot ? RED : WHITE);
    }
    put(p, LABEL, "Temp", x, base + LABEL_DROP, DIM);
    meter(p, x, base, share(d->temp_tenths, FULL_TENTHS), hot ? RED : GOLD);
}

static void power(Pen *p, const Rs64DeviceStats *d, float x, float base) {
    const Rs64Battery *battery = &d->battery;
    int charge = d->has_battery ? battery->percent : -1;
    char s[32] = "-", label[48] = "Battery";

    if (d->has_battery && battery->plugged) {
        put(p, VALUE, "Charging", x, base, WHITE);
    } else {
        if (d->has_battery) {
            snprintf(s, sizeof(s), "%.1f", abs(battery->milliamps) / 1000.0 * battery->millivolts / 1000.0);
        }
        with_unit(p, s, " W", x, base, WHITE);
    }
    if (charge >= 0 && d->minutes_left >= 0) {
        snprintf(label, sizeof(label), "%d%% | %dh%02d", charge, d->minutes_left / 60, d->minutes_left % 60);
    } else if (charge >= 0) {
        snprintf(label, sizeof(label), "%d%%", charge);
    }
    put(p, LABEL, label, x, base + LABEL_DROP, DIM);
    meter(p, x, base, share(charge, 100), GOLD);
}

static void memory(Pen *p, const Rs64DeviceStats *d, float x, float base) {
    char s[32], label[48] = "Memory";

    snprintf(s, sizeof(s), d->app_mb >= 0 ? "%.1f" : "-", d->app_mb / 1024.0);
    with_unit(p, s, " GB", x, base, WHITE);
    if (d->used_mb >= 0 && d->total_mb > 0) {
        snprintf(label, sizeof(label), "%.1f/%.0f GB", d->used_mb / 1024.0, d->total_mb / 1024.0);
    }
    put(p, LABEL, label, x, base + LABEL_DROP, DIM);
    meter(p, x, base, share(d->used_mb, d->total_mb), DONE);
    box(p, x, base + METER_DROP, x + CELL_W * share(d->app_mb, d->total_mb), base + METER_DROP + METER_H, GOLD);
}

static void this_run(Pen *p, int seconds, float x, float base) {
    char s[32];

    if (seconds >= 3600) {
        snprintf(s, sizeof(s), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    } else {
        snprintf(s, sizeof(s), "%d:%02d", seconds / 60, seconds % 60);
    }
    put(p, VALUE, s, x, base, WHITE);
    put(p, LABEL, "This run", x, base + LABEL_DROP, DIM);
}

static void draw(Pen *p, const Rs64Performance *now) {
    header(p, now);
    speed(p, now);
    graph(p, now);
    pace(p, now);
    box(p, LEFT, DIVIDER_Y, RIGHT, DIVIDER_Y + RS64_LAYOUT_RULE_H, RULE);
    graphics_chip(p, &now->device, LEFT, ROW_1);
    processor(p, &now->device, LEFT + CELL_STEP, ROW_1);
    temperature(p, &now->device, LEFT + 2.0f * CELL_STEP, ROW_1);
    power(p, &now->device, LEFT, ROW_2);
    memory(p, &now->device, LEFT + CELL_STEP, ROW_2);
    this_run(p, now->run_seconds, LEFT + 2.0f * CELL_STEP, ROW_2);
}

void rs64_performance_page_draw(Rs64Quads *b, const Rs64Performance *now) {
    int font = rs64_ui_font_texture(b->f, sizes);
    int logo;
    Pen p = {b, NULL, SHAPES, 0};

    if (font < 0) {
        return;
    }
    logo = rs64_bottom_logo_texture(b->f);
    if (logo >= 0) {
        p.has_logo = 1;
        rs64_quads_image(b, logo, LEFT, LOGO_Y, LEFT + RS64_LOGO_W, LOGO_Y + RS64_LOGO_H, WHITE);
    }
    p.d = rs64_quads_draw(b, -1);
    draw(&p, now);
    p.pass = TEXT;
    p.d = rs64_quads_draw(b, font);
    draw(&p, now);
}
