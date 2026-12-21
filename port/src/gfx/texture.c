#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "hd_pack.h"
#include "../perf.h"

#define MAX_SIDE 1024
#define TLUT_BASE 0x800

#define CACHE_SETS 128
#define CACHE_WAYS 4
#define CACHE_MAX_TEXELS (128 * 128)

typedef struct {
    u64 key;
    u32 *rgba;
    u32 texels;
    u32 used;
} DecodedTexture;

static DecodedTexture decoded[CACHE_SETS][CACHE_WAYS];
static u32 decoded_clock;
static u32 decode_count;

u32 rs64_gfx_texture_decode_count(void) {
    return decode_count;
}

static u64 mix64(u64 h) {
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

static u64 hash_bytes(u64 h, const void *p, size_t n) {
    const u8 *b = p;
    u64 lane[4] = {h, h ^ 0x9E3779B97F4A7C15ull, h ^ 0xBF58476D1CE4E5B9ull, h ^ 0x94D049BB133111EBull};
    size_t i = 0;
    int k;
    for (; i + 32 <= n; i += 32) {
        for (k = 0; k < 4; k++) {
            u64 w;
            memcpy(&w, b + i + k * 8, 8);
            lane[k] = (lane[k] ^ w) * 0x100000001B3ull;
            lane[k] ^= lane[k] >> 29;
        }
    }
    h = mix64(lane[0]) ^ mix64(lane[1] + 1) ^ mix64(lane[2] + 2) ^ mix64(lane[3] + 3) ^ n;
    for (; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001B3ull;
    }
    return mix64(h);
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

static u32 convert(u32 fmt, u32 bits, u32 v, u32 entry, const u8 *pal, u32 step, u32 tt) {
    u8 i;

    switch (fmt) {
        case G_IM_FMT_RGBA:
            if (bits == 16) {
                return from_rgba16(v);
            }
            break;
        case G_IM_FMT_CI:
            if ((tt == G_TT_RGBA16 || tt == G_TT_IA16) && pal != NULL) {
                return tlut(pal, step, entry, tt);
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

static u32 fetch(const Rs64GfxTile *t, const u8 *tmem, u32 x, u32 y, u32 tt) {
    u32 row = t->tmem * 8u + y * t->line * 8u;
    u32 bits = bits_of(t->siz);
    u32 swap = (y & 1) ? 4 : 0;
    u32 at;
    u32 v;

    if (bits == 32) {
        at = ((row + x * 2) ^ swap) & 0x7FF;
        return rgba(tmem[at], tmem[at + 1], tmem[0x800 + at], tmem[0x800 + at + 1]);
    }
    at = ((row + x * bits / 8) ^ swap) & 0xFFF;
    if (bits == 16) {
        v = ((u32)tmem[at] << 8) | tmem[(at + 1) & 0xFFF];
    } else if (bits == 8) {
        v = tmem[at];
    } else {
        v = (x & 1) ? tmem[at] & 15 : tmem[at] >> 4;
    }
    return convert(t->fmt, bits, v, bits == 4 ? t->palette * 16u + v : v, tmem + TLUT_BASE, 8, tt);
}

void rs64_gfx_decode_image(const Rs64GfxImage *img, u32 *out) {
    u32 bits = bits_of(img->siz);
    u32 x;
    u32 y;

    for (y = 0; y < img->height; y++) {
        const u8 *row = img->texels + y * img->line;
        u32 swap = (img->swap_odd_rows && (y & 1)) ? (bits == 32 ? 8 : 4) : 0;
        for (x = 0; x < img->width; x++) {
            u32 at = (x * bits / 8) ^ swap;
            u32 v;
            if (bits == 32) {
                out[y * img->width + x] = rgba(row[at], row[at + 1], row[at + 2], row[at + 3]);
                continue;
            }
            if (bits == 16) {
                v = ((u32)row[at] << 8) | row[at + 1];
            } else if (bits == 8) {
                v = row[at];
            } else {
                v = (x & 1) ? row[at] & 15 : row[at] >> 4;
            }
            out[y * img->width + x] = convert(img->fmt, bits, v, v, img->tlut, 2, img->tlut_type);
        }
    }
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

static int cached_texels(u64 key, u32 *out, u32 texels) {
    DecodedTexture *set = decoded[key % CACHE_SETS];
    int i;
    for (i = 0; i < CACHE_WAYS; i++) {
        if (set[i].rgba != NULL && set[i].key == key && set[i].texels == texels) {
            set[i].used = ++decoded_clock;
            memcpy(out, set[i].rgba, texels * sizeof(u32));
            return 1;
        }
    }
    return 0;
}

static void remember_texels(u64 key, const u32 *rgba, u32 texels) {
    DecodedTexture *set = decoded[key % CACHE_SETS];
    DecodedTexture *slot = &set[0];
    int i;
    if (texels > CACHE_MAX_TEXELS) {
        return;
    }
    for (i = 1; i < CACHE_WAYS; i++) {
        if (set[i].rgba == NULL || (slot->rgba != NULL && set[i].used < slot->used)) {
            slot = &set[i];
        }
    }
    if (slot->texels != texels) {
        u32 *p = realloc(slot->rgba, texels * sizeof(u32));
        if (p == NULL) {
            return;
        }
        slot->rgba = p;
        slot->texels = texels;
    }
    memcpy(slot->rgba, rgba, texels * sizeof(u32));
    slot->key = key;
    slot->used = ++decoded_clock;
}

static int hd_texture_for_tile(Rs64GfxFrame *f, const Rs64GfxTile *t, u32 w, u32 h) {
    u16 tag_w = 0;
    u16 tag_h = 0;
    const char *tag = rs64_gfx_tmem_tag_info(t->tmem, &tag_w, &tag_h);
    Rs64HdPackMeta meta;
    u8 wrap_flags[4];
    u16 logical_dims[2];
    u64 key;
    Rs64GfxTexture *tex;
    u32 i;

    if (tag == NULL || !rs64_hd_pack_lookup(tag, &meta) || !rs64_hd_pack_format_supported(meta.vk_format)) {
        return -1;
    }
    wrap_flags[0] = (t->cms & G_TX_CLAMP) || t->masks == 0;
    wrap_flags[1] = (t->cmt & G_TX_CLAMP) || t->maskt == 0;
    wrap_flags[2] = (t->cms & G_TX_MIRROR) != 0;
    wrap_flags[3] = (t->cmt & G_TX_MIRROR) != 0;
    logical_dims[0] = tag_w != 0 ? tag_w : (meta.n64_width != 0 ? meta.n64_width : (u16)w);
    logical_dims[1] = tag_h != 0 ? tag_h : (meta.n64_height != 0 ? meta.n64_height : (u16)h);
    key = 0x9E3779B97F4A7C15ull;
    key = hash_bytes(key, tag, strlen(tag) + 1u);
    key = hash_bytes(key, wrap_flags, sizeof(wrap_flags));
    key = hash_bytes(key, logical_dims, sizeof(logical_dims));
    for (i = 0; i < f->texture_count; i++) {
        if (f->textures[i].key == key) {
            return (int)i;
        }
    }
    tex = add_texture(f);
    memset(tex, 0, sizeof(*tex));
    tex->key = key;
    tex->width = meta.gpu_width;
    tex->height = meta.gpu_height;
    tex->n64_width = logical_dims[0];
    tex->n64_height = logical_dims[1];
    tex->clamp_s = wrap_flags[0];
    tex->clamp_t = wrap_flags[1];
    tex->mirror_s = wrap_flags[2];
    tex->mirror_t = wrap_flags[3];
    snprintf(tex->hd_key, sizeof(tex->hd_key), "%s", tag);
    return (int)(tex - f->textures);
}

static int texture_for_tile(Rs64GfxFrame *f, int tile) {
    const Rs64GfxTile *t = rs64_gfx_tile(tile);
    const u8 *tmem = rs64_gfx_tmem();
    u32 tt = rs64_gfx_debug_state()->draw.othermode_h & (3u << G_MDSFT_TEXTLUT);
    u32 w = side(t->uls, t->lrs);
    u32 h = side(t->ult, t->lrt);
    u64 key = 0xCBF29CE484222325ull;
    Rs64GfxTexture *tex;
    u32 x;
    u32 y;
    u32 i;

    if (rs64_hd_pack_is_open()) {
        int hd = hd_texture_for_tile(f, t, w, h);
        if (hd >= 0) {
            return hd;
        }
    }
    key = hash_bytes(key, t, sizeof(*t));
    key = hash_bytes(key, &tt, sizeof(tt));
    key = hash_bytes(key, tmem, 4096);
    rs64_perf_count(RS64_PERF_TMEM_HASHES, 1);
    for (i = 0; i < f->texture_count; i++) {
        if (f->textures[i].key == key) {
            return (int)i;
        }
    }
    tex = add_texture(f);
    memset(tex, 0, sizeof(*tex));
    tex->key = key;
    tex->width = (u16)w;
    tex->height = (u16)h;
    tex->n64_width = (u16)w;
    tex->n64_height = (u16)h;
    tex->clamp_s = (t->cms & G_TX_CLAMP) || t->masks == 0;
    tex->clamp_t = (t->cmt & G_TX_CLAMP) || t->maskt == 0;
    tex->mirror_s = (t->cms & G_TX_MIRROR) != 0;
    tex->mirror_t = (t->cmt & G_TX_MIRROR) != 0;
    tex->nearest = 0;
    tex->rgba = malloc(w * h * sizeof(u32));
    if (tex->rgba == NULL) {
        fprintf(stderr, "rs64: out of memory for a %ux%u texture\n", (unsigned)w, (unsigned)h);
        abort();
    }
    if (!cached_texels(key, tex->rgba, w * h)) {
        decode_count++;
        rs64_perf_count(RS64_PERF_TEX_DECODES, 1);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                tex->rgba[y * w + x] = fetch(t, tmem, x, y, tt);
            }
        }
        remember_texels(key, tex->rgba, w * h);
    }
    return (int)(tex - f->textures);
}

int rs64_gfx_texture_for_tile(Rs64GfxFrame *f, int tile) {
    int r;

    rs64_perf_begin(RS64_PERF_TEXTURE);
    r = texture_for_tile(f, tile);
    rs64_perf_end(RS64_PERF_TEXTURE);
    return r;
}

void rs64_gfx_bind_textures(Rs64GfxFrame *f, Rs64GfxState *s) {
    static u32 last_epoch;
    static u32 last_mode;
    static u8 last_tile, last_on;
    u32 mode = s->draw.othermode_h & ((3u << G_MDSFT_TEXTLUT) | (3u << G_MDSFT_CYCLETYPE));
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
    n = !s->texture_on ? 0 : (mode & (3u << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE ? 2 : 1;
    s->draw.texture_count = n;
    for (i = 0; i < 2; i++) {
        int tile = (s->texture_tile + i) & 7;
        s->draw.texture[i] = i < n ? rs64_gfx_texture_for_tile(f, tile) : -1;
        s->draw.tile[i] = i < n ? *rs64_gfx_tile(tile) : (Rs64GfxTile){0};
    }
}
