#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/art.h"
#include "../src/gfx/hd_pack.h"
#include "../src/bottom/build.h"
#include "../src/bottom/draw.h"
#include "../src/bottom/layout.h"
#include "../src/bottom/logo.h"
#include "../src/bottom/medal_page.h"
#include "../src/bottom/page.h"
#include "../src/bottom/performance_page.h"
#include "../src/settings.h"
#include "../src/bottom/placement.h"
#include "../src/bottom/snapshot.h"
#include "../src/quads.h"

#define GLYPH_W 6
#define GLYPH_H 8
#define ADVANCE 7

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static int layout_now = RS64_BOTTOM_WITH_RADAR;
static char glyph_log[4096];
static int glyph_log_len;
static u32 glyph_pixels[GLYPH_W * GLYPH_H];

void rs64_gfx_texture_epoch_bump(void) {
}

static int logo_loaded;

int rs64_bottom_logo_texture(Rs64GfxFrame *f) {
    return logo_loaded ? rs64_quads_texture(f, calloc(2, sizeof(u32)), 2, 1, 0, 0x1060) : -1;
}

static u16 pack_id = 0xFFFF;
static Rs64BottomPackPart pack_part;
static int pack_open;
static int pack_wide_only;

int rs64_bottom_game_image_pack(u16 texture_id, Rs64BottomPackPart *out) {
    if (texture_id != pack_id) {
        return 0;
    }
    *out = pack_part;
    return 1;
}

u32 rs64_hd_pack_find(const char *key) {
    return pack_open && strcmp(key, pack_part.key) == 0 ? 5 : 0;
}

int rs64_hd_pack_meta(u32 id, Rs64HdPackMeta *out) {
    memset(out, 0, sizeof(*out));
    out->key = pack_part.key;
    return id == 5;
}

int rs64_hd_pack_format_supported(u32 vk_format) {
    (void)vk_format;
    return 1;
}

int rs64_hd_pack_wide_art_only(void) {
    return pack_wide_only;
}

u32 rs64_hd_pack_generation(void) {
    return 1;
}

static int page_2_draws;
static float page_2_opacity;
static u32 page_2_clock;

static int drops_now;

int rs64_bottom_page_drops(void) {
    return drops_now;
}

void rs64_medal_page_draw(Rs64Quads *b, const Rs64Medals *m) {
    page_2_draws++;
    page_2_opacity = b->opacity;
    page_2_clock = m->now[0];
}

static int hint_draws;
static int hint_page;
static int hint_medals;
static float hint_opacity;

void rs64_page_hints_draw(Rs64Quads *b, int page, int medals) {
    hint_draws++;
    hint_page = page;
    hint_medals = medals;
    hint_opacity = b->opacity;
}

static int performance_draws;
static float performance_opacity;

void rs64_performance_read(Rs64Performance *out) {
    memset(out, 0, sizeof(*out));
    out->frames.fps = 59;
}

void rs64_performance_page_draw(Rs64Quads *b, const Rs64Performance *p) {
    performance_draws += p->frames.fps == 59;
    performance_opacity = b->opacity;
}

static void set_mix(Rs64BottomState *s, float mix) {
    s->page = mix > 0.5f ? RS64_PAGE_MEDALS : RS64_PAGE_FLIGHT;
    s->page_dark = 1.0f - fabsf(2.0f * mix - 1.0f);
}

static u32 image_colour(u16 id) {
    return RS64_RGBA(id & 0xFF, 0x11, 0x77, 0xFF);
}

u32 *rs64_bottom_game_image_copy(u16 texture_id, u16 *width, u16 *height) {
    u32 *p;
    int i;

    if (texture_id == 0xFFFF) {
        return NULL;
    }
    p = malloc(4 * 4 * sizeof(u32));
    for (i = 0; i < 16; i++) {
        p[i] = image_colour(texture_id);
    }
    *width = 4;
    *height = 4;
    return p;
}

int rs64_bottom_glyph(int font, unsigned char c, Rs64BottomImage *out, int *advance) {
    (void)font;
    out->width = 0;
    out->height = 0;
    out->rgba = NULL;
    *advance = ADVANCE;
    if (c <= ' ') {
        return 0;
    }
    if (glyph_log_len < (int)sizeof(glyph_log) - 1) {
        glyph_log[glyph_log_len++] = (char)c;
        glyph_log[glyph_log_len] = '\0';
    }
    out->width = GLYPH_W;
    out->height = GLYPH_H;
    out->rgba = glyph_pixels;
    return 1;
}

int rs64_bottom_text_width(int font, const char *s, int scale) {
    (void)font;
    return (int)strlen(s) * ADVANCE * scale;
}

int rs64_bottom_wrap(int font, const char *s, int scale, int max_width, int *line_starts, int max_lines) {
    int per_line = max_width / (ADVANCE * scale);
    int len = (int)strlen(s);
    int at = 0;
    int n = 0;

    (void)font;
    while (at < len) {
        int end = at + per_line;
        if (n < max_lines) {
            line_starts[n] = at;
        }
        n++;
        if (end >= len) {
            break;
        }
        while (end > at && s[end] != ' ') {
            end--;
        }
        if (end == at) {
            end = at + per_line;
        }
        at = end;
        while (s[at] == ' ') {
            at++;
        }
    }
    return n;
}

int rs64_bottom_line_height(int font, int scale) {
    (void)font;
    return 10 * scale;
}

static Rs64BottomState full_state(void) {
    Rs64BottomState s;
    int i;

    memset(&s, 0, sizeof(s));
    s.in_mission = 1;
    s.has_radar = 1;
    for (i = 0; i < 2048; i++) {
        s.map[i] = (u8)(i * 7);
    }
    s.map[0] = 0x12;
    for (i = 0; i < 16; i++) {
        s.palette[i] = RS64_RGBA(i * 16, i * 16, i * 16, 210);
    }
    s.cone_dir_x = 1.0f;
    s.cone_dir_z = 0.0f;
    s.cone_alpha = 0.8f;
    s.objective_count = 3;
    s.objectives[0].text_id = 0x43;
    s.objectives[0].done = 1;
    s.objectives[1].text_id = 0x44;
    s.objectives[2].text_id = 0x45;
    strcpy(s.objective_text[0], "PROTECT THE HOMESTEADS");
    strcpy(s.objective_text[1], "DESTROY THE PROBE DROIDS");
    strcpy(s.objective_text[2], "PROTECT MOS EISLEY");
    s.shield_upper = RS64_RGBA(0x4F, 0xD9, 0x26, 0xB9);
    s.shield_lower = RS64_RGBA(0xFF, 0xFF, 0x00, 0x5C);
    s.lives = 3;
    s.has_weapon = 1;
    s.weapon_id = 2;
    s.weapon_level = 1;
    s.weapon_ammo = 6;
    s.weapon_ring = RS64_RGBA(0xD1, 0xB8, 0x07, 0xFF);
    s.heading_x = 0.0f;
    s.heading_z = 1.0f;
    s.map_u = 20.0f;
    s.map_v = 30.0f;
    s.hud_opacity = 1.0f;
    s.image_ids[RS64_IMAGE_CRAFT] = 21;
    s.image_ids[RS64_IMAGE_WEAPON] = 22;
    s.image_ids[RS64_IMAGE_RING] = 23;
    for (i = 0; i < 10; i++) {
        s.image_ids[RS64_IMAGE_DIGIT0 + i] = (u16)(30 + i);
    }
    return s;
}

typedef struct {
    float x0, y0, x1, y1;
} Bounds;

static Bounds bounds(const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    Bounds b = {1e9f, 1e9f, -1e9f, -1e9f};
    u32 i;

    for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i++) {
        const Rs64GfxVertex *v = &f->vertices[i];
        b.x0 = v->x < b.x0 ? v->x : b.x0;
        b.y0 = v->y < b.y0 ? v->y : b.y0;
        b.x1 = v->x > b.x1 ? v->x : b.x1;
        b.y1 = v->y > b.y1 ? v->y : b.y1;
    }
    return b;
}

static int inside(Bounds b, Rs64Box r) {
    return b.x0 >= r.x - 0.5f && b.y0 >= r.y - 0.5f && b.x1 <= r.x + r.w + 0.5f && b.y1 <= r.y + r.h + 0.5f;
}

static int touches(Bounds b, Rs64Box r) {
    return b.x0 < r.x + r.w && r.x < b.x1 && b.y0 < r.y + r.h && r.y < b.y1;
}

static int draws_inside(const Rs64GfxFrame *f, int item) {
    int n = 0;
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        if (f->draws[i].vertex_count > 0 && inside(bounds(f, &f->draws[i]), rs64_bottom_box(layout_now, item))) {
            n++;
        }
    }
    return n;
}

static int draws_touching(const Rs64GfxFrame *f, int item) {
    int n = 0;
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        if (f->draws[i].vertex_count > 0 && touches(bounds(f, &f->draws[i]), rs64_bottom_box(layout_now, item))) {
            n++;
        }
    }
    return n;
}

static const Rs64GfxTexture *texture_of(const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    if (d->texture_count < 1 || d->texture[0] < 0 || (u32)d->texture[0] >= f->texture_count) {
        return NULL;
    }
    return &f->textures[d->texture[0]];
}

static int image_draws_in(const Rs64GfxFrame *f, u16 id, int item) {
    int n = 0;
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxTexture *t = texture_of(f, &f->draws[i]);
        if (t != NULL && t->rgba != NULL && t->width == 4 && t->height == 4 && t->rgba[0] == image_colour(id) &&
            (item < 0 || inside(bounds(f, &f->draws[i]), rs64_bottom_box(layout_now, item)))) {
            n++;
        }
    }
    return n;
}

static const Rs64GfxDraw *map_draw(const Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxTexture *t = texture_of(f, &f->draws[i]);
        if (t != NULL && t->width == 64 && t->height == 64) {
            return &f->draws[i];
        }
    }
    return NULL;
}

TEST(every_item_present_draws) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    const Rs64GfxDraw *m;
    char what[96];
    int item;
    u32 i;

    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(f.width == RS64_BOTTOM_W && f.height == RS64_BOTTOM_H, "frame is 1240x1080");
    check(f.vi.valid == 0, "no VI placement on the bottom frame");
    for (item = 0; item < RS64_HUD_ITEMS; item++) {
        snprintf(what, sizeof(what), "item %d draws inside its box", item);
        check(draws_inside(&f, item) > 0, what);
    }
    for (i = 0; i < f.draw_count; i++) {
        Bounds b = bounds(&f, &f.draws[i]);
        snprintf(what, sizeof(what), "draw %u is screen space and on the screen", i);
        check(f.draws[i].screen_space && b.x0 >= 0 && b.y0 >= 0 && b.x1 <= RS64_BOTTOM_W && b.y1 <= RS64_BOTTOM_H, what);
    }
    check(image_draws_in(&f, 21, RS64_HUD_SHIELDS) == 2, "the craft outline is drawn twice in the shields box");
    check(image_draws_in(&f, 22, RS64_HUD_WEAPON) == 1, "the weapon icon is in the weapon box");
    check(image_draws_in(&f, 30 + 3, RS64_HUD_LIVES) == 1, "the lives digit 3 is in the lives box");
    check(image_draws_in(&f, 30 + 6, RS64_HUD_WEAPON) == 1, "the ammo digit 6 is in the weapon box");
    m = map_draw(&f);
    check(m != NULL, "the radar map is a 64x64 texture");
    if (m != NULL) {
        const Rs64GfxTexture *t = texture_of(&f, m);
        Bounds b = bounds(&f, m);
        const Rs64GfxVertex *top = NULL;
        u32 k;

        check(t->nearest == 1, "the map is nearest filtered");
        check(t->clamp_s == 0 && t->clamp_t == 0, "the map wraps");
        check(t->rgba[0] == s.palette[1] && t->rgba[1] == s.palette[2], "texels 0 and 1 are the high and low nibble");
        check(t->rgba[64] == s.palette[s.map[32] >> 4], "row 1 starts 0x20 bytes on");
        check(fabsf((b.x0 + b.x1) / 2 - 440) < 1 && fabsf((b.y0 + b.y1) / 2 - 540) < 1, "the map is centred at 440,540");
        check(b.x1 - b.x0 > 700 && b.x1 - b.x0 < 730, "the map window is about 711 across");
        for (k = m->first_vertex; k < m->first_vertex + m->vertex_count; k++) {
            if (top == NULL || f.vertices[k].y < top->y) {
                top = &f.vertices[k];
            }
        }
        check(top != NULL && fabsf(top->s - 20.0f) < 0.05f && fabsf(top->t - (30.0f + 28.8f)) < 0.05f,
              "heading +z points up: the top edge samples 28.8 texels ahead");
    }
    free(f.vertices);
    free(f.draws);
    for (i = 0; i < f.texture_count; i++) {
        free(f.textures[i].rgba);
    }
    free(f.textures);
}

TEST(map_turns_with_the_heading) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    const Rs64GfxDraw *m;

    s.heading_x = 1.0f;
    s.heading_z = 0.0f;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    m = map_draw(&f);
    check(m != NULL, "map present");
    if (m != NULL) {
        const Rs64GfxVertex *top = NULL;
        const Rs64GfxVertex *right = NULL;
        u32 k;
        for (k = m->first_vertex; k < m->first_vertex + m->vertex_count; k++) {
            if (top == NULL || f.vertices[k].y < top->y) {
                top = &f.vertices[k];
            }
            if (right == NULL || f.vertices[k].x > right->x) {
                right = &f.vertices[k];
            }
        }
        check(fabsf(top->s - (20.0f + 28.8f)) < 0.05f && fabsf(top->t - 30.0f) < 0.05f, "heading +x: up samples +x");
        check(fabsf(right->s - 20.0f) < 0.05f && fabsf(right->t - (30.0f - 28.8f)) < 0.05f,
              "heading +x: right samples -z, as updateRadarMapTexCoords");
    }
    rs64_bottom_build(&s, &f);
    check(map_draw(&f) != NULL, "a second build into the same frame works");
}

TEST(missing_items_leave_their_box_empty) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    s.has_radar = 0;
    s.has_weapon = 0;
    s.image_ids[RS64_IMAGE_WEAPON] = 0xFFFF;
    s.image_ids[RS64_IMAGE_RING] = 0xFFFF;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(draws_touching(&f, RS64_HUD_RADAR) == 0, "no radar: the radar block is empty");
    check(draws_touching(&f, RS64_HUD_WEAPON) == 0, "no weapon: the weapon block is empty");
    check(map_draw(&f) == NULL, "no radar: no map texture");
    check(draws_inside(&f, RS64_HUD_SHIELDS) > 0 && draws_inside(&f, RS64_HUD_OBJECTIVES) > 0,
          "the other items still draw");

    s = full_state();
    s.weapon_ammo = -1;
    rs64_bottom_build(&s, &f);
    {
        int digits = 0;
        int d;
        for (d = 0; d < 10; d++) {
            digits += image_draws_in(&f, (u16)(30 + d), RS64_HUD_WEAPON);
        }
        check(digits == 0, "unlimited ammo shows no number");
    }
    s.weapon_ammo = 150;
    rs64_bottom_build(&s, &f);
    check(image_draws_in(&f, 39, RS64_HUD_WEAPON) == 2, "ammo over 99 shows 99");
}

static int text_height(const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    const Rs64GfxTexture *t = texture_of(f, d);
    Bounds b;

    if (t == NULL || t->height != GLYPH_H || d->vertex_count == 0) {
        return 0;
    }
    b = bounds(f, d);
    return inside(b, rs64_bottom_box(layout_now, RS64_HUD_OBJECTIVES)) ? (int)(b.y1 - b.y0 + 0.5f) : 0;
}

static int only_text_scales(const Rs64GfxFrame *f, int heading, int body) {
    int headings = 0;
    int bodies = 0;
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        int h = text_height(f, &f->draws[i]);
        if (h == 0) {
            continue;
        }
        if (headings == 0) {
            headings = h == heading * GLYPH_H;
        } else if (h == body * GLYPH_H) {
            bodies++;
        } else {
            return 0;
        }
    }
    return headings && bodies > 0;
}

static int same_picture(const Rs64GfxFrame *a, const Rs64GfxFrame *b) {
    return a->draw_count == b->draw_count && a->vertex_count == b->vertex_count &&
           memcmp(a->vertices, b->vertices, a->vertex_count * sizeof(*a->vertices)) == 0;
}

static const Rs64GfxDraw *pack_draw(const Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxTexture *t = texture_of(f, &f->draws[i]);
        if (t != NULL && t->hd_key[0] != 0) {
            return &f->draws[i];
        }
    }
    return NULL;
}

TEST(hud_pictures_come_from_the_pack) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;
    const Rs64GfxDraw *d;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &plain);
    snprintf(pack_part.key, sizeof(pack_part.key), "data/ov/ov_xwing/00_ov_xwing");
    pack_part.y = 0;
    pack_part.sheet_height = 0;
    pack_id = s.image_ids[RS64_IMAGE_CRAFT];
    rs64_bottom_build(&s, &f);
    check(pack_draw(&f) == NULL && same_picture(&plain, &f), "without a pack nothing changes");
    pack_open = 1;
    rs64_bottom_build(&s, &f);
    d = pack_draw(&f);
    check(d != NULL, "the craft is the pack's");
    if (d != NULL) {
        check(!texture_of(&f, d)->nearest, "and is drawn smooth");
        check(texture_of(&f, d)->key != 0 && texture_of(&f, d)->rgba != NULL, "the game's picture is there to fall back on");
        check(memcmp(f.vertices, plain.vertices, f.vertex_count * sizeof(*f.vertices)) == 0, "nothing moves");
    }
    pack_wide_only = 1;
    rs64_bottom_build(&s, &f);
    check(pack_draw(&f) == NULL, "HD TEXTURES off keeps the game's picture");
    pack_wide_only = 0;
    snprintf(pack_part.key, sizeof(pack_part.key), "data/ov/ov_font/00_ov_font");
    pack_part.y = 28;
    pack_part.sheet_height = 40;
    s.lives = 7;
    pack_id = s.image_ids[RS64_IMAGE_DIGIT0 + 7];
    rs64_bottom_build(&s, &f);
    d = pack_draw(&f);
    check(d != NULL && d->picture_t[0] == 28.0f && texture_of(&f, d)->n64_height == 40 && texture_of(&f, d)->n64_width == 4,
          "a digit is its part of the strip");
    if (d != NULL) {
        const Rs64GfxVertex *v = &f.vertices[d->first_vertex];
        const Rs64GfxVertex *w = v;
        const Rs64GfxVertex *p = &plain.vertices[d->first_vertex];
        float bottom = 0.0f, was = 0.0f;
        u32 i;

        for (i = 0; i < d->vertex_count; i++) {
            bottom = fmaxf(bottom, w[i].t);
            was = fmaxf(was, p[i].t);
        }
        check(bottom == was * 3.0f / 4.0f, "its last row, smeared by the next digit, is left out");
    }
    pack_open = 0;
    pack_id = 0xFFFF;
}

TEST(an_item_on_the_top_only_leaves_the_bottom) {
    static const struct {
        Rs64Setting setting;
        int items[2];
    } cases[2] = {
        {RS64_SET_HUD_SHIELDS, {RS64_HUD_SHIELDS, RS64_HUD_LIVES}},
        {RS64_SET_HUD_WEAPON, {RS64_HUD_WEAPON, RS64_HUD_WEAPON}},
    };
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    int c, item;

    memset(&f, 0, sizeof(f));
    for (c = 0; c < 2; c++) {
        rs64_settings_reset();
        rs64_settings_set(cases[c].setting, RS64_HUD_AT_TOP);
        rs64_bottom_build(&s, &f);
        for (item = 0; item < RS64_HUD_ITEMS; item++) {
            int gone = item == cases[c].items[0] || item == cases[c].items[1];
            checkf((draws_touching(&f, item) == 0) == gone, "case %d: item %d %s", c, item, gone ? "is gone" : "stays");
        }
    }
    rs64_settings_reset();
}

TEST(both_is_the_same_picture_as_the_bottom) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    rs64_settings_reset();
    rs64_bottom_build(&s, &plain);
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_BOTH);
    rs64_settings_set(RS64_SET_HUD_SHIELDS, RS64_HUD_AT_BOTH);
    rs64_settings_set(RS64_SET_HUD_WEAPON, RS64_HUD_AT_BOTH);
    rs64_bottom_build(&s, &f);
    check(same_picture(&plain, &f), "both changes nothing on the bottom");
    rs64_settings_reset();
}

TEST(the_radar_on_the_top_makes_the_objectives_large) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    int item;
    u32 i;

    memset(&f, 0, sizeof(f));
    rs64_settings_reset();
    rs64_bottom_build(&s, &f);
    check(only_text_scales(&f, 1, 2), "with the radar: the usual text");
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    layout_now = RS64_BOTTOM_NO_RADAR;
    rs64_bottom_build(&s, &f);
    check(map_draw(&f) == NULL, "no radar map");
    check(only_text_scales(&f, 2, 4), "the objectives are twice as large");
    for (item = RS64_HUD_SHIELDS; item < RS64_HUD_ITEMS; item++) {
        checkf(draws_inside(&f, item) > 0, "item %d draws in its new box", item);
    }
    check(image_draws_in(&f, 21, RS64_HUD_SHIELDS) == 2, "the craft moved up");
    check(image_draws_in(&f, 33, RS64_HUD_LIVES) == 1, "the lives moved up");
    check(image_draws_in(&f, 22, RS64_HUD_WEAPON) == 1 && image_draws_in(&f, 36, RS64_HUD_WEAPON) == 1,
          "the weapon and its count moved up");
    for (i = 0; i < f.draw_count; i++) {
        Bounds b = bounds(&f, &f.draws[i]);
        checkf(b.x1 <= 840.5f || b.y1 <= 388.5f, "draw %u is not left at its old place", i);
    }
    layout_now = RS64_BOTTOM_WITH_RADAR;
    rs64_settings_reset();
}

TEST(everything_on_the_top_leaves_only_the_objectives) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    u32 i;

    memset(&f, 0, sizeof(f));
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    rs64_settings_set(RS64_SET_HUD_SHIELDS, RS64_HUD_AT_TOP);
    rs64_settings_set(RS64_SET_HUD_WEAPON, RS64_HUD_AT_TOP);
    layout_now = RS64_BOTTOM_NO_RADAR;
    rs64_bottom_build(&s, &f);
    check(f.draw_count > 0, "the objectives draw");
    for (i = 0; i < f.draw_count; i++) {
        checkf(inside(bounds(&f, &f.draws[i]), rs64_bottom_box(layout_now, RS64_HUD_OBJECTIVES)), "draw %u is an objective", i);
    }
    layout_now = RS64_BOTTOM_WITH_RADAR;
    rs64_settings_reset();
}

TEST(long_objectives_shrink_until_they_all_fit) {
    static const int lengths[3] = {40, 100, 127};
    static const int words[3] = {6, 6, 21};
    static const int scales[3] = {4, 3, 2};
    Rs64GfxFrame f;
    int k, i;

    memset(&f, 0, sizeof(f));
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    layout_now = RS64_BOTTOM_NO_RADAR;
    for (k = 0; k < 3; k++) {
        Rs64BottomState s = full_state();
        s.objective_count = 4;
        s.objectives[3].text_id = 0x46;
        for (i = 0; i < 4; i++) {
            int n;
            for (n = 0; n < lengths[k]; n++) {
                s.objective_text[i][n] = n % words[k] == words[k] - 1 ? ' ' : (char)('A' + i);
            }
            s.objective_text[i][lengths[k] - 1] = (char)('W' + i);
            s.objective_text[i][lengths[k]] = '\0';
        }
        glyph_log_len = 0;
        glyph_log[0] = '\0';
        rs64_bottom_build(&s, &f);
        checkf(only_text_scales(&f, 2, scales[k]), "case %d: scale %d", k, scales[k]);
        for (i = 0; i < 4; i++) {
            checkf(strchr(glyph_log, 'W' + i) != NULL, "case %d: objective %d is whole", k, i);
        }
    }
    layout_now = RS64_BOTTOM_WITH_RADAR;
    rs64_settings_reset();
}

TEST(a_level_without_a_radar_keeps_the_usual_layout) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    s.has_radar = 0;
    memset(&f, 0, sizeof(f));
    rs64_settings_reset();
    rs64_bottom_build(&s, &f);
    check(only_text_scales(&f, 1, 2) && draws_inside(&f, RS64_HUD_WEAPON) > 0, "nothing grows or moves");
}

TEST(objectives_show_text_and_box_only) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    int d;
    int i;

    s.objective_count = 4;
    s.objectives[3].text_id = 0x46;
    s.objectives[3].hidden = 1;
    strcpy(s.objective_text[3], "HIDDEN ONE");
    glyph_log_len = 0;
    glyph_log[0] = '\0';
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(strstr(glyph_log, "OBJECTIVES") != NULL, "the heading is drawn");
    check(strstr(glyph_log, "PROTECTTHEHOMESTEADS") != NULL, "objective 1 text is drawn");
    check(strstr(glyph_log, "DESTROYTHEPROBEDROIDS") != NULL, "objective 2 text is drawn");
    check(strstr(glyph_log, "PROTECTMOSEISLEY") != NULL, "objective 3 text is drawn");
    check(strstr(glyph_log, "HIDDEN") == NULL, "a hidden objective is not drawn");
    check(strstr(glyph_log, "SHIELDS") != NULL && strstr(glyph_log, "LIVES") != NULL, "shields and lives labels");
    for (i = 0; glyph_log[i]; i++) {
        if (glyph_log[i] >= '0' && glyph_log[i] <= '9') {
            check(0, "no digit is drawn as text");
            break;
        }
    }
    for (d = 0; d < 10; d++) {
        check(image_draws_in(&f, (u16)(30 + d), RS64_HUD_OBJECTIVES) == 0, "no digit image in the objectives");
    }
    {
        int gold = 0;
        int dim = 0;
        u32 k;
        for (k = 0; k < f.draw_count; k++) {
            const Rs64GfxDraw *dr = &f.draws[k];
            const Rs64GfxVertex *v = &f.vertices[dr->first_vertex];
            if (dr->vertex_count == 0 || !inside(bounds(&f, dr), rs64_bottom_box(layout_now, RS64_HUD_OBJECTIVES))) {
                continue;
            }
            gold += v->r == 0xE1 && v->g == 0xAF && v->b == 0x00;
            dim += v->r == 0xA0 && v->g == 0x7D && v->b == 0x00;
        }
        check(gold > 0, "open objectives and the heading are menu gold");
        check(dim > 0, "a done objective is the done colour");
    }
}

TEST(opacity_fades_every_item) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    u32 i;
    int over = 0;

    s.hud_opacity = 0.25f;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(f.draw_count > 0, "something draws at quarter opacity");
    for (i = 0; i < f.vertex_count; i++) {
        over += f.vertices[i].a > 64;
    }
    check(over == 0, "no vertex is more opaque than the HUD opacity");
}

TEST(outside_mission_is_the_panel) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    s.in_mission = 0;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(f.width == RS64_BOTTOM_W && f.height == RS64_BOTTOM_H, "panel frame is 1240x1080");
    check(f.draw_count == 0, "outside a mission the panel is plain black");
    s = full_state();
    rs64_bottom_build(&s, &f);
    check(f.draw_count > 0, "back in a mission it draws again");
    s.in_mission = 0;
    rs64_bottom_build(&s, &f);
    check(f.draw_count == 0 && f.vertex_count == 0 && f.texture_count == 0, "the panel leaves nothing stale");
}

static const Rs64GfxDraw *exit_cover(const Rs64GfxFrame *f) {
    const Rs64GfxDraw *d = &f->draws[f->draw_count - 1];
    Bounds b = bounds(f, d);

    return b.x0 == 0.0f && b.y0 == 0.0f && b.x1 == RS64_BOTTOM_W && b.y1 == RS64_BOTTOM_H ? d : NULL;
}

TEST(mission_exit_fade_starts_at_the_mission_picture) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(f.draw_count > 0, "exit fade: a mission draws");
    check(exit_cover(&f) == NULL, "exit fade: nothing covers the bottom outside a mission exit");
}

TEST(mission_exit_fade_covers_the_whole_bottom_evenly) {
    static const float amounts[3] = {0.25f, 0.5f, 0.75f};
    int k;

    for (k = 0; k < 3; k++) {
        Rs64BottomState s = full_state();
        Rs64GfxFrame plain, f;
        const Rs64GfxDraw *d;
        u32 i;
        int wrong = 0;

        s.hud_opacity = 0.5f;
        memset(&plain, 0, sizeof(plain));
        memset(&f, 0, sizeof(f));
        rs64_bottom_build(&s, &plain);
        s.exit_fade = amounts[k];
        rs64_bottom_build(&s, &f);
        checkf(f.draw_count == plain.draw_count + 1, "exit fade %.2f: one draw is added", amounts[k]);
        checkf(memcmp(f.vertices, plain.vertices, plain.vertex_count * sizeof(*f.vertices)) == 0,
               "exit fade %.2f: the mission picture under it is unchanged", amounts[k]);
        d = exit_cover(&f);
        checkf(d != NULL, "exit fade %.2f: the last draw covers the whole bottom", amounts[k]);
        if (d == NULL) {
            continue;
        }
        for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i++) {
            const Rs64GfxVertex *v = &f.vertices[i];
            wrong += v->r != 0 || v->g != 0 || v->b != 0 || v->a != (u8)(amounts[k] * 255.0f);
        }
        checkf(wrong == 0, "exit fade %.2f: black at that share, whatever the HUD opacity", amounts[k]);
    }
}

TEST(mission_exit_fade_ends_at_the_menu_picture) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    s.exit_fade = 1.0f;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(f.width == RS64_BOTTOM_W && f.height == RS64_BOTTOM_H, "exit fade: the last frame is 1240x1080");
    check(f.draw_count == 0 && f.vertex_count == 0, "exit fade: the last frame is the menus' plain black");
}

static const Rs64GfxDraw *logo_draw(const Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxTexture *t = texture_of(f, &f->draws[i]);
        if (t != NULL && t->key == 0x1060) {
            return &f->draws[i];
        }
    }
    return NULL;
}

static int logo_alpha(const Rs64GfxFrame *f) {
    const Rs64GfxDraw *d = logo_draw(f);

    return d == NULL ? 0 : f->vertices[d->first_vertex].a;
}

static int only_the_logo(const Rs64GfxFrame *f) {
    return f->draw_count == 1 && f->texture_count == 1 && logo_alpha(f) == 255;
}

TEST(outside_mission_shows_the_logo_at_full_brightness) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    u32 i;
    int wrong = 0;

    logo_loaded = 1;
    s.in_mission = 0;
    s.hud_opacity = 0.0f;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    if (check(only_the_logo(&f), "outside a mission only the logo is drawn")) {
        Bounds b = bounds(&f, logo_draw(&f));
        check(b.x0 == 44 && b.y0 == 396 && b.x1 == 1196 && b.y1 == 684, "the logo is 1152x288 in the middle");
        for (i = 0; i < f.vertex_count; i++) {
            const Rs64GfxVertex *v = &f.vertices[i];
            wrong += v->r != 255 || v->g != 255 || v->b != 255 || v->a != 255;
        }
        check(wrong == 0, "the logo is not dimmed");
    }
    logo_loaded = 0;
}

TEST(flight_never_shows_the_logo) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    logo_loaded = 1;
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &f);
    check(logo_draw(&f) == NULL && f.draw_count > 0, "flight has the HUD and no logo");
    s.hud_opacity = 0.0f;
    rs64_bottom_build(&s, &f);
    check(logo_draw(&f) == NULL, "flight with the HUD switched off has no logo");
    logo_loaded = 0;
}

TEST(the_logo_fades_over_the_hud) {
    static const float amounts[3] = {0.25f, 0.5f, 0.75f};
    Rs64GfxFrame f;
    int k;

    logo_loaded = 1;
    memset(&f, 0, sizeof(f));
    for (k = 0; k < 3; k++) {
        Rs64BottomState s = full_state();

        s.logo = amounts[k];
        s.hud_opacity = 1.0f - amounts[k];
        rs64_bottom_build(&s, &f);
        checkf(logo_alpha(&f) == (int)(amounts[k] * 255.0f), "cutscene %.2f: the logo has that share, not %d of 255",
               amounts[k], logo_alpha(&f));
        check(f.draw_count > 1 && logo_draw(&f) == &f.draws[f.draw_count - 1], "the logo is drawn last");
        check(draws_inside(&f, RS64_HUD_SHIELDS) > 0, "the HUD is still under it");
        s = full_state();
        s.exit_fade = amounts[k];
        rs64_bottom_build(&s, &f);
        checkf(logo_alpha(&f) == (int)(amounts[k] * 255.0f), "exit %.2f: the logo has that share, not %d of 255",
               amounts[k], logo_alpha(&f));
        check(f.draw_count > 1 && logo_draw(&f) == &f.draws[f.draw_count - 1], "the logo is over the black cover");
        s.logo = 1.0f;
        rs64_bottom_build(&s, &f);
        check(only_the_logo(&f), "an exit from a cutscene keeps the logo steady");
    }
    logo_loaded = 0;
}

TEST(every_way_out_of_flight_ends_at_the_menu_picture) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    logo_loaded = 1;
    memset(&f, 0, sizeof(f));
    s.logo = 1.0f;
    rs64_bottom_build(&s, &f);
    check(only_the_logo(&f), "a cutscene ends as the menus' logo");
    s = full_state();
    s.exit_fade = 1.0f;
    rs64_bottom_build(&s, &f);
    check(only_the_logo(&f), "a mission exit ends as the menus' logo");
    logo_loaded = 0;
}

static void free_frame(Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->texture_count; i++) {
        free(f->textures[i].rgba);
    }
    free(f->textures);
    free(f->vertices);
    free(f->draws);
}

static int same_textures(const Rs64GfxFrame *a, const Rs64GfxFrame *b) {
    u32 i;

    if (a->texture_count != b->texture_count) {
        return 0;
    }
    for (i = 0; i < a->texture_count; i++) {
        const Rs64GfxTexture *x = &a->textures[i];
        const Rs64GfxTexture *y = &b->textures[i];
        if (x->width != y->width || x->height != y->height || x->key != y->key || x->rgba == y->rgba ||
            memcmp(x->rgba, y->rgba, (size_t)x->width * x->height * 4) != 0) {
            return 0;
        }
    }
    return 1;
}

TEST(same_text_is_composed_once) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame a;
    Rs64GfxFrame b;
    unsigned before;
    unsigned first;

    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    strcpy(s.objective_text[2], "GUARD THE SANDCRAWLER");
    before = rs64_bottom_text_composed();
    rs64_bottom_build(&s, &a);
    first = rs64_bottom_text_composed() - before;
    check(first > 0, "same_text: new strings are composed");
    before = rs64_bottom_text_composed();
    rs64_bottom_build(&s, &b);
    checkf(rs64_bottom_text_composed() == before, "same_text: a rebuild composes no text, composed %u",
           rs64_bottom_text_composed() - before);
    check(same_textures(&a, &b), "same_text: the rebuild has the same texture pixels and keys in its own copies");
    check(a.vertex_count == b.vertex_count && memcmp(a.vertices, b.vertices, a.vertex_count * sizeof(*a.vertices)) == 0,
          "same_text: the rebuild has the same vertices");
    strcpy(s.objective_text[2], "GUARD THE JAWAS");
    before = rs64_bottom_text_composed();
    rs64_bottom_build(&s, &b);
    check(rs64_bottom_text_composed() == before + 1, "same_text: only the changed line is composed");
    free_frame(&a);
    free_frame(&b);
}

int main(void) {
    int i;

    for (i = 0; i < GLYPH_W * GLYPH_H; i++) {
        glyph_pixels[i] = RS64_RGBA(255, 255, 255, 255);
    }
    return rs64_test_run();
}

TEST(the_logo_setting_off_is_black_with_the_same_fades) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame on;
    Rs64GfxFrame off;

    logo_loaded = 1;
    memset(&on, 0, sizeof(on));
    memset(&off, 0, sizeof(off));
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_OFF);
    s.in_mission = 0;
    rs64_bottom_build(&s, &off);
    check(off.draw_count == 0 && off.texture_count == 0, "off: black outside a mission");
    s = full_state();
    s.logo = 1.0f;
    rs64_bottom_build(&s, &off);
    check(off.draw_count == 0, "off: black in a cutscene");
    s = full_state();
    s.exit_fade = 1.0f;
    rs64_bottom_build(&s, &off);
    check(off.draw_count == 0, "off: black after an exit");
    s = full_state();
    s.logo = 0.5f;
    s.hud_opacity = 0.5f;
    s.exit_fade = 0.25f;
    rs64_bottom_build(&s, &off);
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_ON);
    rs64_bottom_build(&s, &on);
    check(logo_draw(&off) == NULL && logo_draw(&on) != NULL, "a fade has the logo only when it is on");
    check(off.vertex_count + 6 == on.vertex_count &&
              memcmp(off.vertices, on.vertices, off.vertex_count * sizeof(*off.vertices)) == 0,
          "the rest of the fade is the same");
    logo_loaded = 0;
}

static int same_page_1(const Rs64GfxFrame *a, const Rs64GfxFrame *b, float share) {
    u32 i;

    if (a->vertex_count != b->vertex_count || a->draw_count != b->draw_count || a->texture_count != b->texture_count) {
        return 0;
    }
    for (i = 0; i < a->vertex_count; i++) {
        const Rs64GfxVertex *v = &a->vertices[i], *w = &b->vertices[i];
        if (v->x != w->x || v->y != w->y || v->r != w->r || v->g != w->g || v->b != w->b ||
            fabsf(v->a * share - w->a) > 1.0f) {
            return 0;
        }
    }
    return 1;
}

TEST(the_pages_fade_through_black) {
    static const float mixes[7] = {0.0f, 0.25f, 0.4f, 0.5f, 0.6f, 0.75f, 1.0f};
    static const float first[7] = {1.0f, 0.5f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f};
    static const float second[7] = {0.0f, 0.0f, 0.0f, 0.0f, 0.2f, 0.5f, 1.0f};
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;
    int i;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    logo_loaded = 1;
    s.hud_opacity = 0.8f;
    rs64_bottom_build(&s, &plain);
    s.medals.now[0] = 77;
    for (i = 0; i < 7; i++) {
        set_mix(&s, mixes[i]);
        page_2_draws = 0;
        rs64_bottom_build(&s, &f);
        checkf(first[i] > 0.0f ? same_page_1(&plain, &f, first[i]) : f.draw_count == 0, "mix %.2f: page 1 has %.1f of its light",
               mixes[i], first[i]);
        checkf(page_2_draws == (second[i] > 0.0f), "mix %.2f: page 2 is drawn %d times", mixes[i], page_2_draws);
        checkf(second[i] == 0.0f || fabsf(page_2_opacity - second[i] * 0.8f) < 1e-4f, "mix %.2f: page 2 has %f", mixes[i],
               page_2_opacity);
        check(logo_draw(&f) == NULL, "a page switch never shows the logo");
    }
    check(page_2_clock == 77, "page 2 gets the medals");
    logo_loaded = 0;
}

TEST(page_2_leaves_flight_as_page_1_does) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;

    memset(&f, 0, sizeof(f));
    logo_loaded = 1;
    set_mix(&s, 1.0f);
    s.exit_fade = 0.5f;
    page_2_draws = 0;
    rs64_bottom_build(&s, &f);
    check(page_2_draws == 1 && f.draw_count == 2 && exit_cover(&f) == NULL && logo_alpha(&f) == 127,
          "the exit covers page 2 and brings the logo");
    s.exit_fade = 1.0f;
    page_2_draws = 0;
    rs64_bottom_build(&s, &f);
    check(page_2_draws == 0 && only_the_logo(&f), "and ends at the logo alone");
    s = full_state();
    set_mix(&s, 1.0f);
    s.logo = 0.5f;
    s.hud_opacity = 0.5f;
    page_2_draws = 0;
    rs64_bottom_build(&s, &f);
    check(page_2_draws == 1 && fabsf(page_2_opacity - 0.5f) < 1e-4f && logo_alpha(&f) == 127, "a cutscene fades page 2 to the logo");
    logo_loaded = 0;
}

TEST(the_medal_setting_off_shows_page_1_at_once) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &plain);
    set_mix(&s, 1.0f);
    page_2_draws = 0;
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_build(&s, &f);
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON);
    check(page_2_draws == 0 && same_page_1(&plain, &f, 1.0f), "OFF, with the panel still open");
}

TEST(the_performance_page_has_its_own_light) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &plain);
    s.page = RS64_PAGE_PERFORMANCE;
    s.page_dark = 0.25f;
    s.hud_opacity = 0.8f;
    performance_draws = 0;
    page_2_draws = 0;
    rs64_bottom_build(&s, &f);
    check(performance_draws == 1 && page_2_draws == 0 && f.draw_count == 0, "performance and nothing else");
    check(fabsf(performance_opacity - 0.6f) < 1e-4f, "at three quarters of the light");
    s.hud_opacity = 1.0f;
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_build(&s, &f);
    check(performance_draws == 2, "the medal setting does not matter to it");
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    rs64_bottom_build(&s, &f);
    check(performance_draws == 2 && same_page_1(&plain, &f, 1.0f), "its own setting shows flight at once");
    rs64_settings_reset();
}

TEST(every_page_has_the_hints_in_its_own_light) {
    static const int pages[] = {RS64_PAGE_FLIGHT, RS64_PAGE_PERFORMANCE, RS64_PAGE_MEDALS};
    Rs64BottomState s = full_state();
    Rs64GfxFrame f;
    int i;

    memset(&f, 0, sizeof(f));
    s.can_turn = 1;
    s.has_medals = 1;
    s.page_dark = 0.5f;
    for (i = 0; i < 3; i++) {
        s.page = pages[i];
        hint_draws = 0;
        rs64_bottom_build(&s, &f);
        checkf(hint_draws == 1 && hint_page == pages[i] && hint_medals == 1, "page %d", pages[i]);
        checkf(fabsf(hint_opacity - 0.5f) < 1e-4f, "page %d: they fade with it", pages[i]);
    }
    s.can_turn = 0;
    hint_draws = 0;
    rs64_bottom_build(&s, &f);
    check(hint_draws == 0, "no hints while the buttons do nothing");
    s.can_turn = 1;
    s.page_dark = 0.0f;
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_build(&s, &f);
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON);
    check(hint_draws == 1 && hint_page == RS64_PAGE_FLIGHT, "a page that was just turned off has the flight hints");
}

TEST(a_picture_from_before_off_and_on_shows_page_1) {
    Rs64BottomState s = full_state();
    Rs64GfxFrame plain, f;

    memset(&plain, 0, sizeof(plain));
    memset(&f, 0, sizeof(f));
    rs64_bottom_build(&s, &plain);
    set_mix(&s, 1.0f);
    page_2_draws = 0;
    drops_now = 1;
    rs64_bottom_build(&s, &f);
    check(page_2_draws == 0 && same_page_1(&plain, &f, 1.0f), "the frozen medal page does not come back");
    s.page_drops = 1;
    rs64_bottom_build(&s, &f);
    check(page_2_draws == 1, "a newer picture shows it");
    drops_now = 0;
}
