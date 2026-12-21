#ifndef MAIN_OBJECT_COLLISION_H
#define MAIN_OBJECT_COLLISION_H

#include "PR/ultratypes.h"
#include "common_types.h"

struct MeshInstance;

/* A named node of a HOB object (the list at object_entry unknown_offsets[0], ended by an empty name). */
struct ObjNamedNode {
    char name[8];   /* 0x00 */
    u8 pad08;
    u8 node;        /* 0x09 */
}; /* size 0x0A */

/* The first hit of a segment against an object: point, surface delta, segment parameter and the node hit. */
struct SegmentSphereHit {
    struct Struct3f pos;        /* 0x00 */
    f32 delta[3];               /* 0x0C */
    f32 t;                      /* 0x18 */
    f32 distance;               /* 0x1C */
    f32 volume;                 /* 0x20 */
    u32 part;                   /* 0x24 */
};

s32  collideSegmentAgainstObjectNodes(struct MeshInstance *obj, struct Struct3f *start, f32 *dir,
                                      struct SegmentSphereHit *out);
s32  findSegmentObjectSphereHit(struct MeshInstance *obj, struct Struct3f *start, f32 *dir,
                                struct SegmentSphereHit *out);
f32  getSegmentSphereEntryT(struct MeshInstance *obj, struct Struct3f *start, f32 *dir);
void transformMeshPartIntoWorld(struct MeshInstance *obj, f32 *out);

#endif
