#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/art.h"
#include "../src/bottom/draw.h"
#include "../src/bottom/layout.h"
#include "../src/bottom/medal_page.h"
#include "../src/quads.h"

#include "rs64_test.h"

#define ASSET_BYTES (12 + RS64_MEDAL_ICON_W * RS64_MEDAL_ICON_H * 2)
#define GLYPH 7

typedef struct {
    char s[32];
    float x0, y0, x1, y1;
    u32 colour;
} Word;

static Word words[64];
static int word_count;
static struct {
    float x0, y0, x1, y1;
} lines[64];
static int line_count;
static u8 asset[ASSET_BYTES];
static int have_assets;
static Rs64GfxFrame drawn;

void rs64_gfx_texture_epoch_bump(void) {
}

static int height_of(int font, int scale) {
    return (font == RS64_HEADING_FONT ? 33 : 15) * scale;
}

int rs64_bottom_text_width(int font, const char *s, int scale) {
    (void)font;
    return (int)strlen(s) * GLYPH * scale;
}

int rs64_bottom_text(Rs64Quads *b, int font, const char *s, int len, int scale, float x, float y, u32 c) {
    Word *w = &words[word_count++];

    (void)b;
    snprintf(w->s, sizeof(w->s), "%.*s", len, s);
    w->x0 = x;
    w->y0 = y;
    w->x1 = x + rs64_bottom_text_width(font, w->s, scale);
    w->y1 = y + height_of(font, scale);
    w->colour = c;
    return height_of(font, scale);
}

void rs64_bottom_line(Rs64Quads *b, float x0, float y0, float x1, float y1, float width, u32 c) {
    (void)b;
    (void)width;
    (void)c;
    lines[line_count].x0 = x0 < x1 ? x0 : x1;
    lines[line_count].x1 = x0 < x1 ? x1 : x0;
    lines[line_count].y0 = y0 < y1 ? y0 : y1;
    lines[line_count++].y1 = y0 < y1 ? y1 : y0;
}

int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size) {
    *data = NULL;
    *size = 0;
    if (!have_assets || strncmp(path, "fonts/m_", 8) != 0) {
        return 0;
    }
    *data = malloc(sizeof(asset));
    memcpy(*data, asset, sizeof(asset));
    (*data)[12 + 3] = (u8)path[8];
    *size = sizeof(asset);
    return 1;
}

static void make_asset(void) {
    static const u8 header[12] = {0x80, 0x02, 0, 0, 0, RS64_MEDAL_ICON_W, 0, RS64_MEDAL_ICON_H};

    memset(asset, 0, sizeof(asset));
    memcpy(asset, header, sizeof(header));
    asset[12] = 0xFC;
    asset[14] = 0x80;
    asset[16] = 0x7F;
    asset[17] = 0xFF;
}

static Rs64Medals open_medals(void) {
    static const u32 targets[3][5] = {{300, 27, 5, 45, 0}, {240, 27, 10, 49, 0}, {180, 31, 15, 50, 0}};
    Rs64Medals m;
    int k, i;

    memset(&m, 0, sizeof(m));
    m.rule = RS64_MEDALS_BY_TARGETS;
    m.now[RS64_MEASURE_TIME] = 125;
    m.now[RS64_MEASURE_KILLS] = 28;
    m.now[RS64_MEASURE_ACCURACY] = 12;
    m.now[RS64_MEASURE_SAVED] = 51;
    for (k = 0; k < 3; k++) {
        m.medal[k].state = RS64_MEDAL_OPEN;
        for (i = 0; i < 5; i++) {
            m.medal[k].measure[i].target = targets[k][i];
            m.medal[k].measure[i].state = RS64_MEDAL_OPEN;
        }
    }
    return m;
}

static void draw(const Rs64Medals *m) {
    Rs64Quads b;

    word_count = line_count = 0;
    rs64_quads_begin(&b, &drawn, RS64_BOTTOM_W, RS64_BOTTOM_H, 1.0f);
    rs64_medal_page_draw(&b, m);
}

static int column_of(float x) {
    int k = (int)((x - RS64_LAYOUT_MEDAL_X) / RS64_LAYOUT_MEDAL_W);

    return x < RS64_LAYOUT_MEDAL_X ? -1 : k > 2 ? 2 : k;
}

static const Word *word_in(const char *s, int column) {
    int i;

    for (i = 0; i < word_count; i++) {
        if (strcmp(words[i].s, s) == 0 && column_of(words[i].x0) == column) {
            return &words[i];
        }
    }
    return NULL;
}

static int lines_in(int column, float y0, float y1) {
    int n = 0;
    int i;

    for (i = 0; i < line_count; i++) {
        n += column_of(lines[i].x0) == column && lines[i].y0 >= y0 && lines[i].y1 <= y1;
    }
    return n;
}

static int crossed(int column) {
    return lines_in(column, RS64_LAYOUT_MEDAL_ICON_Y, RS64_LAYOUT_MEDAL_ROWS_Y);
}

static int marks(int column) {
    return lines_in(column, RS64_LAYOUT_MEDAL_ROWS_Y, RS64_LAYOUT_MEDAL_BOTTOM);
}

static int icon_alpha(int at) {
    const Rs64GfxDraw *d;
    u32 i;

    for (i = 0; i < drawn.draw_count; i++) {
        d = &drawn.draws[i];
        if (d->texture[0] >= 0 && at-- == 0) {
            return drawn.vertices[d->first_vertex].a;
        }
    }
    return -1;
}

TEST(icons_decode_and_need_the_whole_file) {
    u32 *rgba;

    make_asset();
    rgba = rs64_medal_icon_decode(asset, sizeof(asset));
    if (check(rgba != NULL, "a whole icon decodes")) {
        check(rgba[0] == RS64_RGBA(255, 0, 0, 255), "red, solid");
        check(rgba[1] == RS64_RGBA(0, 0, 0, 255), "black, solid");
        check(rgba[2] == 0, "a texel without its top bit is clear");
    }
    free(rgba);
    check(rs64_medal_icon_decode(asset, sizeof(asset) - 1) == NULL, "a short file is refused");
    asset[1] = 3;
    check(rs64_medal_icon_decode(asset, sizeof(asset)) == NULL, "another format is refused");
    make_asset();
    asset[5]++;
    check(rs64_medal_icon_decode(asset, sizeof(asset)) == NULL, "another size is refused");
    check(rs64_medal_icon_decode(NULL, 0) == NULL, "no file is refused");
    make_asset();
}

TEST(no_icons_still_draws_the_numbers) {
    Rs64Medals m = open_medals();

    have_assets = 0;
    rs64_medal_icons_load();
    draw(&m);
    check(icon_alpha(0) == -1, "no icon without the ROM's");
    check(word_in("5:00", 0) != NULL, "the targets are there");
}

TEST(all_three_medals_and_the_live_numbers) {
    Rs64Medals m = open_medals();

    make_asset();
    have_assets = 1;
    rs64_medal_icons_load();
    draw(&m);
    check(drawn.texture_count == 3 && icon_alpha(0) == 255 && icon_alpha(1) == 255 && icon_alpha(2) == 255,
          "three bright icons");
    check(drawn.texture_count == 3 && drawn.textures[0].key != drawn.textures[1].key &&
              drawn.textures[1].key != drawn.textures[2].key,
          "each its own");
    check(word_in("2:05", -1) != NULL, "the clock, with two digits for the seconds");
    check(word_in("12%", -1) != NULL && word_in("28", -1) != NULL && word_in("51", -1) != NULL, "the live numbers");
    check(word_in("5:00", 0) && word_in("4:00", 1) && word_in("3:00", 2), "time targets under their medals");
    check(word_in("5%", 0) && word_in("10%", 1) && word_in("15%", 2), "accuracy targets");
    check(word_in("27", 0) && word_in("27", 1) && word_in("31", 2), "kill targets");
    check(word_in("45", 0) && word_in("49", 1) && word_in("50", 2), "saved targets");
    check(word_in("-", 0) && word_in("-", 1) && word_in("-", 2), "a target of 0 is a dash");
    check(line_count == 0, "nothing is marked while everything is open");
    check(word_in("MET", 0) == NULL, "nothing is met");
}

TEST(a_met_number_has_a_tick_and_a_met_medal_a_frame) {
    Rs64Medals m = open_medals();
    u32 before;
    int i;

    m.medal[0].measure[RS64_MEASURE_KILLS].state = RS64_MEDAL_MET;
    m.medal[0].measure[RS64_MEASURE_BONUS].state = RS64_MEDAL_MET;
    draw(&m);
    before = drawn.draw_count;
    check(marks(0) == 2 && marks(1) == 0, "one tick, of two strokes, and none beside the dash");
    check(word_in("27", 0)->colour != word_in("27", 1)->colour, "a met number is brighter");
    for (i = 0; i < 5; i++) {
        m.medal[0].measure[i].state = RS64_MEDAL_MET;
    }
    m.medal[0].state = RS64_MEDAL_MET;
    draw(&m);
    check(word_in("MET", 0) != NULL && word_in("MET", 1) == NULL, "the word MET");
    check(drawn.draw_count == before + 4, "and a frame of four sides");
    check(crossed(0) == 0, "with a whole icon");
}

TEST(a_lost_medal_shows_by_its_icon_only) {
    Rs64Medals m = open_medals();
    int open_words;
    int i;

    draw(&m);
    open_words = word_count;
    m.medal[2].state = RS64_MEDAL_LOST;
    draw(&m);
    check(icon_alpha(2) > 0 && icon_alpha(2) < 128 && icon_alpha(1) == 255, "the lost icon is dim, the others are not");
    check(crossed(2) == 2 && crossed(1) == 0 && crossed(0) == 0, "and crossed out");
    check(word_count == open_words, "no word is added");
    for (i = 0; i < word_count; i++) {
        check(strstr(words[i].s, "LOST") == NULL, "nothing says LOST");
    }
    m.medal[2].measure[RS64_MEASURE_TIME].state = RS64_MEDAL_LOST;
    draw(&m);
    check(marks(2) == 2 && marks(1) == 0, "the number that did it has a cross");
    check(word_in("3:00", 2)->colour != word_in("4:00", 1)->colour, "and is dim");
}

TEST(the_race_goes_by_place) {
    Rs64Medals m;

    memset(&m, 0, sizeof(m));
    m.rule = RS64_MEDALS_BY_PLACE;
    m.now[RS64_MEASURE_TIME] = 60;
    m.medal[0].state = m.medal[1].state = m.medal[2].state = RS64_MEDAL_OPEN;
    draw(&m);
    check(word_in("1ST", 2) && word_in("2ND", 1) && word_in("3RD", 0), "first is gold, third is bronze");
    check(word_in("1:00", -1) && word_in("-", -1) && word_in("YOUR PLACE DECIDES", -1), "no place before the finish");
    check(word_in("KILLS", -1) == NULL, "no targets");
    m.place = 2;
    m.medal[0].state = m.medal[1].state = RS64_MEDAL_MET;
    m.medal[2].state = RS64_MEDAL_LOST;
    draw(&m);
    check(word_in("2ND", -1) != NULL, "the place at the finish");
    check(crossed(2) == 0 && icon_alpha(2) == 255, "the race never shows a lost medal");
}

TEST(a_level_without_medals_draws_nothing) {
    Rs64Medals m;

    memset(&m, 0, sizeof(m));
    draw(&m);
    check(word_count == 0 && line_count == 0 && drawn.draw_count == 0, "an empty page");
}

static void no_overlap(const Rs64Medals *m, const char *what) {
    int i, j;

    draw(m);
    for (i = 0; i < word_count; i++) {
        const Word *a = &words[i];

        checkf(a->x0 >= RS64_LAYOUT_MEDAL_LEFT && a->x1 <= RS64_LAYOUT_MEDAL_RIGHT && a->y0 >= 0 && a->y1 <= RS64_BOTTOM_H,
               "%s: %s is on the page", what, a->s);
        for (j = i + 1; j < word_count; j++) {
            const Word *b = &words[j];

            checkf(a->x1 <= b->x0 || b->x1 <= a->x0 || a->y1 <= b->y0 || b->y1 <= a->y0, "%s: %s is clear of %s", what,
                   a->s, b->s);
        }
        for (j = 0; j < line_count; j++) {
            checkf(a->x1 <= lines[j].x0 || lines[j].x1 <= a->x0 || a->y1 <= lines[j].y0 || lines[j].y1 <= a->y0,
                   "%s: %s is clear of the marks", what, a->s);
        }
    }
}

TEST(nothing_overlaps) {
    Rs64Medals m = open_medals();
    int i, k;

    no_overlap(&m, "open");
    m.now[RS64_MEASURE_TIME] = 1000000;
    m.now[RS64_MEASURE_ACCURACY] = 100;
    m.now[RS64_MEASURE_KILLS] = 65535;
    for (k = 0; k < 3; k++) {
        m.medal[k].state = k == 2 ? RS64_MEDAL_LOST : RS64_MEDAL_MET;
        for (i = 0; i < 5; i++) {
            m.medal[k].measure[i].target = i == RS64_MEASURE_TIME ? 900 : 100;
            m.medal[k].measure[i].state = k == 2 ? RS64_MEDAL_LOST : RS64_MEDAL_MET;
        }
    }
    no_overlap(&m, "full");
    check(word_in("99:59", -1) != NULL, "the clock stops at 99:59");
    m.rule = RS64_MEDALS_BY_PLACE;
    no_overlap(&m, "race");
}
