#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "hd_pack.h"
#include "../hash.h"
#include "../perf.h"
#include "../water.h"

#define MAX_SIDE 1024
#define TMEM_SIZE 4096
#define TMEM_HALF 2048
#define TLUT_BASE 0x800
#define KEEP_FRAMES 8
#define BUDGET_BYTES (64u << 20)
#define HD_NEW_PER_FRAME 4
#define WATER_NUMBERS 0x4000

typedef struct {
    u64 key;
    u32 *rgba;
    u32 bytes;
    u32 seen;
    u32 index;
} Entry;

typedef struct {
    int valid;
    Rs64GfxTile tile;
    u32 tt;
    u32 gen;
    u64 key;
} Memo;

typedef struct {
    u32 start, len;
} Span;

static Entry *entries;
static u32 entry_cap;
static u32 entry_count;
static u32 entry_bytes;
static u32 frame_clock = 1;
static u32 decode_count;
static Memo memo[8];
static u32 hd_level;
static u64 water_seen[WATER_NUMBERS];
static u32 water_level;

u32 rs64_gfx_texture_decode_count(void) {
    return decode_count;
}

static u32 side(u16 lo, u16 hi) {
    u32 n = hi >= lo ? (u32)(hi >> 2) - (lo >> 2) + 1 : 1;
    return n > MAX_SIDE ? MAX_SIDE : n;
}

static u32 rgba(u8 r, u8 g, u8 b, u8 a) {
    u32 v;
    u8 *p = (u8 *)&v;
    p[0] = r;
    p[1] = g;
    p[2] = b;
    p[3] = a;
    return v;
}

static u8 five(u32 v) {
    return (u8)((v << 3) | (v >> 2));
}

static u32 from_rgba16(u32 v) {
    return rgba(five((v >> 11) & 31), five((v >> 6) & 31), five((v >> 1) & 31), (v & 1) ? 255 : 0);
}

static u32 from_ia16(u32 v) {
    u8 i = (u8)(v >> 8);
    return rgba(i, i, i, (u8)v);
}

static u32 tlut(const u8 *pal, u32 step, u32 entry, u32 type) {
    const u8 *at = pal + entry * step;
    u32 v = ((u32)at[0] << 8) | at[1];
    return type == G_TT_IA16 ? from_ia16(v) : from_rgba16(v);
}

static u32 bits_of(u32 siz) {
    return siz == G_IM_SIZ_4b ? 4 : siz == G_IM_SIZ_8b ? 8 : siz == G_IM_SIZ_16b ? 16 : 32;
}

static u32 convert(u32 fmt, u32 bits, u32 v, const u8 *pal, u32 step, u32 tt) {
    u8 i;

    switch (fmt) {
        case G_IM_FMT_RGBA:
            if (bits == 16) {
                return from_rgba16(v);
            }
            break;
        case G_IM_FMT_CI:
            if ((tt == G_TT_RGBA16 || tt == G_TT_IA16) && pal != NULL) {
                return tlut(pal, step, v, tt);
            }
            break;
        case G_IM_FMT_IA:
            if (bits == 16) {
                return from_ia16(v);
            }
            if (bits == 8) {
                return rgba((u8)((v >> 4) * 17), (u8)((v >> 4) * 17), (u8)((v >> 4) * 17), (u8)((v & 15) * 17));
            }
            i = (u8)(((v >> 1) << 5) | ((v >> 1) << 2) | ((v >> 1) >> 1));
            return rgba(i, i, i, (v & 1) ? 255 : 0);
        default:
            break;
    }
    i = bits == 4 ? (u8)(v * 17) : bits == 8 ? (u8)v : (u8)(v >> 8);
    return rgba(i, i, i, i);
}

static void decode(const Rs64GfxImage *img, u32 base, u32 wrap, u32 step, int split, u32 *out) {
    const u8 *p = img->texels;
    u32 bits = bits_of(img->siz);
    u32 mask = wrap != 0 ? wrap - 1 : ~0u;
    u32 half = wrap / 2;
    u32 odd = !img->swap_odd_rows ? 0 : bits == 32 && !split ? 8 : 4;
    u32 x;
    u32 y;

    for (y = 0; y < img->height; y++) {
        u32 row = base + y * img->line;
        u32 swap = (y & 1) ? odd : 0;
        u32 *o = out + y * img->width;
        for (x = 0; x < img->width; x++) {
            u32 at;
            u32 v;
            if (bits == 32) {
                if (split) {
                    at = (row + ((x * 2) ^ swap)) & (half - 1);
                    o[x] = rgba(p[at], p[at + 1], p[half + at], p[half + at + 1]);
                } else {
                    at = (row + ((x * 4) ^ swap)) & mask;
                    o[x] = rgba(p[at], p[at + 1], p[at + 2], p[at + 3]);
                }
                continue;
            }
            at = (row + ((x * bits / 8) ^ swap)) & mask;
            if (bits == 16) {
                v = ((u32)p[at] << 8) | p[(at + 1) & mask];
            } else if (bits == 8) {
                v = p[at];
            } else {
                v = (x & 1) ? p[at] & 15 : p[at] >> 4;
            }
            o[x] = convert(img->fmt, bits, v, img->tlut, step, img->tlut_type);
        }
    }
}

void rs64_gfx_decode_image(const Rs64GfxImage *img, u32 *out) {
    decode(img, 0, 0, 2, 0, out);
}

static Rs64GfxTexture *add_texture(Rs64GfxFrame *f) {
    if (f->texture_count == f->texture_cap) {
        u32 cap = f->texture_cap ? f->texture_cap * 2 : 64;
        Rs64GfxTexture *p = realloc(f->textures, cap * sizeof(*p));
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for textures\n");
            abort();
        }
        f->textures = p;
        f->texture_cap = cap;
    }
    return &f->textures[f->texture_count++];
}

static Entry *find(u64 key) {
    u32 mask = entry_cap - 1;
    u32 at;

    if (entry_cap == 0) {
        return NULL;
    }
    for (at = (u32)key & mask; entries[at].rgba != NULL; at = (at + 1) & mask) {
        if (entries[at].key == key) {
            return &entries[at];
        }
    }
    return NULL;
}

static void place(Entry *table, u32 cap, const Entry *e) {
    u32 at = (u32)e->key & (cap - 1);
    while (table[at].rgba != NULL) {
        at = (at + 1) & (cap - 1);
    }
    table[at] = *e;
}

static void rebuild(u32 cap, u32 oldest) {
    Entry *table = calloc(cap, sizeof(*table));
    u32 i;

    if (table == NULL) {
        fprintf(stderr, "rs64: out of memory for the texture cache\n");
        abort();
    }
    entry_count = 0;
    entry_bytes = 0;
    for (i = 0; i < entry_cap; i++) {
        Entry *e = &entries[i];
        if (e->rgba == NULL) {
            continue;
        }
        if ((s32)(e->seen - oldest) < 0) {
            free(e->rgba);
            continue;
        }
        place(table, cap, e);
        entry_count++;
        entry_bytes += e->bytes;
    }
    free(entries);
    entries = table;
    entry_cap = cap;
}

static void make_room(u32 bytes) {
    u32 age = 4096;

    while (entry_bytes + bytes > BUDGET_BYTES && age > KEEP_FRAMES) {
        age /= 2;
        rebuild(entry_cap, frame_clock - age);
    }
    if ((entry_count + 1) * 2 > entry_cap) {
        rebuild(entry_cap ? entry_cap * 2 : 1024, frame_clock - 0x7FFFFFFFu);
    }
}

static Entry *insert(u64 key, u32 texels) {
    Entry e;
    u32 bytes = texels * sizeof(u32);

    make_room(bytes);
    memset(&e, 0, sizeof(e));
    e.key = key;
    e.bytes = bytes;
    e.rgba = malloc(bytes);
    if (e.rgba == NULL) {
        fprintf(stderr, "rs64: out of memory for a texture of %u texels\n", (unsigned)texels);
        abort();
    }
    place(entries, entry_cap, &e);
    entry_count++;
    entry_bytes += bytes;
    return find(key);
}

static int hd_turn(Rs64GfxFrame *f, u64 key) {
    if (!f->hd_begun) {
        f->hd_begun = 1;
        f->hd_all = rs64_hd_pack_trim_drawn() || hd_level != rs64_gfx_texture_tag_clears();
        hd_level = rs64_gfx_texture_tag_clears();
    }
    if (rs64_hd_pack_is_drawn(key)) {
        return 1;
    }
    if (f->hd_new >= HD_NEW_PER_FRAME && !f->hd_all) {
        return 0;
    }
    rs64_hd_pack_mark_drawn(key);
    f->hd_new++;
    return 1;
}

static u16 side_to_cut(const Rs64HdPackMeta *m, u16 width) {
    u32 unit = m->vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK ? 4 : 1;
    u32 middle = (u32)m->gpu_width * width;
    u32 sides;

    if (m->n64_width <= width || middle % m->n64_width != 0) {
        return 0;
    }
    sides = m->gpu_width - middle / m->n64_width;
    return sides % (2 * unit) == 0 ? (u16)(sides / 2) : 0;
}

static u8 strength_of(const char *key) {
    return strncmp(key, "data/ov/ov_target/", 18) == 0 || strncmp(key, "data/ov/ov_track/", 17) == 0 ? RS64_CROSSHAIR_STRENGTH
                                                                                              : 0;
}

static int hd_texture(Rs64GfxFrame *f, u32 id, const Rs64HdPackMeta *meta, const u8 wrap_flags[4],
                      const u16 logical_dims[2], u16 crop_x, u8 alpha_is_red) {
    u64 key = rs64_hash_combine(0x9E3779B97F4A7C15ull, ((u64)rs64_hd_pack_generation() << 32) | id);
    Rs64GfxTexture *tex;
    u32 i;

    key = rs64_hash_bytes(key, wrap_flags, 4 * sizeof(wrap_flags[0]));
    key = rs64_hash_bytes(key, logical_dims, 2 * sizeof(logical_dims[0]));
    if (alpha_is_red) {
        key = rs64_hash_combine(key, alpha_is_red);
    }
    for (i = 0; i < f->texture_count; i++) {
        if (f->textures[i].key == key) {
            return (int)i;
        }
    }
    if (!hd_turn(f, key)) {
        return -1;
    }
    tex = add_texture(f);
    memset(tex, 0, sizeof(*tex));
    tex->key = key;
    tex->width = meta->gpu_width - 2 * crop_x;
    tex->crop_x = crop_x;
    tex->alpha_is_red = alpha_is_red;
    tex->strength = strength_of(meta->key);
    tex->height = meta->gpu_height;
    tex->n64_width = logical_dims[0];
    tex->n64_height = logical_dims[1];
    tex->clamp_s = wrap_flags[0];
    tex->clamp_t = wrap_flags[1];
    tex->mirror_s = wrap_flags[2];
    tex->mirror_t = wrap_flags[3];
    snprintf(tex->hd_key, sizeof(tex->hd_key), "%s", meta->key);
    return (int)(tex - f->textures);
}

static int hd_texture_for_tile(Rs64GfxFrame *f, const Rs64GfxTile *t, u32 w, u32 h) {
    u16 tag_w = 0;
    u16 tag_h = 0;
    u32 id = rs64_gfx_tmem_tag_id(t->tmem, &tag_w, &tag_h);
    const Rs64GfxPicturePart *part;
    Rs64HdPackMeta meta;
    u8 wrap_flags[4];
    u16 logical_dims[2];
    u16 crop_x = 0;

    if (id == 0 || !rs64_hd_pack_meta(id, &meta) || !rs64_hd_pack_format_supported(meta.vk_format)) {
        return -1;
    }
    wrap_flags[0] = (t->cms & G_TX_CLAMP) || t->masks == 0;
    wrap_flags[1] = (t->cmt & G_TX_CLAMP) || t->maskt == 0;
    wrap_flags[2] = (t->cms & G_TX_MIRROR) != 0;
    wrap_flags[3] = (t->cmt & G_TX_MIRROR) != 0;
    logical_dims[0] = tag_w != 0 ? tag_w : (meta.n64_width != 0 ? meta.n64_width : (u16)w);
    logical_dims[1] = tag_h != 0 ? tag_h : (meta.n64_height != 0 ? meta.n64_height : (u16)h);
    part = rs64_gfx_tmem_tag_part(t->tmem, NULL);
    if (rs64_hd_pack_wide_art_only() && (part == NULL || !f->wide_art || meta.n64_width <= part->width)) {
        return -1;
    }
    if (part != NULL) {
        if (meta.n64_width < part->width || meta.n64_height != part->height) {
            return -1;
        }
        wrap_flags[0] = wrap_flags[1] = 1;
        wrap_flags[2] = wrap_flags[3] = 0;
        crop_x = f->original_art ? side_to_cut(&meta, part->width) : 0;
        logical_dims[0] = crop_x != 0 ? part->width : meta.n64_width;
        logical_dims[1] = meta.n64_height;
    }
    return hd_texture(f, id, &meta, wrap_flags, logical_dims, crop_x,
                      t->fmt == G_IM_FMT_I && strncmp(meta.key, "data/ov/", 8) == 0);
}

static int spans_of(const Rs64GfxTile *t, u32 tt, u32 w, u32 h, Span *s) {
    u32 bits = bits_of(t->siz);
    u32 start = t->tmem * 8u;
    u32 rows = (h - 1) * t->line * 8u;
    int n = 0;

    if (bits == 32) {
        u32 len = rows + w * 2;
        u32 low = start & (TMEM_HALF - 1);
        if (low + len > TMEM_HALF) {
            low = 0;
            len = TMEM_HALF;
        }
        s[n].start = low;
        s[n++].len = len;
        s[n].start = TMEM_HALF + low;
        s[n++].len = len;
    } else {
        s[n].start = start & (TMEM_SIZE - 1);
        s[n++].len = rows + (w * bits + 7) / 8;
    }
    if (t->fmt == G_IM_FMT_CI && (tt == G_TT_RGBA16 || tt == G_TT_IA16)) {
        s[n].start = bits == 4 ? TLUT_BASE + t->palette * 128u : TLUT_BASE;
        s[n++].len = bits == 4 ? 128 : TMEM_HALF;
    }
    return n;
}

static u64 tile_key(int tile, const Rs64GfxTile *t, u32 tt, u32 w, u32 h) {
    Memo *m = &memo[tile & 7];
    u32 gen = rs64_gfx_tmem_load_gen();
    Span s[3];
    int n = spans_of(t, tt, w, h, s);
    u64 key;
    int i;

    if (m->valid && m->tt == tt && memcmp(&m->tile, t, sizeof(*t)) == 0) {
        u32 newest = 0;
        for (i = 0; i < n && m->gen != gen; i++) {
            u32 g = rs64_gfx_tmem_span_gen(s[i].start, s[i].len);
            newest = g > newest ? g : newest;
        }
        if (m->gen == gen || newest <= m->gen) {
            m->gen = gen;
            return m->key;
        }
    }
    key = rs64_hash_bytes(0xCBF29CE484222325ull, t, sizeof(*t));
    key = rs64_hash_combine(key, tt);
    for (i = 0; i < n; i++) {
        key = rs64_gfx_tmem_span_key(key, s[i].start, s[i].len);
    }
    m->valid = 1;
    m->tile = *t;
    m->tt = tt;
    m->gen = gen;
    m->key = key;
    return key;
}

static int entry_texture(Rs64GfxFrame *f, Entry *e, const Rs64GfxTexture *shape) {
    Rs64GfxTexture *tex;

    if (e->index < f->texture_count && f->textures[e->index].key == e->key && f->textures[e->index].rgba == e->rgba) {
        return (int)e->index;
    }
    e->seen = frame_clock;
    tex = add_texture(f);
    *tex = *shape;
    tex->key = e->key;
    tex->rgba = e->rgba;
    e->index = (u32)(tex - f->textures);
    return (int)e->index;
}

static int texture_for_tile(Rs64GfxFrame *f, int tile) {
    const Rs64GfxTile *t = rs64_gfx_tile(tile);
    u32 tt = rs64_gfx_debug_state()->draw.othermode_h & (3u << G_MDSFT_TEXTLUT);
    u32 w = side(t->uls, t->lrs);
    u32 h = side(t->ult, t->lrt);
    Rs64GfxTexture tex;
    Entry *e;
    u64 key;

    if (rs64_hd_pack_is_open()) {
        int hd = hd_texture_for_tile(f, t, w, h);
        if (hd >= 0) {
            return hd;
        }
    }
    key = tile_key(tile, t, tt, w, h);
    e = find(key);
    if (f->texture_count == 0) {
        frame_clock++;
    }
    if (e == NULL) {
        Rs64GfxImage img;
        u32 bits = bits_of(t->siz);
        e = insert(key, w * h);
        img.fmt = t->fmt;
        img.siz = t->siz;
        img.width = (u16)w;
        img.height = (u16)h;
        img.line = t->line * 8u;
        img.texels = rs64_gfx_tmem();
        img.tlut = img.texels + TLUT_BASE + (bits == 4 ? t->palette * 128u : 0);
        img.tlut_type = tt;
        img.swap_odd_rows = 1;
        decode(&img, t->tmem * 8u, TMEM_SIZE, 8, 1, e->rgba);
        decode_count++;
        rs64_perf_count(RS64_PERF_TEX_DECODES, 1);
    }
    memset(&tex, 0, sizeof(tex));
    tex.width = (u16)w;
    tex.height = (u16)h;
    tex.n64_width = (u16)w;
    tex.n64_height = (u16)h;
    tex.clamp_s = (t->cms & G_TX_CLAMP) || t->masks == 0;
    tex.clamp_t = (t->cmt & G_TX_CLAMP) || t->maskt == 0;
    tex.mirror_s = (t->cms & G_TX_MIRROR) != 0;
    tex.mirror_t = (t->cmt & G_TX_MIRROR) != 0;
    return entry_texture(f, e, &tex);
}

int rs64_gfx_texture_for_tile(Rs64GfxFrame *f, int tile) {
    int r;

    rs64_perf_begin(RS64_PERF_TEXTURE);
    r = texture_for_tile(f, tile);
    rs64_perf_end(RS64_PERF_TEXTURE);
    return r;
}

int rs64_gfx_picture_view(const Rs64GfxFrame *f, int tile, int texture, Rs64GfxPictureView *out) {
    const Rs64GfxPicturePart *part;
    const Rs64GfxTexture *t;
    u16 tile_width = 0;

    if (texture < 0 || (u32)texture >= f->texture_count || f->textures[texture].hd_key[0] == '\0') {
        return 0;
    }
    part = rs64_gfx_tmem_tag_part(rs64_gfx_tile(tile)->tmem, &tile_width);
    if (part == NULL || part->strip) {
        return 0;
    }
    t = &f->textures[texture];
    out->side = f->original_art ? 0.0f : (t->n64_width - part->width) / 2.0f;
    out->tile_width = tile_width;
    out->first = part->x == 0;
    out->last = part->x + tile_width >= part->width;
    return 1;
}

static float whole_tile(u16 texels) {
    return texels > 1 ? texels / (texels - 1.0f) : 1.0f;
}

void rs64_gfx_bind_unit(Rs64GfxFrame *f, Rs64GfxDraw *d, int unit, int tile) {
    const Rs64GfxPicturePart *part;
    const Rs64GfxTexture *t;
    u16 width = 0;
    u16 height = 0;

    d->texture[unit] = tile >= 0 ? rs64_gfx_texture_for_tile(f, tile) : -1;
    d->tile[unit] = tile >= 0 ? *rs64_gfx_tile(tile) : (Rs64GfxTile){0};
    d->picture_s[unit] = d->picture_t[unit] = 0.0f;
    d->picture_fit_s[unit] = d->picture_fit_t[unit] = 0.0f;
    if (unit == 0) {
        d->picture_side = 0.0f;
    }
    if (d->texture[unit] < 0) {
        return;
    }
    part = rs64_gfx_tmem_tag_part(d->tile[unit].tmem, NULL);
    if (f->textures[d->texture[unit]].hd_key[0] == '\0') {
        if (part != NULL && !part->strip && rs64_widescreen_wide_scale() > 1.0f) {
            rs64_gfx_tmem_tag_info(d->tile[unit].tmem, &width, &height);
            d->picture_fit_s[unit] = whole_tile(width);
            d->picture_fit_t[unit] = whole_tile(height);
        }
        return;
    }
    if (part != NULL) {
        t = &f->textures[d->texture[unit]];
        d->picture_s[unit] = part->x + (t->n64_width - part->width) / 2.0f;
        d->picture_t[unit] = part->y;
        if (part->strip) {
            return;
        }
        rs64_gfx_tmem_tag_info(d->tile[unit].tmem, &width, &height);
        if (unit == 0 && !f->original_art) {
            d->picture_side = (t->n64_width - part->width) / 2.0f;
        }
        d->picture_fit_s[unit] = whole_tile(width);
        d->picture_fit_t[unit] = whole_tile(height);
    }
}

static int water_picture(Rs64GfxFrame *f, int like, int number) {
    Rs64GfxTexture t = f->textures[like];
    Entry *e;

    if (t.hd_key[0] != '\0') {
        const u8 wrap_flags[4] = {t.clamp_s, t.clamp_t, t.mirror_s, t.mirror_t};
        const u16 logical_dims[2] = {t.n64_width, t.n64_height};
        Rs64HdPackMeta meta;
        char name[32];
        u32 id;

        snprintf(name, sizeof(name), "data/level/tex/%04d", number);
        id = rs64_hd_pack_find(name);
        if (id == 0 || !rs64_hd_pack_meta(id, &meta) || !rs64_hd_pack_format_supported(meta.vk_format)) {
            return -1;
        }
        return hd_texture(f, id, &meta, wrap_flags, logical_dims, 0, 0);
    }
    e = water_seen[number] != 0 ? find(water_seen[number]) : NULL;
    if (e == NULL || e->bytes != t.width * t.height * sizeof(u32)) {
        return -1;
    }
    return entry_texture(f, e, &t);
}

static int water_number(const Rs64GfxState *s) {
    const Rs64WaterView *v = rs64_water_view(s->water);
    const Rs64GfxDraw *d = &s->draw;
    const char *name = v != NULL && d->texture_count > 0 && d->texture[0] >= 0 ? rs64_gfx_tmem_tag(d->tile[0].tmem) : NULL;
    int number;
    int from;
    int to;
    float mix;

    if (name == NULL || sscanf(name, "data/level/tex/%d", &number) != 1 || number < 0 || number >= WATER_NUMBERS ||
        !rs64_water_fade(v, number, &from, &to, &mix)) {
        return -1;
    }
    return number;
}

int rs64_gfx_over_water(const Rs64GfxState *s) {
    return water_number(s) >= 0;
}

int rs64_gfx_bind_water(Rs64GfxFrame *f, Rs64GfxState *s) {
    const Rs64WaterView *v = rs64_water_view(s->water);
    Rs64GfxDraw *d = &s->draw;
    int number = water_number(s);
    int from;
    int to;
    float mix;

    if (number < 0 || v->mode == RS64_WATER_N64 || !rs64_water_fade(v, number, &from, &to, &mix)) {
        return 0;
    }
    if (water_level != rs64_gfx_texture_tag_clears()) {
        memset(water_seen, 0, sizeof(water_seen));
        water_level = rs64_gfx_texture_tag_clears();
    }
    if (f->textures[d->texture[0]].rgba != NULL) {
        water_seen[number] = f->textures[d->texture[0]].key;
    }
    from = water_picture(f, d->texture[0], from);
    to = water_picture(f, d->texture[0], to);
    if (from < 0 || to < 0) {
        from = to = d->texture[0];
        mix = 0.0f;
    }
    d->texture[0] = from;
    d->texture[1] = to;
    d->texture_count = 2;
    d->tile[1] = d->tile[0];
    d->picture_s[1] = d->picture_s[0];
    d->picture_t[1] = d->picture_t[0];
    d->picture_fit_s[1] = d->picture_fit_s[0];
    d->picture_fit_t[1] = d->picture_fit_t[0];
    d->water = (u8)v->mode;
    d->water_mix = mix;
    return 1;
}

void rs64_gfx_bind_textures(Rs64GfxFrame *f, Rs64GfxState *s) {
    static u32 last_epoch;
    static u32 last_mode;
    static u8 last_tile, last_on;
    u32 mode = s->draw.othermode_h & ((3u << G_MDSFT_TEXTLUT) | (3u << G_MDSFT_CYCLETYPE));
    const char *name;
    int n;
    int i;

    if (last_epoch == rs64_gfx_texture_epoch() && last_mode == mode && last_tile == s->texture_tile &&
        last_on == s->texture_on) {
        return;
    }
    last_epoch = rs64_gfx_texture_epoch();
    last_mode = mode;
    last_tile = s->texture_tile;
    last_on = s->texture_on;
    s->draw_clean = 0;
    n = !s->texture_on ? 0 : (mode & (3u << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE ? 2 : 1;
    s->draw.texture_count = n;
    for (i = 0; i < 2; i++) {
        rs64_gfx_bind_unit(f, &s->draw, i, i < n ? (s->texture_tile + i) & 7 : -1);
    }
    name = n > 0 ? rs64_gfx_tmem_tag(s->draw.tile[0].tmem) : NULL;
    s->draw.light = name != NULL && strstr(name, "_glw_") != NULL;
}
