#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "hd_pack.h"
#include "../hash.h"
#include "../perf.h"

#define TMEM_SIZE 4096
#define TMEM_HALF 2048
#define TMEM_WORDS 512
#define GUARD 64
#define GUARD_BYTE 0x5A

#define OP_SETTIMG 0xFD
#define OP_SETTILE 0xF5
#define OP_SETTILESIZE 0xF2
#define OP_LOADBLOCK 0xF3
#define OP_LOADTILE 0xF4
#define OP_LOADTLUT 0xF0

static struct {
    u8 bytes[TMEM_SIZE];
    u8 guard[GUARD];
} tmem = {{0}, {[0 ... GUARD - 1] = GUARD_BYTE}};
static Rs64GfxTile tiles[8];
static u32 timg_addr;
static u8 timg_fmt, timg_siz;
static u16 timg_width;
static u32 epoch = 1;

#define RANGE_BYTES 64
#define RANGES (TMEM_SIZE / RANGE_BYTES)
#define SHADOW_SLOTS 8192u
#define SHADOW_LIMIT 4096u
#define SHADOW_AGE 8192u

typedef struct {
    u64 key;
    u16 first;
} WordId;

typedef struct {
    u64 params;
    u8 *copy;
    u32 size;
    u32 used;
    u64 content;
} Shadow;

static WordId word_ids[TMEM_WORDS];
static u8 written[TMEM_WORDS];
static u32 written_lo = TMEM_WORDS;
static u32 written_hi;
static u32 range_gen[RANGES];
static u32 load_gen;
static Shadow *shadows;
static u32 shadow_count;
static u32 load_clock;
static struct {
    u64 params;
    Shadow *shadow;
    u32 at;
    int same;
    u8 *buf;
    u32 cap;
} source;

#define TAG_SLOTS 4096u
#define TAG_TOMBSTONE 0xFFFFFFFFu

typedef struct {
    u32 addr;
    u16 width;
    u16 height;
    u32 hd_id;
    u32 hd_gen;
    Rs64GfxPicturePart part;
    char key[128];
} AddrTag;

typedef struct {
    u16 width;
    u16 height;
    u32 hd_id;
    u32 hd_gen;
    Rs64GfxPicturePart part;
    char key[128];
} TmemTag;

static pthread_mutex_t addr_tag_lock = PTHREAD_MUTEX_INITIALIZER;
static AddrTag addr_tags[TAG_SLOTS];
static u32 addr_tag_live;
static u32 addr_tag_clears;
static u32 addr_tag_used;
static TmemTag tmem_tags[TMEM_WORDS];
static u8 maybe_tagged[TMEM_WORDS];
static u32 tag_clears;
static u32 byte_writes;
static char pending_asset_key[128];
static Rs64GfxPicturePart pending_part;
static int tags_on;

void rs64_gfx_texture_tags_enable(int on) {
    tags_on = on != 0;
}

static void resolve_hd_id(u32 *id, u32 *gen, const char *key) {
    *gen = rs64_hd_pack_generation();
    *id = *gen != 0 ? rs64_hd_pack_find(key) : 0;
}

static void name_addr_tag(AddrTag *t, const char *key, u16 width, u16 height, Rs64GfxPicturePart part) {
    t->width = width;
    t->height = height;
    t->part = part;
    snprintf(t->key, sizeof(t->key), "%s", key);
    resolve_hd_id(&t->hd_id, &t->hd_gen, t->key);
}

static int is_safe_name_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
}

static void rebuild_addr_tags(const AddrTag *live, u32 count) {
    u32 i;
    memset(addr_tags, 0, sizeof(addr_tags));
    addr_tag_live = 0;
    addr_tag_used = 0;
    for (i = 0; i < count; i++) {
        u32 mask = TAG_SLOTS - 1u;
        u32 slot = rs64_hash_u32(live[i].addr) & mask;
        while (addr_tags[slot].addr != 0) {
            slot = (slot + 1u) & mask;
        }
        addr_tags[slot] = live[i];
        addr_tag_live++;
        addr_tag_used++;
    }
}

static void sweep_addr_tag_tombstones(void) {
    AddrTag *live = malloc((addr_tag_live > 0 ? addr_tag_live : 1u) * sizeof(*live));
    u32 n = 0;
    u32 i;
    if (live == NULL) {
        return;
    }
    for (i = 0; i < TAG_SLOTS; i++) {
        if (addr_tags[i].addr != 0 && addr_tags[i].addr != TAG_TOMBSTONE && n < addr_tag_live) {
            live[n++] = addr_tags[i];
        }
    }
    rebuild_addr_tags(live, n);
    free(live);
}

static void untag_texture_addr(u32 rdram_addr) {
    u32 mask = TAG_SLOTS - 1u;
    u32 slot;
    u32 probes;
    if (rdram_addr == 0 || rdram_addr == TAG_TOMBSTONE) {
        return;
    }
    slot = rs64_hash_u32(rdram_addr) & mask;
    for (probes = 0; probes < TAG_SLOTS; probes++) {
        u32 cur = addr_tags[slot].addr;
        if (cur == 0) {
            return;
        }
        if (cur == rdram_addr) {
            addr_tags[slot].addr = TAG_TOMBSTONE;
            addr_tags[slot].width = 0;
            addr_tags[slot].height = 0;
            addr_tags[slot].key[0] = '\0';
            if (addr_tag_live > 0) {
                addr_tag_live--;
            }
            return;
        }
        slot = (slot + 1u) & mask;
    }
}

void rs64_gfx_clear_texture_tags(void) {
    pthread_mutex_lock(&addr_tag_lock);
    memset(addr_tags, 0, sizeof(addr_tags));
    addr_tag_live = 0;
    addr_tag_used = 0;
    pthread_mutex_unlock(&addr_tag_lock);
    memset(tmem_tags, 0, sizeof(tmem_tags));
    pending_asset_key[0] = '\0';
    __atomic_fetch_add(&addr_tag_clears, 1, __ATOMIC_RELEASE);
}

u32 rs64_gfx_texture_tag_clears(void) {
    return __atomic_load_n(&addr_tag_clears, __ATOMIC_ACQUIRE);
}

static void free_arena_tags(u32 freed_addr, u32 freed_size, u32 arena_end) {
    AddrTag *live;
    u32 n = 0;
    u32 i;
    u32 freed_end;

    if (freed_addr == 0 || freed_size == 0 || addr_tag_live == 0) {
        return;
    }
    freed_end = freed_addr + freed_size;
    live = malloc(addr_tag_live * sizeof(*live));
    if (live == NULL) {
        untag_texture_addr(freed_addr);
        return;
    }
    for (i = 0; i < TAG_SLOTS; i++) {
        u32 a = addr_tags[i].addr;
        if (a == 0 || a == TAG_TOMBSTONE) {
            continue;
        }
        if (a >= freed_addr && a < freed_end) {
            continue;
        }
        if (a >= freed_end && (arena_end == 0 || a < arena_end)) {
            addr_tags[i].addr = a - freed_size;
        }
        if (n < addr_tag_live) {
            live[n++] = addr_tags[i];
        }
    }
    rebuild_addr_tags(live, n);
    free(live);
}

void rs64_gfx_on_texture_arena_free(u32 freed_addr, u32 freed_size, u32 arena_end) {
    if (!tags_on) {
        return;
    }
    pthread_mutex_lock(&addr_tag_lock);
    free_arena_tags(freed_addr, freed_size, arena_end);
    pthread_mutex_unlock(&addr_tag_lock);
}

void rs64_gfx_set_pending_asset_key(const char *asset_key) {
    if (!tags_on) {
        return;
    }
    pending_part = (Rs64GfxPicturePart){0};
    if (asset_key != NULL) {
        snprintf(pending_asset_key, sizeof(pending_asset_key), "%s", asset_key);
    } else {
        pending_asset_key[0] = '\0';
    }
}

void rs64_gfx_set_pending_hmt_key(const char *hmt_path, unsigned int tex_index, const char *tex_name) {
    char safe[17];
    size_t n = 0;
    if (!tags_on) {
        return;
    }
    pending_part = (Rs64GfxPicturePart){0};
    if (hmt_path == NULL || hmt_path[0] == '\0') {
        pending_asset_key[0] = '\0';
        return;
    }
    if (tex_name != NULL) {
        while (n < 16 && tex_name[n] != '\0') {
            char c = tex_name[n];
            safe[n] = is_safe_name_char(c) ? c : '_';
            n++;
        }
    }
    safe[n] = '\0';
    snprintf(pending_asset_key, sizeof(pending_asset_key), "data/%s/%02u_%s",
             hmt_path, tex_index, n > 0 ? safe : "unnamed");
}

static int is_full_backdrop(const char *name) {
    static const char *const names[] = {"title", "credits", "music", "team"};
    u32 i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(name, names[i]) == 0) {
            return 1;
        }
    }
    if (strncmp(name, "back", 4) == 0) {
        return name[4] >= '1' && name[4] <= '7' && name[5] == '\0';
    }
    return strncmp(name, "planet_", 7) == 0 && name[7] >= '0' && name[7] <= '3' && name[8] == '\0';
}

void rs64_gfx_set_pending_backdrop_tile(const char *name, unsigned int index, u16 tile_width, u16 tile_height, u16 width,
                                        u16 height) {
    u32 columns;

    rs64_gfx_set_pending_asset_key(NULL);
    if (!tags_on || !is_full_backdrop(name) || tile_width == 0 || width < tile_width) {
        return;
    }
    columns = width / tile_width;
    snprintf(pending_asset_key, sizeof(pending_asset_key), "data/backdrop/%s", name);
    pending_part.x = (u16)(index % columns * tile_width);
    pending_part.y = (u16)(index / columns * tile_height);
    pending_part.width = width;
    pending_part.height = height;
}

void rs64_gfx_set_pending_hud_key(const char *asset, unsigned int index, const char *tex_name) {
    rs64_gfx_set_pending_hmt_key(strncmp(asset, "ov/", 3) == 0 ? asset : NULL, index, tex_name);
}

void rs64_gfx_set_pending_hud_frame(const char *asset, const char *tex_name, unsigned int frame, u16 width,
                                    u16 frame_height, u16 sheet_height) {
    rs64_gfx_set_pending_hud_key(asset, 0, tex_name);
    if (!tags_on || pending_asset_key[0] == '\0') {
        return;
    }
    pending_part = (Rs64GfxPicturePart){0, (u16)(frame * frame_height), width, sheet_height, 1};
}

static void tag_texture_addr(u32 rdram_addr, const char *asset_key, u16 width, u16 height, Rs64GfxPicturePart part) {
    u32 mask = TAG_SLOTS - 1u;
    u32 slot;
    u32 first_tomb = TAG_SLOTS;
    u32 probes;

    if (rdram_addr == 0 || rdram_addr == TAG_TOMBSTONE) {
        return;
    }
    if (asset_key == NULL || asset_key[0] == '\0') {
        untag_texture_addr(rdram_addr);
        return;
    }
    if (addr_tag_used * 2u >= TAG_SLOTS) {
        sweep_addr_tag_tombstones();
        if (addr_tag_live + 1u >= TAG_SLOTS) {
            return;
        }
    }
    slot = rs64_hash_u32(rdram_addr) & mask;
    for (probes = 0; probes < TAG_SLOTS; probes++) {
        u32 cur = addr_tags[slot].addr;
        if (cur == rdram_addr) {
            name_addr_tag(&addr_tags[slot], asset_key, width, height, part);
            return;
        }
        if (cur == TAG_TOMBSTONE) {
            if (first_tomb == TAG_SLOTS) {
                first_tomb = slot;
            }
        } else if (cur == 0) {
            if (first_tomb != TAG_SLOTS) {
                slot = first_tomb;
            } else {
                addr_tag_used++;
            }
            addr_tags[slot].addr = rdram_addr;
            name_addr_tag(&addr_tags[slot], asset_key, width, height, part);
            addr_tag_live++;
            return;
        }
        slot = (slot + 1u) & mask;
    }
}

static void tag_texture_part(u32 rdram_addr, const char *asset_key, u16 width, u16 height, Rs64GfxPicturePart part) {
    if (!tags_on) {
        return;
    }
    pthread_mutex_lock(&addr_tag_lock);
    tag_texture_addr(rdram_addr, asset_key, width, height, part);
    pthread_mutex_unlock(&addr_tag_lock);
}

void rs64_gfx_tag_texture_addr_sized(u32 rdram_addr, const char *asset_key, u16 width, u16 height) {
    tag_texture_part(rdram_addr, asset_key, width, height, (Rs64GfxPicturePart){0});
}

void rs64_gfx_commit_pending_asset_tag(u32 rdram_addr, u16 width, u16 height) {
    if (!tags_on) {
        return;
    }
    if (pending_asset_key[0] != '\0') {
        tag_texture_part(rdram_addr, pending_asset_key, width, height, pending_part);
        rs64_gfx_set_pending_asset_key(NULL);
    } else {
        rs64_gfx_tag_texture_addr_sized(rdram_addr, NULL, 0, 0);
    }
}

void rs64_gfx_tag_texture_addr(u32 rdram_addr, const char *asset_key) {
    rs64_gfx_tag_texture_addr_sized(rdram_addr, asset_key, 0, 0);
}

void (*rs64_gfx_level_tile_hook)(void);

void rs64_gfx_name_level_tile(u32 rdram_addr, u32 index) {
    char key[32];
    if (rs64_gfx_level_tile_hook != NULL) {
        rs64_gfx_level_tile_hook();
    }
    if (!tags_on) {
        return;
    }
    snprintf(key, sizeof(key), "data/level/tex/%04u", index);
    rs64_gfx_tag_texture_addr_sized(rdram_addr, key, 64, 64);
}

static const AddrTag *lookup_addr_tag(u32 rdram_addr) {
    u32 mask = TAG_SLOTS - 1u;
    u32 slot;
    u32 probes;

    if (rdram_addr == 0 || rdram_addr == TAG_TOMBSTONE || addr_tag_live == 0) {
        return NULL;
    }
    slot = rs64_hash_u32(rdram_addr) & mask;
    for (probes = 0; probes < TAG_SLOTS; probes++) {
        u32 cur = addr_tags[slot].addr;
        if (cur == 0) {
            return NULL;
        }
        if (cur == rdram_addr && addr_tags[slot].key[0] != '\0') {
            return &addr_tags[slot];
        }
        slot = (slot + 1u) & mask;
    }
    return NULL;
}

static const AddrTag *read_addr_tag(u32 rdram_addr, AddrTag *copy) {
    const AddrTag *at;
    if (!tags_on) {
        return NULL;
    }
    pthread_mutex_lock(&addr_tag_lock);
    at = lookup_addr_tag(rdram_addr);
    if (at != NULL) {
        *copy = *at;
        at = copy;
    }
    pthread_mutex_unlock(&addr_tag_lock);
    return at;
}

int rs64_gfx_texture_addr_key(u32 rdram_addr, char *key, size_t size, Rs64GfxPicturePart *part) {
    AddrTag found;
    const AddrTag *at;

    if (!tags_on) {
        return 0;
    }
    at = read_addr_tag(rdram_addr, &found);
    if (at == NULL || at->key[0] == '\0') {
        return 0;
    }
    snprintf(key, size, "%s", at->key);
    *part = at->part;
    return 1;
}

static void clear_tmem_words(u32 start_word, u32 word_count) {
    u32 end = start_word + word_count < TMEM_WORDS ? start_word + word_count : TMEM_WORDS;
    u32 at = start_word;

    if (!tags_on) {
        return;
    }
    while (at < end) {
        const u8 *found = memchr(&maybe_tagged[at], 1, end - at);
        if (found == NULL) {
            return;
        }
        at = (u32)(found - maybe_tagged);
        tag_clears++;
        tmem_tags[at].width = 0;
        tmem_tags[at].height = 0;
        tmem_tags[at].key[0] = '\0';
        maybe_tagged[at++] = 0;
    }
}

static void set_tmem_slot_tag(u16 tmem_word, const AddrTag *at) {
    u32 idx = (u32)tmem_word & (TMEM_WORDS - 1u);
    if (!tags_on) {
        return;
    }
    if (at != NULL && at->key[0] != '\0') {
        maybe_tagged[idx] = 1;
        tmem_tags[idx].width = at->width;
        tmem_tags[idx].height = at->height;
        tmem_tags[idx].hd_id = at->hd_id;
        tmem_tags[idx].hd_gen = at->hd_gen;
        tmem_tags[idx].part = at->part;
        snprintf(tmem_tags[idx].key, sizeof(tmem_tags[idx].key), "%s", at->key);
    } else {
        tmem_tags[idx].width = 0;
        tmem_tags[idx].height = 0;
        tmem_tags[idx].key[0] = '\0';
    }
}

const char *rs64_gfx_tmem_tag_info(u16 tmem_word, u16 *out_w, u16 *out_h) {
    u32 idx = (u32)tmem_word & (TMEM_WORDS - 1u);
    if (tmem_tags[idx].key[0] != '\0') {
        if (out_w != NULL) {
            *out_w = tmem_tags[idx].width;
        }
        if (out_h != NULL) {
            *out_h = tmem_tags[idx].height;
        }
        return tmem_tags[idx].key;
    }
    if (out_w != NULL) {
        *out_w = 0;
    }
    if (out_h != NULL) {
        *out_h = 0;
    }
    return NULL;
}

const Rs64GfxPicturePart *rs64_gfx_tmem_tag_part(u16 tmem_word, u16 *out_w) {
    const TmemTag *t = &tmem_tags[(u32)tmem_word & (TMEM_WORDS - 1u)];

    if (rs64_gfx_tmem_tag_info(tmem_word, out_w, NULL) == NULL || t->part.width == 0) {
        return NULL;
    }
    return &t->part;
}

u32 rs64_gfx_tmem_tag_id(u16 tmem_word, u16 *out_w, u16 *out_h) {
    TmemTag *t = &tmem_tags[(u32)tmem_word & (TMEM_WORDS - 1u)];
    u32 gen;

    if (rs64_gfx_tmem_tag_info(tmem_word, out_w, out_h) == NULL) {
        return 0;
    }
    gen = rs64_hd_pack_generation();
    if (t->hd_gen != gen) {
        resolve_hd_id(&t->hd_id, &t->hd_gen, t->key);
    }
    return t->hd_id;
}

const char *rs64_gfx_tmem_tag(u16 tmem_word) {
    return rs64_gfx_tmem_tag_info(tmem_word, NULL, NULL);
}

static u32 bits(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

const Rs64GfxTile *rs64_gfx_tile(int tile) {
    return &tiles[tile & 7];
}

const u8 *rs64_gfx_tmem(void) {
    return tmem.bytes;
}

int rs64_gfx_tmem_guard_intact(void) {
    int i;
    for (i = 0; i < GUARD; i++) {
        if (tmem.guard[i] != GUARD_BYTE) {
            return 0;
        }
    }
    return 1;
}

u32 rs64_gfx_texture_epoch(void) {
    return epoch;
}

void rs64_gfx_texture_epoch_bump(void) {
    epoch++;
    if (epoch == 0) {
        epoch = 1;
    }
}

u32 rs64_gfx_tmem_byte_writes(void) {
    return byte_writes;
}

u32 rs64_gfx_tmem_tag_clears(void) {
    return tag_clears;
}

u32 rs64_gfx_tmem_load_gen(void) {
    return load_gen;
}

u32 rs64_gfx_tmem_span_gen(u32 start, u32 len) {
    u32 first = (start & (TMEM_SIZE - 1)) / RANGE_BYTES;
    u32 n = len >= TMEM_SIZE ? RANGES : ((start % RANGE_BYTES) + len + RANGE_BYTES - 1) / RANGE_BYTES;
    u32 newest = 0;
    u32 i;

    for (i = 0; i < n && i < RANGES; i++) {
        u32 g = range_gen[(first + i) % RANGES];
        newest = g > newest ? g : newest;
    }
    return newest;
}

u64 rs64_gfx_tmem_span_key(u64 h, u32 start, u32 len) {
    u32 first = (start & (TMEM_SIZE - 1)) / 8;
    u32 n = len >= TMEM_SIZE ? TMEM_WORDS : ((start % 8) + len + 7) / 8;
    const WordId *run = NULL;
    u32 i;

    if (n > TMEM_WORDS) {
        n = TMEM_WORDS;
    }
    for (i = 0; i < n; i++) {
        const WordId *id = &word_ids[(first + i) % TMEM_WORDS];
        if (run == NULL || id->key != run->key || id->first != run->first) {
            h = rs64_hash_combine(h, id->key);
            h = rs64_hash_combine(h, ((u64)((id->first - first) % TMEM_WORDS) << 32) | i);
            run = id;
        }
    }
    return rs64_hash_combine(h, n);
}

static u32 shadow_home(u64 params) {
    return (u32)(params >> 32) & (SHADOW_SLOTS - 1);
}

static Shadow *shadow_find(u64 params) {
    u32 at;

    if (shadows == NULL) {
        return NULL;
    }
    for (at = shadow_home(params); shadows[at].params != 0; at = (at + 1) & (SHADOW_SLOTS - 1)) {
        if (shadows[at].params == params) {
            return &shadows[at];
        }
    }
    return NULL;
}

static void shadow_rebuild(u32 max_age) {
    Shadow *old = shadows;
    u32 i;

    shadows = calloc(SHADOW_SLOTS, sizeof(*shadows));
    if (shadows == NULL) {
        fprintf(stderr, "rs64: out of memory for the texture load cache\n");
        abort();
    }
    shadow_count = 0;
    for (i = 0; old != NULL && i < SHADOW_SLOTS; i++) {
        Shadow *s = &old[i];
        u32 at;
        if (s->params == 0) {
            continue;
        }
        if (load_clock - s->used > max_age) {
            free(s->copy);
            continue;
        }
        for (at = shadow_home(s->params); shadows[at].params != 0; at = (at + 1) & (SHADOW_SLOTS - 1)) {
        }
        shadows[at] = *s;
        shadow_count++;
    }
    free(old);
}

static Shadow *shadow_insert(u64 params) {
    u32 at;

    if (shadows == NULL) {
        shadow_rebuild(0);
    }
    if (shadow_count >= SHADOW_LIMIT) {
        shadow_rebuild(SHADOW_AGE);
        if (shadow_count >= SHADOW_LIMIT * 3 / 4) {
            shadow_rebuild(0);
        }
    }
    for (at = shadow_home(params); shadows[at].params != 0; at = (at + 1) & (SHADOW_SLOTS - 1)) {
    }
    shadows[at].params = params;
    shadow_count++;
    return &shadows[at];
}

static void source_room(u32 need) {
    if (need > source.cap) {
        u32 cap = source.cap ? source.cap : 4096;
        u8 *p;
        while (cap < need) {
            cap *= 2;
        }
        p = realloc(source.buf, cap);
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for a texture load\n");
            abort();
        }
        source.buf = p;
        source.cap = cap;
    }
}

static void source_begin(u32 op, u32 w0, u32 w1, const Rs64GfxTile *t) {
    u64 p = rs64_hash_combine(op, ((u64)w0 << 32) | w1);
    p = rs64_hash_combine(p, ((u64)timg_addr << 32) | ((u32)timg_width << 16) | ((u32)timg_fmt << 8) | timg_siz);
    p = rs64_hash_combine(p, ((u64)t->tmem << 16) | t->line);
    source.params = p | 1;
    source.shadow = shadow_find(source.params);
    source.at = 0;
    source.same = source.shadow != NULL;
    if (source.shadow != NULL) {
        u32 i;
        for (i = 0; i < source.shadow->size; i += 64) {
            __builtin_prefetch(source.shadow->copy + i);
        }
    }
}

static void source_feed(const u8 *p, u32 n) {
    Shadow *s = source.shadow;

    if (source.same && source.at + n <= s->size && memcmp(s->copy + source.at, p, n) == 0) {
        source.at += n;
        return;
    }
    if (source.same) {
        source_room(source.at);
        memcpy(source.buf, s->copy, source.at);
        source.same = 0;
    }
    source_room(source.at + n);
    memcpy(source.buf + source.at, p, n);
    source.at += n;
}

static u64 source_end(void) {
    Shadow *s = source.shadow;
    u64 content;

    if (source.same && source.at == s->size) {
        s->used = ++load_clock;
        return rs64_hash_combine(source.params, s->content);
    }
    if (source.same) {
        source_room(source.at);
        memcpy(source.buf, s->copy, source.at);
    }
    content = rs64_hash_bytes(0, source.buf, source.at);
    rs64_perf_count(RS64_PERF_TMEM_HASHES, 1);
    if (s == NULL) {
        s = shadow_insert(source.params);
    }
    if (s->size != source.at || s->copy == NULL) {
        u8 *p = realloc(s->copy, source.at ? source.at : 1);
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for a texture load copy\n");
            abort();
        }
        s->copy = p;
        s->size = source.at;
    }
    memcpy(s->copy, source.buf, source.at);
    s->content = content;
    s->used = ++load_clock;
    return rs64_hash_combine(source.params, content);
}

static void load_end(u32 base) {
    u64 key = source_end();
    u32 first = (base % TMEM_SIZE) / 8;
    u32 w;

    load_gen++;
    for (w = written_lo; w < written_hi; w++) {
        u8 mask = written[w];
        if (mask == 0) {
            continue;
        }
        if (mask == 0xFF) {
            word_ids[w].key = key;
            word_ids[w].first = (u16)first;
        } else {
            u64 old = rs64_hash_combine(word_ids[w].key, (w - word_ids[w].first) % TMEM_WORDS);
            u64 now = rs64_hash_combine(rs64_hash_combine(key, (w - first) % TMEM_WORDS), mask);
            word_ids[w].key = rs64_hash_combine(now, old);
            word_ids[w].first = (u16)w;
        }
        written[w] = 0;
        range_gen[w * 8 / RANGE_BYTES] = load_gen;
    }
    written_lo = TMEM_WORDS;
    written_hi = 0;
}

static void mark(u32 word, u8 bits) {
    written[word] |= bits;
    written_lo = word < written_lo ? word : written_lo;
    written_hi = word + 1 > written_hi ? word + 1 : written_hi;
}

static void mark_words(u32 first, u32 n) {
    if (n == 0) {
        return;
    }
    memset(&written[first], 0xFF, n);
    written_lo = first < written_lo ? first : written_lo;
    written_hi = first + n > written_hi ? first + n : written_hi;
}

static void put(u32 offset, u8 value) {
    if (offset < TMEM_SIZE) {
        byte_writes++;
        tmem.bytes[offset] = value;
        mark(offset / 8, (u8)(1u << (offset % 8)));
    }
}

static void put_texel(u32 base, u32 byte, int siz, const u8 *src, int odd) {
    u32 at;
    if (siz == G_IM_SIZ_32b) {
        at = base + byte / 2;
        if (odd) {
            at ^= 4;
        }
        if (at + 2 > TMEM_HALF) {
            return;
        }
        put(at, src[0]);
        put(at + 1, src[1]);
        put(TMEM_HALF + at, src[2]);
        put(TMEM_HALF + at + 1, src[3]);
        return;
    }
    at = base + byte;
    if (odd) {
        at ^= 4;
    }
    put(at, src[0]);
}

static void put_word(u32 at, const u8 *src, int odd) {
    memcpy(&tmem.bytes[at + (odd ? 4 : 0)], src, 4);
    memcpy(&tmem.bytes[at + (odd ? 0 : 4)], src + 4, 4);
}

static void put_split_word(u32 at, const u8 *src, int odd) {
    u8 low[8];
    u8 high[8];
    int k;

    for (k = 0; k < 4; k++) {
        memcpy(&low[k * 2], &src[k * 4], 2);
        memcpy(&high[k * 2], &src[k * 4 + 2], 2);
    }
    put_word(at, low, odd);
    put_word(TMEM_HALF + at, high, odd);
}

static u32 put_row_words(u32 at, const u8 *src, u32 size, int siz, int odd) {
    int split = siz == G_IM_SIZ_32b;
    u32 bytes = split ? 16 : 8;
    u32 room = ((split ? TMEM_HALF : TMEM_SIZE) - at) / 8;
    u32 words = size / bytes < room ? size / bytes : room;
    u32 i;

    if (split) {
        for (i = 0; i < words; i++) {
            put_split_word(at + i * 8, src + i * 16, odd);
        }
        mark_words((TMEM_HALF + at) / 8, words);
    } else {
        for (i = 0; i < words; i++) {
            put_word(at + i * 8, src + i * 8, odd);
        }
    }
    mark_words(at / 8, words);
    return words * bytes;
}

static u32 texel_bytes(int siz) {
    return siz == G_IM_SIZ_32b ? 4 : siz == G_IM_SIZ_16b ? 2 : 1;
}

static void load_block(Rs64GfxFrame *f, u32 w0, u32 w1) {
    const Rs64GfxTile *t = &tiles[bits(w1, 24, 3)];
    AddrTag tag;
    u32 uls = bits(w0, 12, 12);
    u32 ult = bits(w0, 0, 12);
    u32 lrs = bits(w1, 12, 12);
    u32 dxt = bits(w1, 0, 12);
    u32 count = lrs >= uls ? lrs - uls + 1 : 0;
    u32 size = timg_siz == G_IM_SIZ_4b ? (count + 1) / 2 : count * texel_bytes(timg_siz);
    u32 start = (ult * timg_width + uls) * texel_bytes(timg_siz);
    u32 base = t->tmem * 8u;
    u32 limit = timg_siz == G_IM_SIZ_32b ? (TMEM_HALF - (base & (TMEM_HALF - 1))) * 2 : TMEM_SIZE - base % TMEM_SIZE;
    const u8 *src;
    u32 i;

    if (size > limit) {
        size = limit;
    }
    src = rs64_gfx_resolve_range(timg_addr + start, size);
    if (src == NULL) {
        rs64_gfx_error(f, "texture load outside memory", OP_LOADBLOCK, timg_addr + start);
        return;
    }
    source_begin(OP_LOADBLOCK, w0, w1, t);
    base %= TMEM_SIZE;
    if (timg_siz == G_IM_SIZ_32b) {
        base &= TMEM_HALF - 1;
    }
    i = 0;
    if (timg_siz == G_IM_SIZ_32b) {
        for (; i + 16 <= size; i += 16) {
            put_split_word(base + i / 2, src + i, (((i / 16) * dxt) >> 11) & 1);
        }
        mark_words(base / 8, i / 16);
        mark_words((TMEM_HALF + base) / 8, i / 16);
    } else {
        for (; i + 8 <= size; i += 8) {
            put_word(base + i, src + i, (((i / 8) * dxt) >> 11) & 1);
        }
        mark_words(base / 8, i / 8);
    }
    for (; i < size; i += timg_siz == G_IM_SIZ_32b ? 4 : 1) {
        u32 word = (timg_siz == G_IM_SIZ_32b ? i / 2 : i) / 8;
        int odd = dxt != 0 && ((word * dxt) >> 11) & 1;
        put_texel(base, i, timg_siz, src + i, odd);
    }
    source_feed(src, size);
    load_end(base);
    if (timg_siz == G_IM_SIZ_32b) {
        u32 half_words = ((size / 2u) + 7u) / 8u;
        clear_tmem_words(base / 8u, half_words);
        clear_tmem_words(256u + base / 8u, half_words);
    } else {
        clear_tmem_words(base / 8u, (size + 7u) / 8u);
    }
    set_tmem_slot_tag(t->tmem, read_addr_tag(timg_addr + start, &tag));
}

static void load_tile(Rs64GfxFrame *f, u32 w0, u32 w1) {
    const Rs64GfxTile *t = &tiles[bits(w1, 24, 3)];
    u32 uls = bits(w0, 12, 12) >> 2;
    u32 ult = bits(w0, 0, 12) >> 2;
    u32 lrs = bits(w1, 12, 12) >> 2;
    u32 lrt = bits(w1, 0, 12) >> 2;
    u32 bpt = texel_bytes(timg_siz);
    u32 row_bytes;
    u32 rows;
    u32 base = (t->tmem * 8u) % TMEM_SIZE;
    u32 line = t->line * 8u;
    u32 r;
    u32 i;
    const AddrTag *at;
    AddrTag tag;

    if (lrs < uls || lrt < ult) {
        return;
    }
    row_bytes = (lrs - uls + 1) * bpt;
    rows = lrt - ult + 1;
    if (timg_siz == G_IM_SIZ_32b) {
        base &= TMEM_HALF - 1;
    }
    source_begin(OP_LOADTILE, w0, w1, t);
    for (r = 0; r < rows; r++) {
        u32 off = (ult + r) * timg_width * bpt + uls * bpt;
        u32 row_base = base + r * line;
        const u8 *src;
        if (row_base >= (timg_siz == G_IM_SIZ_32b ? TMEM_HALF : TMEM_SIZE)) {
            break;
        }
        src = rs64_gfx_resolve_range(timg_addr + off, row_bytes);
        if (src == NULL) {
            rs64_gfx_error(f, "texture load outside memory", OP_LOADTILE, timg_addr + off);
            load_end(base);
            return;
        }
        source_feed(src, row_bytes);
        i = put_row_words(row_base, src, row_bytes, timg_siz, r & 1);
        for (; i < row_bytes; i += timg_siz == G_IM_SIZ_32b ? 4 : 1) {
            put_texel(row_base, i, timg_siz, src + i, r & 1);
        }
        if (timg_siz == G_IM_SIZ_32b) {
            u32 half_words = ((row_bytes / 2u) + 7u) / 8u;
            clear_tmem_words(row_base / 8u, half_words);
            clear_tmem_words(256u + row_base / 8u, half_words);
        } else {
            clear_tmem_words(row_base / 8u, (row_bytes + 7u) / 8u);
        }
    }
    load_end(base);
    at = (uls == 0 && ult == 0) ? read_addr_tag(timg_addr, &tag) : NULL;
    if (at != NULL && at->width != 0 && at->height != 0) {
        u32 loaded_texels_w = (timg_siz == G_IM_SIZ_4b) ? (lrs - uls + 1u) * 2u : (lrs - uls + 1u);
        if (loaded_texels_w < at->width || rows < at->height) {
            at = NULL;
        }
    }
    set_tmem_slot_tag(t->tmem, at);
}

static void load_tlut(Rs64GfxFrame *f, u32 w0, u32 w1) {
    const Rs64GfxTile *t = &tiles[bits(w1, 24, 3)];
    u32 first = bits(w0, 12, 12) >> 2;
    u32 last = bits(w1, 12, 12) >> 2;
    u32 count;
    u32 base = (t->tmem * 8u) % TMEM_SIZE;
    const u8 *src;
    u32 i;
    int k;

    if (last < first) {
        return;
    }
    count = last - first + 1;
    if (base + count * 8 > TMEM_SIZE) {
        count = (TMEM_SIZE - base) / 8;
    }
    src = rs64_gfx_resolve_range(timg_addr + first * 2, count * 2);
    if (src == NULL) {
        rs64_gfx_error(f, "palette load outside memory", OP_LOADTLUT, timg_addr + first * 2);
        return;
    }
    source_begin(OP_LOADTLUT, w0, w1, t);
    for (i = 0; i < count; i++) {
        u8 *word = &tmem.bytes[base + i * 8];
        for (k = 0; k < 4; k++) {
            word[k * 2] = src[i * 2];
            word[k * 2 + 1] = src[i * 2 + 1];
        }
    }
    mark_words(base / 8, count);
    source_feed(src, count * 2);
    load_end(base);
    clear_tmem_words(base / 8u, count);
}

int rs64_gfx_texture_command(Rs64GfxFrame *f, u32 op, u32 w0, u32 w1) {
    Rs64GfxTile *t;

    switch (op) {
        case OP_SETTIMG:
            timg_fmt = bits(w0, 21, 3);
            timg_siz = bits(w0, 19, 2);
            timg_width = bits(w0, 0, 12) + 1;
            timg_addr = w1;
            return 1;
        case OP_SETTILE:
            t = &tiles[bits(w1, 24, 3)];
            t->fmt = bits(w0, 21, 3);
            t->siz = bits(w0, 19, 2);
            t->line = bits(w0, 9, 9);
            t->tmem = bits(w0, 0, 9);
            t->palette = bits(w1, 20, 4);
            t->cmt = bits(w1, 18, 2);
            t->maskt = bits(w1, 14, 4);
            t->shiftt = bits(w1, 10, 4);
            t->cms = bits(w1, 8, 2);
            t->masks = bits(w1, 4, 4);
            t->shifts = bits(w1, 0, 4);
            break;
        case OP_SETTILESIZE:
            t = &tiles[bits(w1, 24, 3)];
            t->uls = bits(w0, 12, 12);
            t->ult = bits(w0, 0, 12);
            t->lrs = bits(w1, 12, 12);
            t->lrt = bits(w1, 0, 12);
            break;
        case OP_LOADBLOCK:
            load_block(f, w0, w1);
            break;
        case OP_LOADTILE:
            load_tile(f, w0, w1);
            break;
        case OP_LOADTLUT:
            load_tlut(f, w0, w1);
            break;
        default:
            return 0;
    }
    rs64_gfx_texture_epoch_bump();
    return 1;
}
