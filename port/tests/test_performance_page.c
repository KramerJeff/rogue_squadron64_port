#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/draw.h"
#include "../src/bottom/layout.h"
#include "../src/bottom/performance_page.h"
#include "../src/ui_font.h"

#include "rs64_test.h"
#include "fixtures.h"

typedef struct {
    char s[64];
    float x0, y0, x1, y1;
    u32 colour;
} Word;

static Word words[96];
static int word_count;
static int sizes_now[RS64_UI_FONT_SIZES];
static int have_font = 1;
static int have_logo = 1;
static Rs64GfxFrame drawn;

void rs64_gfx_texture_epoch_bump(void) {
}

int rs64_bottom_logo_texture(Rs64GfxFrame *f) {
    return have_logo ? rs64_quads_texture(f, calloc(1, sizeof(u32)), 1, 1, 0, 0x1060) : -1;
}

int rs64_ui_font_texture(Rs64GfxFrame *f, const int sizes[RS64_UI_FONT_SIZES]) {
    memcpy(sizes_now, sizes, sizeof(sizes_now));
    return have_font ? rs64_quads_texture(f, calloc(1, sizeof(u32)), 1, 1, 0, 0xF0) : -1;
}

float rs64_ui_font_width(int size, const char *text, int length) {
    int n = (int)strlen(text);
    return (float)(n < length ? n : length) * (float)sizes_now[size] * 0.58f;
}

void rs64_ui_font_draw(Rs64Quads *b, Rs64GfxDraw *d, int size, const char *text, int length, float x, float baseline,
                       u32 colour) {
    Word *w = &words[word_count++];
    (void)b;
    (void)d;
    snprintf(w->s, sizeof(w->s), "%.*s", length, text);
    w->x0 = x;
    w->x1 = x + rs64_ui_font_width(size, text, length);
    w->y0 = baseline - (float)sizes_now[size] * 0.75f;
    w->y1 = baseline + (float)sizes_now[size] * 0.2f;
    w->colour = colour;
}

static Rs64Performance photo(void) {
    Rs64Performance p;
    int i;

    memset(&p, 0, sizeof(p));
    rs64_device_stats_clear(&p.device);
    p.frames.fps = 60;
    p.frames.frames = 1800;
    p.frames.bars = 60;
    for (i = 0; i < 60; i++) {
        p.frames.bar_ms[i] = 16.7f;
    }
    p.frames.average_ms = 16.6f;
    p.frames.on_pace = 98;
    p.frames.low_fps = 50;
    p.target_fps = 60;
    p.target_ms = 1000.0f / 60.0f;
    p.device.gpu_load = 20;
    p.device.gpu_mhz = 401;
    p.device.gpu_max_mhz = 680;
    p.device.cpu_mhz = 1700;
    p.device.cpu_max_mhz = 2803;
    p.device.temp_tenths = 941;
    p.device.app_mb = 819;
    p.device.used_mb = 5734;
    p.device.total_mb = 15360;
    p.device.has_battery = 1;
    p.device.battery = (Rs64Battery){-2000, 3850, 0, 80, 5000};
    p.device.minutes_left = 153;
    p.run_seconds = 29;
    strcpy(p.gpu, "Adreno 740");
    strcpy(p.profile, "Remaster");
    return p;
}

static void draw(const Rs64Performance *p) {
    Rs64Quads b;
    word_count = 0;
    rs64_quads_begin(&b, &drawn, RS64_BOTTOM_W, RS64_BOTTOM_H, 1.0f);
    rs64_performance_page_draw(&b, p);
}

static const Word *find(const char *s) {
    int i;
    for (i = 0; i < word_count; i++) {
        if (strcmp(words[i].s, s) == 0) {
            return &words[i];
        }
    }
    return NULL;
}

static int has(const char *s) {
    if (find(s) == NULL) {
        fprintf(stderr, "no \"%s\"\n", s);
        return 0;
    }
    return 1;
}

static int coloured(u32 c) {
    u32 i;
    int n = 0;
    for (i = 0; i < drawn.vertex_count; i++) {
        const Rs64GfxVertex *v = &drawn.vertices[i];
        n += v->r == (u8)c && v->g == (u8)(c >> 8) && v->b == (u8)(c >> 16);
    }
    return n / 6;
}

#define RED RS64_RGBA(0xFE, 0x47, 0x3D, 0xFF)
#define ORANGE RS64_RGBA(0xFF, 0x8F, 0x20, 0xFF)

TEST(it_shows_the_numbers_of_the_photo) {
    Rs64Performance p = photo();
    draw(&p);
    check(has("60") && has("FPS") && has("60 FPS setting") && has("Last 30 s"), "speed");
    check(has("98%") && has("On pace") && has("16.6") && has(" ms") && has("Frame") && has("50") && has("1% low"), "pace");
    check(has("20%") && has(" 401/680 MHz") && has("GPU"), "graphics chip");
    check(has("1.7") && has("/2.8 GHz") && has("CPU") && has("94") && has("Temp"), "processor");
    check(has("7.7") && has(" W") && has("80% | 2h33"), "power");
    check(has("0.8") && has(" GB") && has("5.6/15 GB") && has("0:29") && has("This run"), "memory and time");
    check(has("Adreno 740") && has("Remaster"), "the header");
}

TEST(nothing_leaves_the_screen_or_covers_another_word) {
    Rs64Performance p = photo();
    int round, i, j;
    for (round = 0; round < 2; round++) {
        u32 k;
        draw(&p);
        for (i = 0; i < word_count; i++) {
            const Word *a = &words[i];
            checkf(a->x0 >= 40 && a->x1 <= RS64_BOTTOM_W - 40 && a->y0 >= 30 && a->y1 <= RS64_BOTTOM_H - 30, "\"%s\" is inside", a->s);
            for (j = 0; j < i; j++) {
                const Word *b = &words[j];
                checkf(a->x0 >= b->x1 - 0.5f || b->x0 >= a->x1 - 0.5f || a->y0 >= b->y1 || b->y0 >= a->y1, "\"%s\" and \"%s\"",
                       a->s, b->s);
            }
        }
        for (k = 0; k < drawn.vertex_count; k++) {
            check(drawn.vertices[k].x >= 0 && drawn.vertices[k].x <= RS64_BOTTOM_W && drawn.vertices[k].y >= 0 &&
                      drawn.vertices[k].y <= RS64_BOTTOM_H, "shapes stay on the screen");
        }
        p.frames.fps = 120;
        p.frames.on_pace = 100;
        p.frames.average_ms = 123.4f;
        p.frames.low_fps = 120;
        p.device.gpu_load = 100;
        p.device.gpu_mb = 10240;
        p.device.temp_tenths = 1052;
        p.device.battery.percent = 100;
        p.device.battery.milliamps = -6000;
        p.device.minutes_left = 1439;
        p.device.used_mb = 14900;
        p.device.app_mb = 10240;
        p.run_seconds = 36000 + 59 * 60 + 59;
        p.frames.bar_ms[3] = 900.0f;
        strcpy(p.gpu, "llvmpipe (LLVM 17.0.6, 256 bits, longer");
        strcpy(p.profile, "WWWWWWWWWWWWW");
    }
}

TEST(graphics_memory_sits_beside_the_name_when_known) {
    Rs64Performance p = photo();
    p.device.gpu_mb = 296;
    draw(&p);
    check(has("GPU | 0.3 GB") && find("GPU") == NULL, "beside the name");
}

TEST(missing_numbers_are_dashes) {
    Rs64Performance p;
    int dashes = 0;
    int i;
    memset(&p, 0, sizeof(p));
    rs64_device_stats_clear(&p.device);
    p.frames.fps = -1;
    p.target_fps = 30;
    p.target_ms = 1000.0f / 30.0f;
    draw(&p);
    for (i = 0; i < word_count; i++) {
        dashes += strcmp(words[i].s, "-") == 0;
        check(strstr(words[i].s, "-1") == NULL, "never -1");
    }
    checkf(dashes == 9, "nine numbers are missing, %d dashes", dashes);
    check(has("0:00") && has("30 FPS setting") && find(" ms") == NULL && find(" W") == NULL, "no unit without a number");
    check(coloured(RED) == 0, "and nothing is red");
}

TEST(plugged_in_has_no_watts) {
    Rs64Performance p = photo();
    p.device.battery.plugged = 1;
    p.device.minutes_left = -1;
    draw(&p);
    check(has("Charging") && has("80%") && find("7.7") == NULL, "it says so, with the charge");
}

TEST(a_battery_without_charge_numbers) {
    Rs64Performance p = photo();
    p.device.battery.percent = -1;
    p.device.minutes_left = -1;
    draw(&p);
    check(has("7.7") && has("Battery"), "the watts alone");
}

TEST(slow_frames_are_orange_then_red) {
    Rs64Performance p = photo();
    p.device.temp_tenths = 600;
    draw(&p);
    check(coloured(RED) == 0 && coloured(ORANGE) == 0, "a steady flight has neither");
    p.frames.bar_ms[10] = 26.0f;
    p.frames.bar_ms[11] = 24.0f;
    draw(&p);
    check(coloured(ORANGE) == 1 && coloured(RED) == 0, "over one and a half times the target");
    p.frames.bar_ms[12] = 51.0f;
    draw(&p);
    check(coloured(ORANGE) == 1 && coloured(RED) == 1, "over three times");
}

TEST(heat_is_red_from_90) {
    Rs64Performance p = photo();
    p.device.temp_tenths = 899;
    draw(&p);
    check(find("89")->colour == WHITE, "89.9 is not");
    p.device.temp_tenths = 900;
    draw(&p);
    check(find("90")->colour == RED && coloured(RED) > 0, "90 is, with its bar");
}

TEST(no_logo_is_a_name_and_no_font_is_no_text) {
    Rs64Performance p = photo();
    have_logo = 0;
    draw(&p);
    check(has("Rogue Squadron"), "the name instead");
    have_logo = 1;
    draw(&p);
    check(find("Rogue Squadron") == NULL, "not beside the logo");
    have_font = 0;
    draw(&p);
    check(word_count == 0, "nothing drawn with a missing font");
    have_font = 1;
}
