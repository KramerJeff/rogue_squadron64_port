// Segment-against-object collision for mesh instances (HOB objects). findSegmentObjectSphereHit tests the
// segment start + s * dir against the object's bounding sphere, then, if the object has a shape list, against each
// collision shape (box or vertical cylinder) in collideSegmentAgainstObjectNodes. A hit fills a SegmentSphereHit
// (point, surface normal, segment parameter, distance, shape volume, named node hit).
// Entry points: findSegmentObjectSphereHit, getSegmentSphereEntryT, transformMeshPartIntoWorld.
#include <stdint.h>
#include "common.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/object_collision.h"

#include "fp_asm_helpers.h"

/* One collision shape of a HOB object (the list at object_entry->header_end_offset, ended by node 0xFF). */
struct ObjCollShape {
    u8 type;        /* 0x00: 0 box, 1 vertical cylinder */
    u8 node;        /* 0x01: meshdef0 index whose matrix places the shape; 0xFF ends the list */
    u8 pad02[2];
    f32 min[3];     /* 0x04: box min corner / cylinder base centre */
    f32 max[3];     /* 0x10: box max corner / cylinder height, squared radius */
}; /* size 0x1C */

f32 *intersectSegmentWithObjectSphere(struct MeshInstance *, f32 *, struct Struct3f *, f32 *);

/*
 * World matrix of a mesh instance node: its own matrix composed with every parent's, alternating between the two
 * caller buffers. Inline in the original: the inlined argument gives the target's `(i * 0x4C + obj) + 0xC` node
 * address and the early `&bufs` / `k = 0`.
 * The parent links of an instance's nodes point at other meshdef0_inner entries of the same instance (see
 * instantiateNamedMeshInstance in main/mesh_objects.c); hob.h types them as `struct meshdef0 *`, whose first member is the
 * inner struct, hence the conversions.
 */
static inline f32 (*objNodeWorldMatrix(struct meshdef0_inner *node, f32 (*bufs)[4][3]))[3] {
    s32 k = 0;
    f32 (*src)[3];
    f32 (*tmp)[3];

    if (node->parent == NULL) {
        return node->mtx;
    }
    src = node->mtx;
    node = (struct meshdef0_inner *)node->parent;
    do {
        k++;
        tmp = bufs[k & 1];
        mat3x4Multiply(node->mtx, src, tmp);
        node = (struct meshdef0_inner *)node->parent;
        src = tmp;
    } while (node != NULL);
    return tmp;
}

/*
 * Segment start + s * dir (0 <= s <= 1) against the object's collision shapes (boxes and vertical cylinders, each placed
 * by one node's world matrix). Fills out (if not NULL) with the first hit of the first shape that is hit.
 * x/y/z/w/t are reused for several values each, as in the original (their registers depend on it). This also keeps
 * an original quirk: in the cylinder's cap test y (the top height) is overwritten before the side test reads it.
 */
s32 collideSegmentAgainstObjectNodes(struct MeshInstance *obj, struct Struct3f *start, f32 *dir,
                                     struct SegmentSphereHit *out) {
    f32 bufs[2][4][3];
    f32 a[3];
    f32 b[3];
    s32 curNode;
    s32 face;
    struct ObjCollShape *shape;
    struct ObjNamedNode *names;
    f32 (*m)[3];
    f32 *col;
    f32 x, y, z, w, t;
    f32 tmin, tmax;
    f32 sq;

    curNode = 0;
    m = obj->meshdef0[0].mtx;
    for (shape = (struct ObjCollShape *)obj->object_entry->header_end_offset; shape->node != 0xFF; shape++) {
        if (shape->node != curNode) {
            curNode = shape->node;
            m = objNodeWorldMatrix(&obj->meshdef0[curNode], bufs);
        }
        if (shape->type == 0) {
            transformVec3ByMat34(m, shape->min, a);
            a[0] -= start->x;
            a[1] -= start->y;
            a[2] -= start->z;
            transformVec3ByMat34(m, shape->max, b);
            b[0] -= start->x;
            b[1] -= start->y;
            b[2] -= start->z;

            z = 1.0f / sqrtfAsm(m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0]);
            x = m[0][0] * z;
            y = m[1][0] * z;
            z = z * m[2][0];
            w = x * dir[0] + y * dir[1] + z * dir[2];
            if (w != 0.0f) {
                if (w >= 0.0f) {
                    face = 0;
                    tmin = (x * a[0] + y * a[1] + z * a[2]) / w;
                    tmax = (x * b[0] + y * b[1] + z * b[2]) / w;
                } else {
                    face = 3;
                    tmax = (x * a[0] + y * a[1] + z * a[2]) / w;
                    tmin = (x * b[0] + y * b[1] + z * b[2]) / w;
                }
            } else {
                t = x * a[0] + y * a[1] + z * a[2];
                w = x * b[0] + y * b[1] + z * b[2];
                if (t >= 0.0f && w >= 0.0f) {
                    continue;
                }
                if (t < 0.0f && w < 0.0f) {
                    continue;
                }
                tmax = 10000.0f;
                tmin = -10000.0f;
                if (dir[1] != 0.0f) {
                    face = 1;
                } else {
                    face = 2;
                }
            }

            z = 1.0f / sqrtfAsm(m[0][1] * m[0][1] + m[1][1] * m[1][1] + m[2][1] * m[2][1]);
            x = m[0][1] * z;
            y = m[1][1] * z;
            z = z * m[2][1];
            w = x * dir[0] + y * dir[1] + z * dir[2];
            if (w != 0.0f) {
                if (w >= 0.0f) {
                    t = (x * a[0] + y * a[1] + z * a[2]) / w;
                    if (tmin < t) {
                        tmin = t;
                        face = 1;
                    }
                    w = (x * b[0] + y * b[1] + z * b[2]) / w;
                    if (w < tmax) {
                        tmax = w;
                    }
                } else {
                    t = (x * a[0] + y * a[1] + z * a[2]) / w;
                    if (t < tmax) {
                        tmax = t;
                    }
                    w = (x * b[0] + y * b[1] + z * b[2]) / w;
                    if (tmin < w) {
                        tmin = w;
                        face = 4;
                    }
                }
                if (tmax < tmin) {
                    continue;
                }
            } else {
                t = x * a[0] + y * a[1] + z * a[2];
                w = x * b[0] + y * b[1] + z * b[2];
                if (t >= 0.0f && w >= 0.0f) {
                    continue;
                }
                if (t < 0.0f && w < 0.0f) {
                    continue;
                }
            }

            z = 1.0f / sqrtfAsm(m[0][2] * m[0][2] + m[1][2] * m[1][2] + m[2][2] * m[2][2]);
            x = m[0][2] * z;
            y = m[1][2] * z;
            z = z * m[2][2];
            w = x * dir[0] + y * dir[1] + z * dir[2];
            if (w != 0.0f) {
                if (w >= 0.0f) {
                    t = (x * a[0] + y * a[1] + z * a[2]) / w;
                    if (tmin < t) {
                        tmin = t;
                        face = 2;
                    }
                    w = (x * b[0] + y * b[1] + z * b[2]) / w;
                    if (w < tmax) {
                        tmax = w;
                    }
                } else {
                    t = (x * a[0] + y * a[1] + z * a[2]) / w;
                    if (t < tmax) {
                        tmax = t;
                    }
                    w = (x * b[0] + y * b[1] + z * b[2]) / w;
                    if (tmin < w) {
                        tmin = w;
                        face = 5;
                    }
                }
            } else {
                t = x * a[0] + y * a[1] + z * a[2];
                w = x * b[0] + y * b[1] + z * b[2];
                if (t >= 0.0f && w >= 0.0f) {
                    continue;
                }
                if (t < 0.0f && w < 0.0f) {
                    continue;
                }
            }

            if (!(tmin < tmax)) {
                continue;
            }
            if (!(tmin <= 1.0f)) {
                continue;
            }
            if (!(tmax >= 0.0f)) {
                continue;
            }
            if (out == NULL) {
                return 1;
            }
            if (tmin < 0.0f) {
                tmin = 0.0f;
                vec3NormalizeInto(out->delta, dir);
                out->pos = *start;
                out->distance = tmin;
                out->t = tmin;
            } else {
                // col walks one matrix column (stride 3); a pointer gives the target's `m + face * 4` operand order
                if (face >= 3) {
                    face -= 3;
                    col = &m[0][face];
                    z = -1.0f / sqrtfAsm(col[0] * col[0] + col[3] * col[3] + col[6] * col[6]);
                } else {
                    col = &m[0][face];
                    z = 1.0f / sqrtfAsm(col[0] * col[0] + col[3] * col[3] + col[6] * col[6]);
                }
                col = &m[0][face];
                out->delta[0] = col[0] * z;
                out->delta[1] = col[3] * z;
                out->delta[2] = col[6] * z;
                out->t = tmin;
                out->pos.x = start->x + dir[0] * tmin;
                out->pos.y = start->y + dir[1] * tmin;
                out->pos.z = start->z + dir[2] * tmin;
            }
            out->distance = tmin * sqrtfAsm(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            a[0] = (shape->max[0] - shape->min[0]) * sqrtfAsm(m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0]);
            a[1] = (shape->max[1] - shape->min[1]) * sqrtfAsm(m[0][1] * m[0][1] + m[1][1] * m[1][1] + m[2][1] * m[2][1]);
            a[2] = (shape->max[2] - shape->min[2]) * sqrtfAsm(m[0][2] * m[0][2] + m[1][2] * m[1][2] + m[2][2] * m[2][2]);
            out->volume = a[0] * a[1] * a[2];
        found:
            out->part = 0;
            names = (struct ObjNamedNode *)obj->object_entry->offs.hdr.namedEntryTables[0];
            if (names != NULL) {
                while (names->name[0] != 0) {
                    if (names->node == curNode) {
                        out->part = (u32)(uintptr_t)names;
                        break;
                    }
                    names++;
                }
            }
            return 1;
        }
        if (shape->type != 1) {
            break;
        }
        transformVec3ByMat34(m, shape->min, b);
        a[0] = b[0] - start->x;
        a[1] = b[1] - start->y;
        a[2] = b[2] - start->z;
        // needed to match: the sqrt result goes through y ($f22) before the top height is formed
        y = sqrtfAsm(m[0][1] * m[0][1] + m[1][1] * m[1][1] + m[2][1] * m[2][1]);
        y = a[1] + shape->max[0] * y;
        z = shape->max[1] * (m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0]);
        if (dir[1] != 0.0f) {
            t = a[1] / dir[1];
            w = y / dir[1];
            if (t < w) {
                tmin = t;
                tmax = w;
            } else {
                tmin = w;
                tmax = t;
            }
            if (tmin > 0.0f && tmin < 1.0f) {
                x = a[0] - dir[0] * tmin;
                // needed to match: x * x in its own temporary, ahead of y (sched1 order and register)
                sq = x * x;
                y = a[2] - dir[2] * tmin;
                x = sq + y * y;
                if (x < z) {
                    if (out == NULL) {
                        return 1;
                    }
                    out->t = tmin;
                    out->pos.x = start->x + dir[0] * tmin;
                    out->pos.y = start->y + dir[1] * tmin;
                    out->pos.z = start->z + dir[2] * tmin;
                    out->delta[0] = 0.0f;
                    out->delta[2] = 0.0f;
                    out->delta[1] = (dir[1] < 0.0f) ? -1.0f : 1.0f;
                    out->distance = tmin * sqrtfAsm(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                    goto cylinderVolume;
                }
            }
        } else {
            if (a[1] > 0.0f) {
                continue;
            }
            if (y < 0.0f) {
                continue;
            }
            tmin = -1000.0f;
            tmax = 1000.0f;
        }
        t = a[0] * dir[0] + a[2] * dir[2];
        w = a[0] * a[0] + a[2] * a[2];
        if (w < z && a[1] < 0.0f && y >= 0.0f) {
            if (out == NULL) {
                return 1;
            }
            out->distance = 0.0f;
            out->t = 0.0f;
            out->pos = *start;
            out->delta[0] = a[0];
            out->delta[2] = a[2];
            out->delta[1] = 0.0f;
            normalize_vector(out->delta);
            out->volume = z * 3.1415927f * (y - a[1]);
            goto found;
        }
        if (z < w && t < 0.0f) {
            continue;
        }
        x = dir[0] * dir[0] + dir[2] * dir[2];
        if (x == 0.0f) {
            continue;
        }
        w = (z - w) + t * t / x;
        if (!(w > 0.0f)) {
            continue;
        }
        x = sqrtfAsm(x);
        y = sqrtfAsm(w);
        t = (t / x - y) / x;
        if (!(t >= 0.0f)) {
            continue;
        }
        if (!(t < 1.0f)) {
            continue;
        }
        if (!(tmin < t)) {
            continue;
        }
        if (!(t < tmax)) {
            continue;
        }
        if (out != NULL) {
            out->t = t;
            out->pos.x = start->x + dir[0] * t;
            out->pos.y = start->y + dir[1] * t;
            out->pos.z = start->z + dir[2] * t;
            out->delta[0] = b[0] - out->pos.x;
            out->delta[1] = 0.0f;
            out->delta[2] = b[2] - out->pos.z;
            normalize_vector(out->delta);
            out->distance = t * sqrtfAsm(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        cylinderVolume:
            out->volume = z * 3.1415927f * shape->max[0] * sqrtfAsm(m[0][1] * m[0][1] + m[1][1] * m[1][1] + m[2][1] * m[2][1]);
            goto found;
        }
        return 1;
    }
    return 0;
}

s32 findSegmentObjectSphereHit(struct MeshInstance *obj, struct Struct3f *start, f32 *dir, struct SegmentSphereHit *out) {
    f32 *sphere;
    f32 dx, dy, dz;
    f32 alongSq, along, dirLenSq, chordSq, radius, halfChord;
    f32 dirLen;

    sphere = intersectSegmentWithObjectSphere(obj, &obj->object_entry->afloat_list[3], start, dir);
    if (sphere != NULL) {
        if (obj->object_entry->header_end_offset == 0) {
            if (out != NULL) {
                dx = sphere[0] - start->x;
                dy = sphere[1] - start->y;
                dz = sphere[2] - start->z;
                along = dx * dir[0] + dy * dir[1] + dz * dir[2];
                chordSq = dx * dx + dy * dy + dz * dz;
                dirLenSq = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
                alongSq = along * along;
                chordSq = sphere[3] - chordSq + alongSq / dirLenSq;
                dirLen = sqrtfAsm(dirLenSq);
                halfChord = sqrtfAsm(chordSq);
                along = along / dirLen - halfChord;
                out->t = along / dirLen;
                out->pos.x = start->x + dir[0] * out->t;
                out->pos.y = start->y + dir[1] * out->t;
                out->pos.z = start->z + dir[2] * out->t;
                out->delta[0] = sphere[0] - out->pos.x;
                out->delta[1] = sphere[1] - out->pos.y;
                out->delta[2] = sphere[2] - out->pos.z;
                normalize_vector(out->delta);
                out->distance = sqrtfAsm((dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) * out->t * out->t);
                radius = sqrtfAsm(sphere[3]);
                out->volume = sphere[3] * 4.1887903f * radius;
                out->part = 0;
            }
            return 1;
        }
        if (collideSegmentAgainstObjectNodes(obj, start, dir, out) != 0) {
            return 1;
        }
    }
    return 0;
}

f32 getSegmentSphereEntryT(struct MeshInstance *obj, struct Struct3f *start, f32 *dir) {
    f32 *sphere;
    f32 dx, dy, dz;
    f32 alongSq, along, dirLenSq, chordSq, halfChord;
    f32 dirLen;

    sphere = intersectSegmentWithObjectSphere(obj, &obj->object_entry->afloat_list[3], start, dir);
    if (sphere != NULL) {
        dx = sphere[0] - start->x;
        dy = sphere[1] - start->y;
        dz = sphere[2] - start->z;
        along = dx * dir[0] + dy * dir[1] + dz * dir[2];
        chordSq = dx * dx + dy * dy + dz * dz;
        dirLenSq = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
        alongSq = along * along;
        chordSq = sphere[3] - chordSq + alongSq / dirLenSq;
        dirLen = sqrtfAsm(dirLenSq);
        halfChord = sqrtfAsm(chordSq);
        along = along / dirLen - halfChord;
        return along / dirLen;
    }
    return -1.0f;
}

void transformMeshPartIntoWorld(struct MeshInstance *obj, f32 *out) {
    transformVec3ByMat34(obj->meshdef0[0].mtx, &obj->object_entry->afloat_list[4], out);
}

INCLUDE_ASM("asm/nonmatchings/main/object_collision", fake_func_8006ACA4);

const u32 D_main_8003C8FC = 0x46327180;
