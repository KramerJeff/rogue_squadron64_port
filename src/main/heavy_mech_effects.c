// Detached mesh parts: heavyMechSubEffectNpcHandler unlinks a named node from an NPC's mesh (spawnHeavyMechSubEffect,
// called by the destruction effects in explosion_effects.c and world_devastator.c) and flies it as a tumbling
// piece that bounces on the terrain. setRandomPartLaunch fills that spawn template with a random launch.
// Also: concatChildTransformAlongChain (a node's matrix composed up its parent chain), setRandomFacingDirection, and
// initWaterSprayEffectAndSfx, the level-start hook that loads the sfx/glow/trail data and the water spray particles.
#include "common.h"

#include <stddef.h>
#include <stdint.h>

#include "main/heavy_mech_effects.h"
#include "main/npc_slots.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "main/math_vec_trig.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"

typedef struct HmNode {
    struct HmNode *next;
    struct HmNode *prev;
    struct HmNode *parent;
    struct HmNode *child;
    u8 pad10[offsetof(struct meshdef0_inner, mtx) - offsetof(struct meshdef0_inner, meshdef1_pointer)];
    f32 m[12];
} HmNode;

struct HeavyMechPartState {
    u16 ownerRef;
    u8 pad02[2];
    u32 node;
    f32 frame[9];
    f32 velocity[3];
    f32 accelY;
    f32 bounce;
    f32 timer;
    f32 rest[12];
    f32 pivot[3];
    f32 spinAxis[3];
    f32 spinRate;
    f32 airTime;
};

_Static_assert(offsetof(struct HeavyMechPartState, frame) == 0x8, "frame");
_Static_assert(offsetof(struct HeavyMechPartState, velocity) == 0x2C, "velocity");
_Static_assert(offsetof(struct HeavyMechPartState, accelY) == 0x38, "accelY");
_Static_assert(offsetof(struct HeavyMechPartState, rest) == 0x44, "rest");
_Static_assert(offsetof(struct HeavyMechPartState, pivot) == 0x74, "pivot");
_Static_assert(offsetof(struct HeavyMechPartState, airTime) == 0x90, "airTime");

#define HM_NODE(d) ((HmNode *)(uintptr_t)((struct HeavyMechPartState *)(d))->node)

typedef struct { f32 x, y, z; } HmV3;

typedef struct {
    u16 id;
    u16 pad;
    f32 pos[3];
} HmMsg;

extern u8 D_main_bss_80138058[];

// d is the effect state block (npc->ctx); HF reads a float field of it by offset. Layout as the code uses it:
// 0x00 NPC reference to the owner, 0x04 the detached mesh node, 0x08 frame (position, two axes), 0x2C velocity,
// 0x38 vertical acceleration, 0x3C bounce factor, 0x40 timer (message 0xF to the owner when it runs out),
// 0x44 the node's rest matrix, 0x74 pivot offset, 0x80 spin axis, 0x8C spin rate, 0x90 time since the last bounce.
#define HF(o) (*(f32 *)(d + (o)))

s32 heavyMechSubEffectNpcHandler(struct NpcContext *npc, u16 msg, void *arg) {
    HmV3 dir;
    // The union reproduces the stack slot shared by the three cases (c3/ce padding places their members).
    union {
        f32 tmp[2][12];
        struct {
            f32 buf[10];
            f32 q[4];
            HmMsg m;
        } c3;
        struct {
            u8 pad[0x38];
            f32 p[3];
        } ce;
    } u;
    f32 worldMtx[12];
    u8 *d = (u8 *)npc->ctx;

    switch (msg) {
    case 1: {
        u8 *restMtx = d + 0x44;
        s32 tmpIdx;
        HmNode *node;
        HmNode *parent;
        HmNode *n;
        f32 one;
        f32 z;
        f32 (*tmpMtx)[12];
        void *src;
        void *dst;

        tmpIdx = 0;
        ((struct HeavyMechPartState *)d)->node = (u32)(uintptr_t)findMeshInstanceNodeByName(
            (struct UnkHmtOwner *)getNpcContextByIndex(((struct HeavyMechPartTmpl *)arg)->ownerSlot)->mesh,
            ((struct HeavyMechPartTmpl *)arg)->name, 0);
        *(u16 *)d = createNpcReference(npc->slot, ((struct HeavyMechPartTmpl *)arg)->ownerSlot);
        node = HM_NODE(d);
        parent = node->parent;
        tmpMtx = u.tmp;
        if (parent == NULL) {
            zmemcpy(restMtx, node->m, 0x30);
        } else {
            src = node->m;
            node = parent;
            do {
                dst = restMtx;
                if (node->parent != NULL) {
                    dst = tmpMtx[++tmpIdx & 1];
                }
                mat3x4Multiply((f32 (*)[3])node->m, (f32 (*)[3])src, (f32 (*)[3])dst);
                src = dst;
            } while ((node = node->parent) != NULL);
        }
        *(HmV3 *)(d + 0x74) = *(HmV3 *)((struct HeavyMechPartTmpl *)arg)->pivot;
        one = 1.0f;
        z = 0.0f;
        HF(0x8) = HF(0x68);
        HF(0xC) = HF(0x6C);
        HF(0x10) = HF(0x70);
        HF(0x68) = -HF(0x74);
        HF(0x6C) = -HF(0x78);
        HF(0x70) = -HF(0x7C);
        *(HmV3 *)(d + 0x2C) = *(HmV3 *)((struct HeavyMechPartTmpl *)arg)->velocity;
        HF(0x1C) = one;
        HF(0x24) = one;
        HF(0x80) = -HF(0x34);
        HF(0x18) = z;
        HF(0x14) = z;
        HF(0x28) = z;
        HF(0x20) = z;
        HF(0x84) = z;
        HF(0x88) = HF(0x2C);
        if (HF(0x80) == z && HF(0x88) == z) {
            HF(0x80) = one;
        }
        normalize_vector((f32 *)(d + 0x80));
        HF(0x8C) = ((struct HeavyMechPartTmpl *)arg)->spinRate;
        HF(0x38) = ((struct HeavyMechPartTmpl *)arg)->accelY;
        HF(0x40) = ((struct HeavyMechPartTmpl *)arg)->timer;
        HF(0x3C) = ((struct HeavyMechPartTmpl *)arg)->bounce;
        HF(0x90) = 0.0f;
        n = HM_NODE(d);
        if (n->prev == NULL) {
            if (n->next != NULL) {
                n->next->prev = NULL;
                HM_NODE(d)->parent->child = HM_NODE(d)->next;
            } else {
                n->parent->child = NULL;
            }
        } else {
            if ((n->prev->next = n->next) != NULL) {
                HM_NODE(d)->next->prev = HM_NODE(d)->prev;
            }
        }
        HM_NODE(d)->parent = NULL;
        n = HM_NODE(d);
        n->next = n->prev = NULL;
        // Stored through a plain pointer: the load of gNpcCategoryHeads[10] below must not move above it.
        npc->frame = (void *)(d + 8);
        linkNpcIntoChain(gNpcCategoryHeads[10], npc);
        slotDispatcherIter(npc->slot, 0xE, 0);
        break;
    }
    case 2:
        destroyNpcSlotChain(*(u16 *)d);
        break;
    case 3: {
        f32 dt = *(f32 *)arg;
        f32 zero;
        f32 groundY;
        f32 dot;
        f32 speed;
        f32 twiceDot;
        f32 timer;
        f32 nextTimer;
        f32 zero2;
        f32 velX;
        f32 axisX;
        f32 airTime;
        f32 velZ;
        u16 target;

        if (getNextNpcIndexInChain(*(u16 *)d) == 0xFFFF) {
            goto destroy;
        }
        if (npc->frame == NULL) {
            break;
        }
        if (HF(0x40) >= 0.0f && (HF(0x40) = HF(0x40) - dt) < 0.0f) {
            target = getNextNpcIndexInChain(*(u16 *)d);
            if (target != 0xFFFF) {
                u.c3.m.id = npc->slot;
                u.c3.m.pos[0] = HF(0x8) + HF(0x74);
                u.c3.m.pos[1] = HF(0xC) + HF(0x78);
                u.c3.m.pos[2] = HF(0x10) + HF(0x7C);
                slotDispatcherIter(target, 0xF, &u.c3.m);
                if (u.c3.m.id == 0xFFFF) {
                    npc->frame = NULL;
                }
            }
            if (npc->frame == NULL) {
                break;
            }
        destroy:
            destroyNpcSlotByIndex(npc->slot);
            break;
        }
        HF(0x90) = HF(0x90) + dt;
        groundY = sampleTerrainHeightAtWorldXz(HF(0x8) + HF(0x74), HF(0x10) + HF(0x7C), D_main_bss_80138058, u.c3.buf);
        zero = 0.0f;
        if (groundY < HF(0xC) + HF(0x78) + zero) {
            speed = vec3NormalizeInto((f32 *)&dir, (f32 *)(d + 0x2C));
            dot = dir.x * u.c3.buf[3] + dir.y * u.c3.buf[4] + dir.z * u.c3.buf[5];
            twiceDot = dot + dot;
            if (zero < twiceDot) {
                if (HF(0x90) < 0.25f) {
                    if (HF(0x2C) * HF(0x2C) + HF(0x34) * HF(0x34) < 0.040000003f) {
                        speed = zero;
                    }
                }
                speed *= HF(0x3C);
                HF(0x90) = 0.0f;
                if (speed < 0.01f) {
                    HF(0x8C) = HF(0x2C) = HF(0x30) = HF(0x34) = HF(0x90);
                } else {
                    timer = HF(0x40);
                    airTime = HF(0x90);
                    if (timer < airTime) {
                        nextTimer = timer + 1.0f;
                        HF(0x40) = nextTimer;
                        if (airTime <= nextTimer) {
                            HF(0x40) = airTime;
                            break;
                        }
                    }
                    HF(0x2C) = (dir.x - twiceDot * u.c3.buf[3]) * speed;
                    HF(0x30) = (dir.y - twiceDot * u.c3.buf[4]) * speed;
                    velZ = (dir.z - twiceDot * u.c3.buf[5]) * speed;
                    zero2 = 0.0f;
                    velX = HF(0x2C);
                    HF(0x84) = zero2;
                    HF(0x88) = velX;
                    axisX = -velZ;
                    HF(0x80) = axisX;
                    HF(0x34) = velZ;
                    if (axisX == zero2 && velX == zero2) {
                        HF(0x80) = 1.0f;
                    }
                    normalize_vector((f32 *)(d + 0x80));
                    HF(0x8C) = HF(0x8C) * HF(0x3C);
                }
            }
        }
        HF(0x8) += HF(0x2C) * dt;
        HF(0xC) += HF(0x30) * dt;
        HF(0x10) += HF(0x34) * dt;
        HF(0x30) += HF(0x38) * dt;
        quatFromAxisAngle(u.c3.q, (f32 *)(d + 0x80), HF(0x8C) * dt);
        dir = *(HmV3 *)(d + 0x14);
        rotateVec3ByQuat(u.c3.q, (f32 *)&dir, (f32 *)(d + 0x14));
        dir = *(HmV3 *)(d + 0x20);
        rotateVec3ByQuat(u.c3.q, (f32 *)&dir, (f32 *)(d + 0x20));
        orthonormalizeFrame((f32 (*)[3])(d + 8));
        break;
    }
    case 0xE: {
        HmNode *mesh = HM_NODE(d);

        buildMat34FromFrame((f32 (*)[3])worldMtx, (f32 (*)[3])(d + 8), 1.0f);
        translateMat34((f32 (*)[3])worldMtx, HF(0x74), HF(0x78), HF(0x7C));
        mat3x4Multiply((f32 (*)[3])worldMtx, (f32 (*)[3])(d + 0x44), (f32 (*)[3])mesh->m);
        if (arg != NULL) {
            u.ce.p[0] = HF(0x8) + HF(0x74);
            u.ce.p[1] = HF(0xC) + HF(0x78);
            u.ce.p[2] = HF(0x10) + HF(0x7C);
            if (isSphereInViewFrustum(*(void **)arg, 0, u.ce.p, 5.0f, 0)) {
                if ((mesh->next = **(HmNode ***)arg) != NULL) {
                    mesh->next->prev = mesh;
                }
                **(HmNode ***)arg = mesh;
            }
        }
        break;
    }
    }
    return 1;
}

struct MeshParentNode {
    u8 pad00[offsetof(struct meshdef0_inner, parent)];
    struct MeshParentNode *parent;
    u8 pad0C[offsetof(struct meshdef0_inner, mtx) - offsetof(struct meshdef0_inner, firstChild)];
    f32 mtx[12];
};

void concatChildTransformAlongChain(struct MeshParentNode *node, f32 *out) {
    f32 tmp[2][12];
    f32 *base;
    s32 n = 0;
    f32 *src;
    f32 *dst;
    f32 *prev;

    if (node->parent == NULL) {
        zmemcpy(out, node->mtx, 0x30);
        return;
    }
    src = node->mtx;
    for (node = node->parent; node != NULL; node = node->parent) {
        base = tmp[0];
        dst = out;
        prev = src;
        if (node->parent != NULL) {
            n++;
            src = base + ((n & 1) * 12);
            dst = src;
        }
        mat3x4Multiply((f32 (*)[3])node->mtx, (f32 (*)[3])prev, (f32 (*)[3])dst);
        src = dst;
    }
}


void initWaterSprayEffectAndSfx(void) {
    loadSfxAsset();
    initWaterSprayParticles();
}


// Same body as setRandomFacingDirection below, which is defined too late to be inlined here.
static inline void setRandomFacingDirectionInline(f32 *dir, s16 maxPitch) {
    f32 m[4][3];

    buildRotationMatrixX(m, (s16)rand() % maxPitch);
    rotateMat34Y(m, (s16)rand());
    dir[0] = -m[0][1];
    dir[1] = -m[1][1];
    dir[2] = -m[2][1];
}

void setRandomPartLaunch(f32 *arg) {
    struct HeavyMechPartTmpl *tmpl = (struct HeavyMechPartTmpl *)arg;

    setRandomFacingDirectionInline(tmpl->velocity, 45);
    tmpl->velocity[0] *= 4.0f;
    tmpl->accelY = 8.0f;
    tmpl->spinRate = 360.0f;
    tmpl->pivot[0] = 0;
    tmpl->bounce = 0.5f;
    tmpl->timer = -2.0f;
    tmpl->velocity[1] *= 4.0f;
    tmpl->pivot[1] = -0.05f;
    tmpl->velocity[2] *= 4.0f;
    tmpl->pivot[2] = 0;
}

s32 heavyMechSubEffectNpcHandler(struct NpcContext *, u16, void *);

u16 spawnHeavyMechSubEffect(struct UnkHeavyMechTemplate *arg, struct UnkHeavyMechSource *src, char *nodeName) {
    struct HeavyMechPartTmpl *tmpl = (struct HeavyMechPartTmpl *)arg;
    struct NpcContext *owner = (struct NpcContext *)src;

    tmpl->ownerSlot = owner->slot;
    tmpl->name = nodeName;
    return spawnNpcOfType(heavyMechSubEffectNpcHandler, tmpl, 2, owner->priority + 1);
}


void setRandomFacingDirection(f32 *dir, s16 maxPitch) {
    f32 m[4][3];

    buildRotationMatrixX(m, (s16)rand() % maxPitch);
    rotateMat34Y(m, (s16)rand());
    dir[0] = -m[0][1];
    dir[1] = -m[1][1];
    dir[2] = -m[2][1];
}

INCLUDE_ASM("asm/nonmatchings/main/heavy_mech_effects", fake_func_80079CD8);
