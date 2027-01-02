#include <string.h>

#include "../src/bottom/art.h"
#include "../src/bottom/draw.h"
#include "../src/bottom/layout.h"
#include "../src/bottom/page.h"
#include "../src/bottom/page_hints.h"
#include "../src/controls.h"
#include "../src/quads.h"
#include "../src/settings.h"

#include "rs64_test.h"

#define LETTER 10

typedef struct {
    char s[32];
    float x0, y0, x1, y1;
} Word;

static Word words[16];
static int word_count;
static Rs64GfxFrame drawn;

void rs64_gfx_texture_epoch_bump(void) {
}

int rs64_bottom_text_width(int font, const char *s, int scale) {
    (void)font;
    return (int)strlen(s) * LETTER * scale;
}

int rs64_bottom_text(Rs64Quads *b, int font, const char *s, int len, int scale, float x, float y, u32 c) {
    Word *w = &words[word_count++];
    int height = (font == RS64_HEADING_FONT ? 33 : 10) * scale;

    (void)b;
    (void)c;
    memset(w, 0, sizeof(*w));
    memcpy(w->s, s, (size_t)len);
    w->x0 = x;
    w->y0 = y;
    w->x1 = x + (float)(len * LETTER * scale);
    w->y1 = y + (float)height;
    return height;
}

static void show(int page, int medals) {
    Rs64Quads b;

    word_count = 0;
    rs64_quads_begin(&b, &drawn, RS64_BOTTOM_W, RS64_BOTTOM_H, 1.0f);
    rs64_page_hints_draw(&b, page, medals);
}

static void all_pages(void) {
    rs64_settings_reset();
}

static const Word *word(const char *s) {
    int i;

    for (i = 0; i < word_count; i++) {
        if (strcmp(words[i].s, s) == 0) {
            return &words[i];
        }
    }
    return NULL;
}

static int on_the_left(const char *s) {
    const Word *w = word(s);
    return w != NULL && w->x0 >= RS64_LAYOUT_HINT_LEFT && w->x1 < RS64_BOTTOM_W / 2.0f;
}

static int on_the_right(const char *s) {
    const Word *w = word(s);
    return w != NULL && w->x0 > RS64_BOTTOM_W / 2.0f && w->x1 <= RS64_LAYOUT_HINT_RIGHT;
}

static int dots_of(u32 colour) {
    int corners = 0;
    u32 i;

    for (i = 0; i < drawn.vertex_count; i++) {
        const Rs64GfxVertex *v = &drawn.vertices[i];
        if (v->x > 500.0f && v->x < 740.0f && RS64_RGBA((int)v->r, (int)v->g, (int)v->b, 0xFF) == colour) {
            corners++;
        }
    }
    return corners / RS64_HINT_DOT_CORNERS;
}

TEST(each_page_names_the_ones_beside_it) {
    all_pages();
    show(RS64_PAGE_FLIGHT, 1);
    check(word_count == 4, "two names and two buttons");
    check(on_the_left("MEDALS") && on_the_left("LB"), "LB goes back to the medals");
    check(on_the_right("PERFORMANCE") && on_the_right("RB"), "RB goes on to performance");
    show(RS64_PAGE_PERFORMANCE, 1);
    check(on_the_left("FLIGHT") && on_the_right("MEDALS"), "around performance");
    show(RS64_PAGE_MEDALS, 1);
    check(on_the_left("PERFORMANCE") && on_the_right("FLIGHT"), "around the medals");
}

TEST(the_buttons_are_the_ones_the_player_chose) {
    all_pages();
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_DPAD_RIGHT);
    rs64_controls_bind(RS64_N64_PAGE_BACK, RS64_SRC_DPAD_LEFT);
    show(RS64_PAGE_FLIGHT, 1);
    check(on_the_left("D-LEFT") && on_the_right("D-RIGHT"), "after a change on the controls page");
    check(word("LB") == NULL && word("RB") == NULL, "and not the old ones");
    rs64_settings_reset();
}

TEST(two_pages_name_only_the_next_one) {
    all_pages();
    show(RS64_PAGE_FLIGHT, 0);
    check(word_count == 2 && on_the_right("PERFORMANCE") && on_the_right("RB"), "a level without medals");
    check(dots_of(GOLD) == 1 && dots_of(RULE) == 1, "with two dots");
}

TEST(one_page_has_no_hints) {
    all_pages();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    show(RS64_PAGE_FLIGHT, 0);
    check(word_count == 0 && drawn.vertex_count == 0, "there is nothing to turn to");
    rs64_settings_reset();
}

TEST(one_gold_dot_marks_the_page) {
    float gold[RS64_PAGES] = {0};
    int page;
    u32 i;

    all_pages();
    for (page = 0; page < RS64_PAGES; page++) {
        show(page, 1);
        checkf(dots_of(GOLD) == 1 && dots_of(RULE) == 2, "page %d: one gold dot, two dark", page);
        for (i = 0; i < drawn.vertex_count; i++) {
            const Rs64GfxVertex *v = &drawn.vertices[i];
            if (v->x > 500.0f && v->x < 740.0f && (int)v->r == 0xE1 && v->x > gold[page]) {
                gold[page] = v->x;
            }
        }
    }
    check(gold[0] < gold[1] && gold[1] < gold[2], "moving right in the order RB goes");
}

TEST(nothing_leaves_the_empty_strip) {
    int page, i;
    u32 v;

    all_pages();
    for (page = 0; page < RS64_PAGES; page++) {
        int ok = 1;
        show(page, 1);
        for (i = 0; i < word_count; i++) {
            ok &= words[i].y0 >= RS64_LAYOUT_HINT_TOP && words[i].y1 <= RS64_BOTTOM_H;
        }
        for (v = 0; v < drawn.vertex_count; v++) {
            ok &= drawn.vertices[v].y >= RS64_LAYOUT_HINT_TOP && drawn.vertices[v].y <= RS64_BOTTOM_H &&
                  drawn.vertices[v].x >= RS64_LAYOUT_HINT_LEFT && drawn.vertices[v].x <= RS64_LAYOUT_HINT_RIGHT;
        }
        checkf(ok, "page %d stays below everything the pages draw", page);
    }
}
