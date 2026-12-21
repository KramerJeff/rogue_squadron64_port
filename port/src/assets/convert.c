#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../byte_order.h"
#include "convert.h"

void *rs_malloc(u32 size, u16 flags);

typedef struct {
    u32 offset;
    const Rs64Struct *s;
    void *native;
} MapEntry;

struct Rs64Convert {
    const u8 *file;
    u32 size;
    u16 heap_flags;
    int failed;
    int quiet;
    u8 *raw;
    MapEntry *map;
    u32 map_cap;
    u32 map_used;
};

static void fail(Rs64Convert *c, const char *name, u32 offset) {
    if (!c->failed && !c->quiet) {
        fprintf(stderr, "rs64: asset %s at offset 0x%X runs past the file (size 0x%X)\n", name, offset, c->size);
    }
    c->failed = 1;
}

static u32 slot_of(const Rs64Convert *c, u32 offset, const Rs64Struct *s) {
    u32 h = (offset * 2654435761u) ^ (u32)((uintptr_t)s >> 4);
    return h & (c->map_cap - 1);
}

static MapEntry *map_find(Rs64Convert *c, u32 offset, const Rs64Struct *s) {
    u32 i = slot_of(c, offset, s);
    while (c->map[i].native != NULL) {
        if (c->map[i].offset == offset && c->map[i].s == s) {
            return &c->map[i];
        }
        i = (i + 1) & (c->map_cap - 1);
    }
    return &c->map[i];
}

static void map_grow(Rs64Convert *c) {
    MapEntry *old = c->map;
    u32 old_cap = c->map_cap;
    u32 i;
    c->map_cap = old_cap * 2;
    c->map = calloc(c->map_cap, sizeof(MapEntry));
    for (i = 0; i < old_cap; i++) {
        if (old[i].native != NULL) {
            *map_find(c, old[i].offset, old[i].s) = old[i];
        }
    }
    free(old);
}

Rs64Convert *rs64_convert_begin(const u8 *file, u32 size, u16 heap_flags) {
    Rs64Convert *c = calloc(1, sizeof(Rs64Convert));
    c->file = file;
    c->size = size;
    c->heap_flags = heap_flags;
    c->map_cap = 256;
    c->map = calloc(c->map_cap, sizeof(MapEntry));
    return c;
}

void *rs64_convert_raw(Rs64Convert *c, u32 file_offset) {
    if (file_offset >= c->size) {
        fail(c, "raw data", file_offset);
        return NULL;
    }
    if (c->raw == NULL) {
        c->raw = rs_malloc(c->size, c->heap_flags);
        memcpy(c->raw, c->file, c->size);
    }
    return c->raw + file_offset;
}

static void convert_field(Rs64Convert *c, const Rs64Field *f, const u8 *src, u8 *dst) {
    u32 i;
    for (i = 0; i < f->count; i++) {
        switch (f->kind) {
            case RS64_F_U8:
            case RS64_F_BYTES:
                dst[f->native_offset + i] = src[f->n64_offset + i];
                break;
            case RS64_F_U16: {
                u16 v = be16(src + f->n64_offset + i * 2);
                memcpy(dst + f->native_offset + i * 2, &v, 2);
                break;
            }
            case RS64_F_U32:
            case RS64_F_F32: {
                u32 v = be32(src + f->n64_offset + i * 4);
                memcpy(dst + f->native_offset + i * 4, &v, 4);
                break;
            }
            case RS64_F_OFFSET: {
                u32 off = be32(src + f->n64_offset + i * 4);
                void *p = NULL;
                if (off != 0) {
                    p = f->target != NULL ? rs64_convert_at(c, f->target, off, 1) : rs64_convert_raw(c, off);
                }
                memcpy(dst + f->native_offset + i * sizeof(void *), &p, sizeof(void *));
                break;
            }
        }
    }
}

void *rs64_convert_at(Rs64Convert *c, const Rs64Struct *s, u32 file_offset, u32 count) {
    MapEntry *e;
    u8 *native;
    u32 i;
    const Rs64Field *f;
    if ((u64)file_offset + (u64)s->n64_size * count > c->size) {
        fail(c, s->name, file_offset);
        return NULL;
    }
    e = map_find(c, file_offset, s);
    if (e->native != NULL) {
        return e->native;
    }
    native = rs_malloc(s->native_size * (count ? count : 1), c->heap_flags);
    memset(native, 0, s->native_size * (count ? count : 1));
    e->offset = file_offset;
    e->s = s;
    e->native = native;
    if (++c->map_used * 2 > c->map_cap) {
        map_grow(c);
    }
    for (i = 0; i < count; i++) {
        for (f = s->fields; f->kind != RS64_F_END; f++) {
            convert_field(c, f, c->file + file_offset + i * s->n64_size, native + i * s->native_size);
        }
    }
    return native;
}

int rs64_convert_into(const Rs64Struct *s, u32 count, const u8 *src, void *dst, u8 *raw, u32 size) {
    Rs64Convert c = {0};
    const Rs64Field *f;
    u32 i;
    c.size = size;
    c.raw = raw;
    c.quiet = 1;
    for (i = 0; i < count; i++) {
        for (f = s->fields; f->kind != RS64_F_END; f++) {
            convert_field(&c, f, src + i * s->n64_size, (u8 *)dst + i * s->native_size);
        }
    }
    return c.failed ? -1 : 0;
}

void *rs64_convert_bytes(Rs64Convert *c, u32 file_offset, u32 size, int swap_width) {
    u8 *dst;
    u32 i;
    if ((u64)file_offset + size > c->size) {
        fail(c, "byte data", file_offset);
        return NULL;
    }
    dst = rs_malloc(size ? size : 1, c->heap_flags);
    for (i = 0; i < size; i++) {
        u32 unit = swap_width > 1 ? (u32)swap_width : 1;
        u32 base = i - i % unit;
        u32 k = i % unit;
        dst[i] = base + unit <= size ? c->file[file_offset + base + unit - 1 - k] : c->file[file_offset + i];
    }
    return dst;
}

int rs64_convert_end(Rs64Convert *c) {
    int failed = c->failed;
    free(c->map);
    free(c);
    return failed ? -1 : 0;
}
