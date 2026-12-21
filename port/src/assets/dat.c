#include "trace.h"
#include "dat_load.h"

void *rs_malloc(u32 size, u16 flags);

#define ITEM_HEAD 0x10
#define MAX_ITEM 0x10000

enum { WORD, KEEP, HALVES };

static int fits(u32 offset, u32 length, u32 size) {
    return offset <= size && length <= size - offset;
}

static void mark_string(u8 *mask, const u8 *item, u32 offset, u32 size) {
    u32 i;
    if (offset < ITEM_HEAD || offset >= size) {
        return;
    }
    for (i = offset; i < size; i++) {
        mask[i] = KEEP;
        if (item[i] == 0) {
            break;
        }
    }
}

struct ItemLayout {
    u8 type;
    u16 sub;
    u8 strings[6];
    u8 halves[2];
};

static const struct ItemLayout layouts[] = {
    {0, 0x00, {0}, {0x34, 0x4C}}, {0, 0x01, {0x90}, {0x34, 0x4C}}, {0, 0x02, {0}, {0x34, 0x4C}},
    {0, 0x06, {0}, {0}}, {0, 0x07, {0}, {0}}, {0, 0x0C, {0x8C}, {0x34, 0x4C}},
    {0, 0x0D, {0}, {0x34, 0x4C}}, {0, 0x0E, {0x8C}, {0x34, 0x4C}}, {0, 0x0F, {0x8C}, {0x34, 0x4C}},
    {0, 0x12, {0x8C}, {0x34, 0x4C}}, {0, 0x13, {0x8C}, {0x34, 0x4C}}, {0, 0x14, {0}, {0x34, 0x4C}},
    {0, 0x1E, {0}, {0x34, 0x4C}}, {0, 0x1F, {0x8C}, {0x34, 0x4C}}, {0, 0x21, {0x8C}, {0x34, 0x4C}},
    {0, 0x24, {0x8C}, {0x34, 0x4C}}, {0, 0x25, {0x8C}, {0x34, 0x4C}}, {0, 0x26, {0x64, 0x68}, {0x34, 0x4C}},
    {0, 0x27, {0x94}, {0x34, 0x4C}}, {0, 0x28, {0}, {0x34, 0x4C}}, {0, 0x29, {0x8C}, {0x34, 0x4C}},
    {0, 0x2A, {0}, {0x34, 0x4C}}, {0, 0x2B, {0x8C}, {0x34, 0x4C}}, {0, 0x2C, {0x8C}, {0x34, 0x4C}},
    {0, 0x2D, {0x8C}, {0x34, 0x4C}}, {0, 0x2E, {0x8C}, {0x34, 0x4C}}, {0, 0x2F, {0x8C}, {0x34, 0x4C}},
    {0, 0x30, {0x8C}, {0x34, 0x4C}}, {0, 0x31, {0x8C}, {0x34, 0x4C}}, {0, 0x32, {0}, {0x34, 0x4C}},
    {0, 0x33, {0}, {0x34, 0x4C}}, {0, 0x34, {0x8C}, {0x34, 0x4C}}, {0, 0x35, {0x8C}, {0x34, 0x4C}},
    {0, 0x36, {0}, {0x34, 0x4C}}, {0, 0x37, {0x8C, 0xE4, 0xE8, 0xEC, 0xF0, 0xF4}, {0x34, 0x4C}},
    {0, 0x3B, {0x8C}, {0x34, 0x4C}}, {0, 0x3C, {0x8C}, {0x34, 0x4C}}, {0, 0x3D, {0x8C}, {0x34, 0x4C}},
    {0, 0x3E, {0x8C}, {0x34, 0x4C}}, {0, 0x40, {0x8C}, {0x34, 0x4C}}, {0, 0x41, {0}, {0x34, 0x4C}},
    {0, 0x42, {0}, {0x34, 0x4C}}, {0, 0x43, {0x8C}, {0x34, 0x4C}}, {0, 0x44, {0}, {0x34, 0x4C}},
    {0, 0x46, {0x90}, {0x34, 0x4C}}, {0, 0x47, {0x8C}, {0x34, 0x4C}}, {0, 0x48, {0x8C}, {0x34, 0x4C}},
    {0, 0x49, {0}, {0x34, 0x4C}}, {0, 0x4A, {0}, {0x34, 0x4C}}, {0, 0x4B, {0}, {0x34, 0x4C}},
    {0, 0x4C, {0}, {0x34, 0x4C}}, {0, 0x4D, {0x8C}, {0x34, 0x4C}}, {0, 0x4F, {0}, {0x34, 0x4C}},
    {0, 0x52, {0}, {0x34, 0x4C}},
    {2, 0x09, {0}, {0}}, {2, 0x51, {0}, {0}},
    {3, 0x03, {0}, {0}}, {3, 0x08, {0}, {0}},
    {6, 0x04, {0}, {0}}, {6, 0x05, {0}, {0}}, {6, 0x10, {0}, {0}}, {6, 0x16, {0}, {0}}, {6, 0x39, {0}, {0}},
    {7, 0x11, {0}, {0}}, {7, 0x17, {0}, {0}}, {7, 0x18, {0x58}, {0}}, {7, 0x19, {0x68, 0x78, 0x80}, {0}},
    {7, 0x1A, {0}, {0}}, {7, 0x1B, {0}, {0}}, {7, 0x1C, {0}, {0}}, {7, 0x20, {0x4C}, {0}},
    {7, 0x22, {0}, {0}}, {7, 0x23, {0}, {0}}, {7, 0x3A, {0x2C}, {0}}, {7, 0x4E, {0x44}, {0}},
};

static const struct ItemLayout *find_layout(int type, u16 sub) {
    u32 i;
    for (i = 0; i < sizeof(layouts) / sizeof(layouts[0]); i++) {
        if (layouts[i].type == type && layouts[i].sub == sub) {
            return &layouts[i];
        }
    }
    return NULL;
}

static void mark_halves(u8 *mask, u32 from, u32 to, u32 size) {
    u32 i;
    for (i = from; i + 4 <= to && i + 4 <= size; i += 4) {
        if (mask[i] == WORD) {
            mask[i] = HALVES;
        }
    }
}

static void mark_spline_events(u8 *mask, const u8 *it, u32 size) {
    u32 count, events, table, i, top;
    if (size < 0xDC) {
        return;
    }
    count = be32(it + 0x28);
    events = be32(it + 0x2C);
    table = 0xD4 + be32(it + 0xD8);
    if (count == 0 || events < ITEM_HEAD || events >= size || count > (size - events) / 8) {
        return;
    }
    top = 0;
    for (i = 0; i < count; i++) {
        u16 cmd = (u16)((it[events + i * 8 + 6] << 8) | it[events + i * 8 + 7]);
        mark_halves(mask, events + i * 8 + 4, events + i * 8 + 8, size);
        if (cmd + 1u > top) {
            top = cmd + 1u;
        }
    }
    if (table >= ITEM_HEAD && table < size && top <= (size - table) / 4) {
        mark_halves(mask, table, table + top * 4, size);
    }
}

static void mark_spline_tokens(u8 *mask, const u8 *it, u32 size) {
    u32 i;
    for (i = 0; i < 8 && 0x54 + i * 16 + 16 <= size; i++) {
        if (be32(it + 0x54 + i * 16) != 0) {
            mark_string(mask, it, be32(it + 0x54 + i * 16 + 12), size);
        }
    }
}

static int item(u8 *it, u32 room, int type) {
    static u8 mask[MAX_ITEM];
    const struct ItemLayout *layout;
    u32 size, w, k;
    u16 sub;

    if (room < ITEM_HEAD) {
        return -1;
    }
    size = be32(it + 8);
    if (size < ITEM_HEAD || size > room || size > MAX_ITEM) {
        return -1;
    }
    sub = (u16)((it[0] << 8) | it[1]);
    layout = find_layout(type, sub);
    if (layout == NULL) {
        fprintf(stderr, "dat: unknown item type 0x%02X in list %d\n", sub, type);
        return -2;
    }
    memset(mask, WORD, size);
    mark_string(mask, it, be32(it + 0xC), size);
    if (type == 0 && size >= 0x60 && !(be32(it + 0x4C) & 2)) {
        mark_string(mask, it, be32(it + 0x5C), size);
    }
    for (k = 0; k < sizeof(layout->strings) && layout->strings[k] != 0; k++) {
        if (layout->strings[k] + 4u <= size) {
            mark_string(mask, it, be32(it + layout->strings[k]), size);
        }
    }
    if (layout->halves[1] != 0) {
        mark_halves(mask, layout->halves[0], layout->halves[1], size);
    }
    if (type == 0 && sub == 0x46) {
        mark_halves(mask, 0x8C, 0x90, size);
    }
    if (type == 3) {
        mark_spline_events(mask, it, size);
        mark_spline_tokens(mask, it, size);
    }
    be_swap16(it, 1);
    be_swap16(it + 4, 2);
    be_swap32(it + 8, 2);
    for (w = ITEM_HEAD; w + 4 <= size; w += 4) {
        if (mask[w] == HALVES) {
            be_swap16(it + w, 2);
        } else if (mask[w] == WORD && mask[w + 1] == WORD && mask[w + 2] == WORD && mask[w + 3] == WORD) {
            be_swap32(it + w, 1);
        }
    }
    return 0;
}

static int hash(u8 *file, u32 size) {
    u32 table = be32(file + 0x44);
    u32 i, at;

    if (table == 0) {
        return 0;
    }
    if (!fits(table, 0x400, size)) {
        return -1;
    }
    for (i = 0; i < 0x100; i++) {
        u32 off = be32(file + table + i * 4);
        be_swap32(file + table + i * 4, 1);
        if (off == 0) {
            continue;
        }
        at = table + off;
        for (;;) {
            if (!fits(at, 8, size)) {
                return -1;
            }
            if (be32(file + at) == 0xFFFFFFFF) {
                be_swap32(file + at, 2);
                break;
            }
            be_swap32(file + at, 2);
            at += 8;
        }
    }
    return 0;
}

int rs64_dat_swap(u8 *file, u32 size) {
    static const int types[5] = {0, 2, 3, 6, 7};
    u32 count, list, i, at;
    int t, r;

    if (size < 0x48) {
        return -1;
    }
    for (t = 0; t < 5; t++) {
        count = be32(file + types[t] * 8);
        list = be32(file + types[t] * 8 + 4);
        if (count == 0) {
            continue;
        }
        if (count > size / 4 || !fits(list, count * 4, size)) {
            fprintf(stderr, "asset: dat type %d list out of range\n", types[t]);
            return -1;
        }
        for (i = 0; i < count; i++) {
            at = list + be32(file + list + i * 4);
            if (at < list || at >= size) {
                fprintf(stderr, "asset: dat type %d item %u out of range\n", types[t], i);
                return -1;
            }
            r = item(file + at, size - at, types[t]);
            if (r == -2) {
                return -1;
            }
            if (r != 0) {
                fprintf(stderr, "asset: dat type %d item %u out of range\n", types[t], i);
                return -1;
            }
        }
        be_swap32(file + list, count);
    }
    if (hash(file, size) != 0) {
        fprintf(stderr, "asset: dat hash table out of range\n");
        return -1;
    }
    be_swap32(file, 18);
    asset_trace("dat size 0x%X items %u %u %u %u %u\n", size, *(u32 *)file, *(u32 *)(file + 0x10),
                *(u32 *)(file + 0x18), *(u32 *)(file + 0x30), *(u32 *)(file + 0x38));
    return 0;
}

char *rs64_arena_string(const char *s) {
    char *copy;
    if (s == NULL) {
        return NULL;
    }
    copy = rs_malloc((u32)strlen(s) + 1, 0);
    if (copy != NULL) {
        strcpy(copy, s);
    }
    return copy;
}
