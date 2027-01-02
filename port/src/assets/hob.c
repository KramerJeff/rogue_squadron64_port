#include <stddef.h>
#include <stdint.h>

#include "trace.h"
#include "hob_load.h"
#include "../new_buildings.h"
#include "../new_people.h"
#include "../new_ships.h"
#include "../mesh_cover.h"

void *rs_malloc(u32 size, u16 flags);

#define NONE 0xFFFFFFFFu

enum { K_NODE, K_MESH, K_FACEGROUP, K_PRELUDE0, K_PRELUDE1, K_EXCL, K_VERTS };

struct UnkMeshExcludeEntryNative {
    struct meshdef1 *mesh;
    u32 name0;
    u32 name4;
};

typedef struct {
    u32 offset;
    u32 kind;
    u32 native;
} MapEntry;

typedef struct {
    const u8 *file;
    u32 size;
    u8 *out;
    u32 used;
    int bad;
    u32 bad_offset;
    MapEntry *map;
    u32 map_cap;
    u32 map_used;
} Pack;

static int in_file(Pack *p, u32 offset, u32 len) {
    if ((u64)offset + len > p->size) {
        if (!p->bad) {
            p->bad_offset = offset;
        }
        p->bad = 1;
        return 0;
    }
    return 1;
}

static MapEntry *map_slot(Pack *p, u32 offset, u32 kind) {
    u32 i = ((offset * 2654435761u) ^ (kind * 40503u)) & (p->map_cap - 1);
    while (p->map[i].native != 0) {
        if (p->map[i].offset == offset && p->map[i].kind == kind) {
            return &p->map[i];
        }
        i = (i + 1) & (p->map_cap - 1);
    }
    return &p->map[i];
}

static u32 map_get(Pack *p, u32 offset, u32 kind) {
    MapEntry *e = map_slot(p, offset, kind);
    return e->native != 0 ? e->native - 1 : NONE;
}

static void map_put(Pack *p, u32 offset, u32 kind, u32 native) {
    MapEntry *e = map_slot(p, offset, kind);
    e->offset = offset;
    e->kind = kind;
    e->native = native + 1;
    if (++p->map_used * 2 > p->map_cap) {
        MapEntry *old = p->map;
        u32 cap = p->map_cap;
        u32 i;
        p->map_cap = cap * 2;
        p->map = calloc(p->map_cap, sizeof(MapEntry));
        for (i = 0; i < cap; i++) {
            if (old[i].native != 0) {
                *map_slot(p, old[i].offset, old[i].kind) = old[i];
            }
        }
        free(old);
    }
}

static u32 reserve(Pack *p, u32 len, u32 align) {
    u32 off = (p->used + align - 1) & ~(align - 1);
    p->used = off + len;
    if (p->out != NULL) {
        memset(p->out + off, 0, len);
    }
    return off;
}

static void w16(Pack *p, u32 off, u16 v) {
    if (p->out != NULL) {
        memcpy(p->out + off, &v, 2);
    }
}

static void w32(Pack *p, u32 off, u32 v) {
    if (p->out != NULL) {
        memcpy(p->out + off, &v, 4);
    }
}

static void wbytes(Pack *p, u32 off, const u8 *src, u32 len) {
    if (p->out != NULL) {
        memcpy(p->out + off, src, len);
    }
}

static void wptr(Pack *p, u32 off, u32 target) {
    if (p->out != NULL) {
        void *v = target == NONE ? NULL : p->out + target;
        memcpy(p->out + off, &v, sizeof(void *));
    }
}

static void wuptr(Pack *p, u32 off, u32 target) {
    if (p->out != NULL) {
        uintptr_t v = target == NONE ? 0 : (uintptr_t)(p->out + target);
        memcpy(p->out + off, &v, sizeof(v));
    }
}

static void wword(Pack *p, u32 off, uintptr_t v) {
    if (p->out != NULL) {
        memcpy(p->out + off, &v, sizeof(v));
    }
}

static void words(Pack *p, u32 dst, u32 src, u32 count) {
    u32 i;
    for (i = 0; i < count; i++) {
        w32(p, dst + i * 4, be32(p->file + src + i * 4));
    }
}

static u32 node(Pack *p, u32 fo);
static u32 mesh(Pack *p, u32 fo);

static u32 link_node(Pack *p, u32 fo) {
    return fo == 0 ? NONE : node(p, fo);
}

static u32 link_mesh(Pack *p, u32 fo) {
    return fo == 0 ? NONE : mesh(p, fo);
}

static u32 node(Pack *p, u32 fo) {
    u32 n = map_get(p, fo, K_NODE);
    const u8 *s;
    if (n != NONE) {
        return n;
    }
    if (!in_file(p, fo, 0x84)) {
        return NONE;
    }
    s = p->file + fo;
    n = reserve(p, sizeof(struct meshdef0), 8);
    map_put(p, fo, K_NODE, n);
    wptr(p, n + offsetof(struct meshdef0, inner.next_meshdef0_pointer), link_node(p, be32(s + 0x00)));
    wptr(p, n + offsetof(struct meshdef0, inner.prev_meshdef0_pointer), link_node(p, be32(s + 0x04)));
    wptr(p, n + offsetof(struct meshdef0, inner.parent), link_node(p, be32(s + 0x08)));
    wptr(p, n + offsetof(struct meshdef0, inner.firstChild), link_node(p, be32(s + 0x0C)));
    wptr(p, n + offsetof(struct meshdef0, inner.meshdef1_pointer), link_mesh(p, be32(s + 0x10)));
    words(p, n + offsetof(struct meshdef0, inner.two_floats), fo + 0x14, 2);
    words(p, n + offsetof(struct meshdef0, inner.mtx), fo + 0x1C, 12);
    words(p, n + offsetof(struct meshdef0, flags), fo + 0x4C, 1);
    words(p, n + offsetof(struct meshdef0, somevector0), fo + 0x50, 3);
    words(p, n + offsetof(struct meshdef0, somevector1), fo + 0x5C, 3);
    words(p, n + offsetof(struct meshdef0, somequat0), fo + 0x68, 4);
    words(p, n + offsetof(struct meshdef0, somevector2), fo + 0x78, 3);
    return n;
}

typedef struct {
    u32 at;
    int kind;
} Region;

static void face_bytes(Pack *p, u32 dst, u32 fo, u32 len) {
    u32 sd = be32(p->file + fo + 4);
    Region r[5];
    int n = 0;
    int i;
    int j;
    u32 k;
    r[n].at = ((sd >> 18) & 0x3F) * 4;
    r[n++].kind = 2;
    r[n].at = ((sd >> 12) & 0x3F) * 4;
    r[n++].kind = 1;
    r[n].at = ((sd >> 6) & 0x3F) * 4;
    r[n].kind = (be32(p->file + fo) & 0x40) == 0 && r[n].at == r[1].at ? 1 : 2;
    n++;
    r[n].at = (sd & 0x3F) * 4;
    r[n++].kind = 4;
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (r[j].at < r[i].at) {
                Region t = r[i];
                r[i] = r[j];
                r[j] = t;
            }
        }
    }
    wbytes(p, dst, p->file + fo, len);
    words(p, dst, fo, len < 12 ? len / 4 : 3);
    for (i = 0; i < n; i++) {
        u32 start = r[i].at;
        u32 end = len;
        if (start < 12 || start >= len) {
            continue;
        }
        for (j = i + 1; j < n; j++) {
            if (r[j].at > start && r[j].at < end) {
                end = r[j].at;
                break;
            }
        }
        if (r[i].kind == 2) {
            for (k = start; k + 2 <= end; k += 2) {
                w16(p, dst + k, be16(p->file + fo + k));
            }
        } else if (r[i].kind == 4) {
            for (k = start; k + 4 <= end; k += 4) {
                w32(p, dst + k, be32(p->file + fo + k));
            }
        }
    }
}

static u32 faces(Pack *p, u32 fo, u32 count) {
    u32 at = fo;
    u32 total = 0;
    u32 dst;
    u32 i;
    for (i = 0; i < count; i++) {
        u32 len;
        if (!in_file(p, at, 12)) {
            return NONE;
        }
        len = ((be32(p->file + at + 4) >> 24) & 0x3F) * 4;
        if (len < 12 || !in_file(p, at, len)) {
            if (!p->bad) {
                p->bad_offset = at;
            }
            p->bad = 1;
            return NONE;
        }
        at += len;
        total += len;
    }
    dst = reserve(p, total ? total : 4, 4);
    at = fo;
    for (i = 0; i < count; i++) {
        u32 len = ((be32(p->file + at + 4) >> 24) & 0x3F) * 4;
        face_bytes(p, dst + (at - fo), at, len);
        at += len;
    }
    return dst;
}

static u32 facegroup(Pack *p, u32 fo) {
    u32 g;
    const u8 *s;
    u32 next;
    if (fo == 0) {
        return NONE;
    }
    g = map_get(p, fo, K_FACEGROUP);
    if (g != NONE) {
        return g;
    }
    if (!in_file(p, fo, 0x10)) {
        return NONE;
    }
    s = p->file + fo;
    g = reserve(p, sizeof(struct facegroup), 8);
    map_put(p, fo, K_FACEGROUP, g);
    w32(p, g + offsetof(struct facegroup, face_count), be32(s + 0x0C));
    wptr(p, g + offsetof(struct facegroup, face_offset), be32(s + 0x08) == 0 ? NONE : faces(p, be32(s + 0x08), be32(s + 0x0C)));
    next = facegroup(p, be32(s + 0x00));
    wptr(p, g + offsetof(struct facegroup, next_facegroup), next);
    wptr(p, g + offsetof(struct facegroup, prev_facegroup), facegroup(p, be32(s + 0x04)));
    return g;
}

static u32 vertices(Pack *p, u32 fo, u32 count) {
    u32 v;
    u32 i;
    if (fo == 0) {
        return NONE;
    }
    v = map_get(p, fo, K_VERTS);
    if (v != NONE) {
        return v;
    }
    if (count == 0) {
        count = 1;
    }
    if (!in_file(p, fo, count * 8)) {
        return NONE;
    }
    v = reserve(p, count * 8, 8);
    map_put(p, fo, K_VERTS, v);
    for (i = 0; i < count * 4; i++) {
        w16(p, v + i * 2, be16(p->file + fo + i * 2));
    }
    return v;
}

static u32 mesh(Pack *p, u32 fo) {
    u32 m = map_get(p, fo, K_MESH);
    const u8 *s;
    u32 start;
    int i;
    if (m != NONE) {
        return m;
    }
    if (fo < 4 || !in_file(p, fo, 0x5C)) {
        if (fo < 4) {
            p->bad = 1;
            p->bad_offset = fo;
        }
        return NONE;
    }
    s = p->file + fo;
    start = reserve(p, 8, 8);
    m = reserve(p, sizeof(struct meshdef1), 8);
    (void)start;
    map_put(p, fo, K_MESH, m);
    w32(p, m + offsetof(struct meshdef1, flags), be32(s + 0x0C));
    wword(p, m + offsetof(struct meshdef1, unk10), be32(s + 0x10));
    words(p, m + offsetof(struct meshdef1, vertex_counts), fo + 0x14, 2);
    words(p, m + offsetof(struct meshdef1, some_float), fo + 0x1C, 1);
    words(p, m + offsetof(struct meshdef1, unk2C), fo + 0x2C, 2);
    wptr(p, m + offsetof(struct meshdef1, facegroup_pointer), facegroup(p, be32(s + 0x20)));
    w32(p, m - 4, p->used - m);
    for (i = 0; i < 2; i++) {
        wptr(p, m + offsetof(struct meshdef1, vertex_pointers) + i * sizeof(void *),
             vertices(p, be32(s + 0x24 + i * 4), be32(s + 0x14 + i * 4)));
    }
    wuptr(p, m + offsetof(struct meshdef1, sourceMesh), link_mesh(p, be32(s + 0x08)));
    wptr(p, m + offsetof(struct meshdef1, next_meshdef1_pointer), link_mesh(p, be32(s + 0x00)));
    wptr(p, m + offsetof(struct meshdef1, prev_meshdef1_pointer), link_mesh(p, be32(s + 0x04)));
    return m;
}

static u32 prelude0(Pack *p, u32 fo) {
    u32 n;
    u32 count;
    u32 i;
    if (fo == 0) {
        return NONE;
    }
    n = map_get(p, fo, K_PRELUDE0);
    if (n != NONE) {
        return n;
    }
    if (!in_file(p, fo, 4)) {
        return NONE;
    }
    count = be16(p->file + fo);
    if (!in_file(p, fo, 4 + count * 8)) {
        return NONE;
    }
    n = reserve(p, offsetof(struct meshdef0_prelude, ents) + (count ? count : 1) * sizeof(struct meshdef0_prelude_entry), 8);
    map_put(p, fo, K_PRELUDE0, n);
    w16(p, n, (u16)count);
    w16(p, n + 2, be16(p->file + fo + 2));
    for (i = 0; i < count; i++) {
        u32 e = n + offsetof(struct meshdef0_prelude, ents) + i * sizeof(struct meshdef0_prelude_entry);
        w32(p, e + offsetof(struct meshdef0_prelude_entry, flags), be32(p->file + fo + 4 + i * 8));
        wptr(p, e + offsetof(struct meshdef0_prelude_entry, meshdef0_offset), link_node(p, be32(p->file + fo + 8 + i * 8)));
    }
    return n;
}

static u32 prelude1(Pack *p, u32 fo) {
    u32 n;
    u32 groups;
    u32 entries = 0;
    u32 g;
    u32 i;
    if (fo == 0) {
        return NONE;
    }
    n = map_get(p, fo, K_PRELUDE1);
    if (n != NONE) {
        return n;
    }
    if (!in_file(p, fo, 4)) {
        return NONE;
    }
    groups = be16(p->file + fo);
    for (g = 0; g < groups; g++) {
        for (;;) {
            if (!in_file(p, fo + 4 + entries * 4, 4)) {
                return NONE;
            }
            if (be32(p->file + fo + 4 + entries * 4) == 0) {
                entries++;
                break;
            }
            entries++;
        }
    }
    n = reserve(p, offsetof(struct meshdef1_prelude, meshdef1_offsets_mostly) + (entries + 1) * sizeof(uintptr_t), 8);
    map_put(p, fo, K_PRELUDE1, n);
    w16(p, n, (u16)groups);
    w16(p, n + 2, be16(p->file + fo + 2));
    for (i = 0; i < entries; i++) {
        wuptr(p, n + offsetof(struct meshdef1_prelude, meshdef1_offsets_mostly) + i * sizeof(uintptr_t),
              link_mesh(p, be32(p->file + fo + 4 + i * 4)));
    }
    return n;
}

static u32 excl(Pack *p, u32 fo) {
    u32 n;
    u32 count = 0;
    u32 i;
    n = map_get(p, fo, K_EXCL);
    if (n != NONE) {
        return n;
    }
    if (fo != 0) {
        for (;;) {
            if (!in_file(p, fo + count * 12, 12)) {
                return NONE;
            }
            if (be32(p->file + fo + count * 12) == 0) {
                break;
            }
            count++;
        }
    }
    n = reserve(p, (count + 1) * sizeof(struct UnkMeshExcludeEntryNative), 8);
    map_put(p, fo, K_EXCL, n);
    for (i = 0; i < count; i++) {
        u32 e = n + i * sizeof(struct UnkMeshExcludeEntryNative);
        wptr(p, e + offsetof(struct UnkMeshExcludeEntryNative, mesh), mesh(p, be32(p->file + fo + i * 12)));
        wbytes(p, e + offsetof(struct UnkMeshExcludeEntryNative, name0), p->file + fo + i * 12 + 4, 8);
    }
    return n;
}

static void swap_words_in_raw(Pack *p, u32 raw, u32 fo, u32 count) {
    u32 i;
    for (i = 0; i < count; i++) {
        w32(p, raw + fo + i * 4, be32(p->file + fo + i * 4));
    }
}

static void raw_tables(Pack *p, u32 raw, u32 attach, u32 coll) {
    u32 at = attach;
    while (attach != 0 && at + 8 <= p->size && p->file[at] != 0) {
        u32 count = p->file[at + 7];
        if (at + 8 + count * 36 > p->size) {
            break;
        }
        swap_words_in_raw(p, raw, at + 8, count * 9);
        at += 8 + count * 36;
    }
    at = coll;
    while (coll != 0 && at + 0x1C <= p->size) {
        swap_words_in_raw(p, raw, at + 4, 6);
        if (p->file[at + 1] == 0xFF) {
            break;
        }
        at += 0x1C;
    }
}

static void pack(Pack *p) {
    u32 count = be16(p->file);
    u32 head;
    u32 raw;
    u32 i;
    u32 lod;
    p->map_cap = 1024;
    p->map_used = 0;
    p->map = calloc(p->map_cap, sizeof(MapEntry));
    p->used = 0;
    head = reserve(p, offsetof(struct Rs64HobFile, objects) + (count ? count : 1) * sizeof(struct object_entry), 8);
    raw = NONE;
    w16(p, head, (u16)count);
    if (!in_file(p, 8, count * 0x74)) {
        free(p->map);
        return;
    }
    for (i = 0; i < count; i++) {
        const u8 *s = p->file + 8 + i * 0x74;
        u32 o = head + offsetof(struct Rs64HobFile, objects) + i * sizeof(struct object_entry);
        wbytes(p, o + offsetof(struct object_entry, object_name), s, 16);
        wptr(p, o + offsetof(struct object_entry, meshdef0), link_node(p, be32(s + 0x10)));
        wptr(p, o + offsetof(struct object_entry, meshdef0_prelude_offset), prelude0(p, be32(s + 0x14)));
        for (lod = 0; lod < 4; lod++) {
            wptr(p, o + offsetof(struct object_entry, offs.hdr.meshdef1_prelude_offsets) + lod * sizeof(void *),
                 prelude1(p, be32(s + 0x18 + lod * 4)));
        }
        wuptr(p, o + offsetof(struct object_entry, offs.hdr.namedEntryTables) + sizeof(uintptr_t), excl(p, be32(s + 0x2C)));
        words(p, o + offsetof(struct object_entry, afloat), (u32)(s - p->file) + 0x34, 1);
        w16(p, o + offsetof(struct object_entry, ashort), be16(s + 0x38));
        w16(p, o + offsetof(struct object_entry, bshort), be16(s + 0x3A));
        words(p, o + offsetof(struct object_entry, afloat_list), (u32)(s - p->file) + 0x3C, 7);
        words(p, o + offsetof(struct object_entry, bfloat_list), (u32)(s - p->file) + 0x5C, 6);
    }
    raw = reserve(p, p->size, 8);
    wbytes(p, raw, p->file, p->size);
    for (i = 0; i < count; i++) {
        const u8 *s = p->file + 8 + i * 0x74;
        u32 o = head + offsetof(struct Rs64HobFile, objects) + i * sizeof(struct object_entry);
        u32 t0 = be32(s + 0x28);
        u32 t2 = be32(s + 0x30);
        u32 coll = be32(s + 0x58);
        wuptr(p, o + offsetof(struct object_entry, offs.hdr.namedEntryTables), raw + (t0 < p->size ? t0 : 0));
        wuptr(p, o + offsetof(struct object_entry, offs.hdr.namedEntryTables) + 2 * sizeof(uintptr_t),
              raw + (t2 < p->size ? t2 : 0));
        wuptr(p, o + offsetof(struct object_entry, header_end_offset), raw + (coll < p->size ? coll : 0));
        raw_tables(p, raw, t2 < p->size ? t2 : 0, coll < p->size ? coll : 0);
    }
    w32(p, head + offsetof(struct Rs64HobFile, size), p->used - 4);
    free(p->map);
}

struct Rs64HobFile *rs64_hob_load(const u8 *file, u32 size, u16 heap_flags) {
    Pack p;
    u32 total;
    if (size < 8) {
        return NULL;
    }
    memset(&p, 0, sizeof(p));
    p.file = file;
    p.size = size;
    pack(&p);
    if (p.bad) {
        fprintf(stderr, "rs64: HOB has an offset past its end at 0x%X (size 0x%X)\n", p.bad_offset, size);
        return NULL;
    }
    total = p.used;
    p.out = rs_malloc(total, heap_flags);
    if (p.out == NULL) {
        return NULL;
    }
    rs64_mesh_forget(p.out, total);
    pack(&p);
    if (p.used != total) {
        fprintf(stderr, "rs64: HOB layout changed between passes\n");
        return NULL;
    }
    asset_trace("hob size 0x%X native 0x%X objects %u\n", size, total, be16(file));
    rs64_buildings_loaded(((struct Rs64HobFile *)p.out)->objects, be16(file));
    rs64_ships_loaded(((struct Rs64HobFile *)p.out)->objects, be16(file));
    rs64_people_loaded(((struct Rs64HobFile *)p.out)->objects, be16(file));
    return (struct Rs64HobFile *)p.out;
}
