#ifndef RS64_MESH_COVER_H
#define RS64_MESH_COVER_H

#include <PR/ultratypes.h>

struct meshdef1;

typedef struct {
    u32 flags;
    u32 offsets;
    u16 pad;
    u16 material;
} Rs64CoverFace;

typedef struct Rs64CoverNode {
    const struct Rs64CoverNode *next;
    const Rs64CoverFace *face;
} Rs64CoverNode;

typedef u32 (*Rs64CoverSource)(const struct meshdef1 *mesh, const Rs64CoverNode *faces);

typedef struct {
    u32 covered, left, removed, records;
} Rs64CoverCounts;

void rs64_mesh_forget(const void *from, unsigned int size);
void rs64_mesh_cover_source(Rs64CoverSource source);
void rs64_mesh_cover_counts(Rs64CoverCounts *out);

static inline int rs64_cover_corners(const Rs64CoverFace *face) {
    return (face->flags & 8) ? 4 : 3;
}

static inline const u16 *rs64_cover_places(const Rs64CoverFace *face) {
    return (const u16 *)((const u8 *)face + ((face->offsets >> 16) & 0xFC));
}

static inline const u8 *rs64_cover_colours(const Rs64CoverFace *face) {
    return (const u8 *)face + ((face->offsets >> 10) & 0xFC);
}

static inline const u16 *rs64_cover_normals(const Rs64CoverFace *face) {
    return (const u16 *)((const u8 *)face + ((face->offsets & 0xFC0) >> 4));
}

static inline const void *rs64_cover_picture(const Rs64CoverFace *face) {
    return (const u8 *)face + (face->offsets & 0x3F) * 4;
}

#endif
