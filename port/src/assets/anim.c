#include <stddef.h>

#include "trace.h"
#include "anim_load.h"
#include "convert.h"

void *rs_malloc(u32 size, u16 flags);
void rs_free(void *p);

#define N64_TRACK 0x10
#define N64_KEY 0x1C
#define ALIGN8(x) (((x) + 7) & ~(size_t)7)

static const Rs64Field track_fields[] = {
    {RS64_F_U32, 0x4, offsetof(struct Rs64AnimTrack, flags), 1, NULL},
    {RS64_F_U16, 0x8, offsetof(struct Rs64AnimTrack, vec), 4, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct track_struct = {"anim track", N64_TRACK, sizeof(struct Rs64AnimTrack), track_fields};

static const Rs64Field key_fields[] = {
    {RS64_F_U32, 0x0, offsetof(struct Rs64AnimKey, count), 2, NULL},
    {RS64_F_OFFSET, 0x8, offsetof(struct Rs64AnimKey, times), 5, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct key_struct = {"anim key", N64_KEY, sizeof(struct Rs64AnimKey), key_fields};

static int fits(u32 offset, u32 length, u32 size) {
    return offset <= size && length <= size - offset;
}

static int odd_data(const u8 *k) {
    return (be32(k + 8) | be32(k + 0xC) | be32(k + 0x10) | be32(k + 0x14) | be32(k + 0x18)) & 1;
}

struct Rs64AnimHeader *rs64_anim_load(const u8 *file, u32 size, u16 heap_flags) {
    struct Rs64AnimHeader *h;
    struct Rs64AnimTrack *tracks;
    struct Rs64AnimKey *keys;
    u32 count, toff, nkeys, i, j, koff;
    size_t keys_at, raw_at, total;
    u8 *raw;
    int bad = 0;

    if (size < 8) {
        return NULL;
    }
    count = be32(file);
    toff = be32(file + 4);
    if (count > size / N64_TRACK || (count != 0 && !fits(toff, count * N64_TRACK, size))) {
        fprintf(stderr, "asset: anim tracks out of range\n");
        return NULL;
    }
    nkeys = 0;
    for (i = 0; i < count; i++) {
        const u8 *t = file + toff + i * N64_TRACK;
        u32 n = be16(t + 0xE);
        if (be32(t) != 0 && !fits(be32(t), n * N64_KEY, size)) {
            fprintf(stderr, "asset: anim keys of track %u out of range\n", i);
            return NULL;
        }
        nkeys += be32(t) != 0 ? n : 0;
    }
    keys_at = ALIGN8(sizeof(*h) + count * sizeof(*tracks));
    raw_at = ALIGN8(keys_at + nkeys * sizeof(*keys));
    total = raw_at + size;
    h = rs_malloc((u32)total, heap_flags);
    if (h == NULL) {
        return NULL;
    }
    memset(h, 0, total);
    tracks = (struct Rs64AnimTrack *)(h + 1);
    keys = (struct Rs64AnimKey *)((u8 *)h + keys_at);
    raw = (u8 *)h + raw_at;
    memcpy(raw, file, size & ~1u);
    be_swap16(raw, size / 2);
    h->count = count;
    h->tracks = count != 0 ? tracks : NULL;
    rs64_convert_into(&track_struct, count, file + toff, tracks, raw, size);
    for (i = 0; i < count; i++) {
        koff = be32(file + toff + i * N64_TRACK);
        if (koff == 0) {
            continue;
        }
        tracks[i].keys = keys;
        bad |= rs64_convert_into(&key_struct, tracks[i].nodeCount, file + koff, keys, raw, size);
        for (j = 0; j < tracks[i].nodeCount; j++, keys++) {
            bad |= odd_data(file + koff + j * N64_KEY);
        }
    }
    if (bad) {
        fprintf(stderr, "asset: anim key data out of range\n");
        rs_free(h);
        return NULL;
    }
    asset_trace("anim size 0x%X tracks %u keys %u\n", size, count, nkeys);
    return h;
}

void *rs64_anim_replace(void *file, u32 size, u16 heap_flags) {
    struct Rs64AnimHeader *h = rs64_anim_load(file, size, heap_flags);
    if (h == NULL) {
        return file;
    }
    rs_free(file);
    return h;
}
