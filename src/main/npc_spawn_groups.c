// Particle emitters. An emitter is an NPC (particleEmitterNpcHandler, state ParticleEmitter, spawned from a 0x80-byte
// NpcCtxInit template by spawnParticleEmitter) that spawns sprite particles into gParticlePool (128 entries of 0x6C,
// part_spr / part_pal frames), moves them under its force fields (wind and attractors, addEmitterForceField) and
// links them for drawing (updateEmitterParticles). It can follow an NPC (attachEmitterToNpc) or be placed
// (setEmitterPosition). Entry points: allocAndInitParticlePool, initEmitterTemplate, spawnParticleEmitter.
#include "rs64_native.h"
#include <stdint.h>
#include <stddef.h>
#include "common.h"

#include "PR/ultratypes.h"

typedef struct {
    f32 posX;
    s32 posY;
    f32 posZ;
    s32 velX, velY, velZ;
    f32 radiusSq, pull;
    u8 isAttractor;
} EmitterForceField;

void *gParticlePool;
s16 gParticleFreeHead;
u8 D_main_bss_80130BD8[8];
EmitterForceField gBurstEmitterAttractor;
u8 *gParticlePalette;
u8 *gParticleSprites;

#include "main/npc_slots.h"
#include "main/npc_spawn_groups.h"
#include "main/random_numbers.h"
#include "main/main_heap.h"
#include "main/display_list_builder.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/matrix_frame_math.h"
#include "main/lookup_tables_asset_load.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/asset_subchunk_loading.h"
#include "PR/os.h"
#include "main/main_game_loop.h"

#define PO(o) ((o) < 0x34 ? (o) : (o) == 0x34 ? 0x38 : (o) == 0x38 ? 0x40 : (o) + 0xC)
typedef struct { s16 prev; s16 next; u8 pad[PO(0x6C) - 4]; } PartCell;

void allocAndInitParticlePool(void) {
    PartCell *p;
    s32 i;
    u8 *pal;

    p = rs_malloc(0x80 * sizeof(PartCell), 0);
    gParticlePool = p;
    i = 0;
    do {
        p[i].prev = i != 0 ? i - 1 : -1;
        p[i].next = i != 0x7f ? i + 1 : -1;
        i++;
    } while (i < 0x80);
    gParticleFreeHead = 0;
    gParticleSprites = (void *)loadAssetAndIterateSubchunks("part_spr", 0, 0, 0, 0);
    gParticlePalette = load_asset("part_pal");
    i = 0;
    do {
        pal = (u8 *)(i * 4 + (s32)gParticlePalette);
        i++;
        pal[3] = pal[0x200];
    } while (i < 0x80);
}

typedef struct { s32 a, b, c; } BurstV3w;

typedef struct BurstNode {
    struct BurstNode *a;
    struct BurstNode *b;
} BurstNode;

/* A float that is also cleared as a word. */
typedef union {
    f32 f;
    s32 bits;
} BurstWord;

typedef struct {
    f32 cullRadius;
    f32 posX;
    f32 posY;
    f32 posZ;
    u8 pad10[0x10];
    s32 fwdX;
    s32 fwdY;
    s32 fwdZ;
    u8 pad2C[0x14];
    f32 spawnRate;
    f32 spawnRateJitter;
    f32 spawnRateDecay;
    u8 pad4C[0x28];
    u16 particleLimit;
    u8 pad76[2];
    s32 w78;
    u16 flags;
    u8 pad7E[2];
    BurstNode drawLink;
    intptr_t w88;
    intptr_t w8C;
    void *p90;
    s32 w94;
    u8 pad98[4];
    u8 mtx[0x30];
    intptr_t wCC;
    intptr_t wD0;
    intptr_t wD4;
    s32 wD8;
    intptr_t wDC;
    s32 wE0;
    s32 wE4;
    u8 padE8[4];
    void *particleList;
    intptr_t padF0[2];
    u32 padF8;
    s32 padFC;
    void *pad100[10];
    BurstWord spawnAccum;
    BurstWord elapsed;
    u16 particleHead;
    u8 pad132[2];
    void *forceFields[3];
    u16 followRef;
    u8 pad142[2];
    f32 followOffset[3];
    f32 inheritVel[3]; /* 0x150: x, y, z offset added to each spawned particle */
    f32 inheritScale;
    u8 finished;
} ParticleEmitter;

void updateEmitterParticles(u8 *, f32, f32 *, void *, void *);

s32 particleEmitterNpcHandler(struct NpcContext *self, u16 msgId, void *msgData) {
    ParticleEmitter *s = self->ctx;
    f32 drift[3];
    f32 offset[3];
    u8 mtx[0x30];
    u8 *followFrame;
    u16 followed;
    f32 one;
    f32 i;
    f32 t;
    void *renderMsg; /* Matching artifact: copy of msgData for the case 4 tail. */
    BurstNode *head;

    switch (msgId) {
    case 1:
        s = rs_malloc(sizeof(*s), 0);
        self->ctx = s;
        zmemcpy(s, msgData, 0x80);
        s->particleHead = 0xFFFF;
        s->followRef = 0xFFFF;
        s->spawnAccum.bits = 0;
        s->elapsed.bits = 0;
        s->forceFields[0] = NULL;
        s->finished = 0;
        s->w8C = 0;
        s->w88 = 0;
        s->drawLink.b = 0;
        s->drawLink.a = 0;
        s->p90 = &s->wCC;
        s->w94 = 0;
        s->wD4 = 0;
        s->wD0 = 0;
        s->wCC = 0;
        s->wDC = 0;
        s->wE4 = 0;
        s->wE0 = 0;
        s->particleList = 0;
        s->followOffset[0] = s->followOffset[1] = s->followOffset[2] = 0.0f;
        s->inheritVel[0] = s->inheritVel[1] = s->inheritVel[2] = 0.0f;
        s->wD8 = s->w78 | 0x40000000;
        resetMeshFrameStamp((struct meshdef1 *)&s->wCC);
        linkNpcIntoChain(gNpcCategoryHeads[10], self);
        break;
    case 2:
        destroyNpcSlotChain(s->followRef);
        if (s->particleHead != 0xFFFF) {
            drift[0] = drift[1] = drift[2] = 0.0f;
            updateEmitterParticles((u8 *)s, 10000.0f, drift, NULL, NULL);
        }
        break;
    case 3:
        if (s->finished != 0) {
            s->spawnAccum.f = 0.0f;
            if (s->particleHead == 0xFFFF) {
                destroyNpcSlotByIndex(self->slot);
            }
        } else {
            s->spawnAccum.f = s->spawnAccum.f + *(f32 *)msgData * (s->spawnRate + s->spawnRateJitter * (f32)((s16)rand() % 100) / 100.0f);
        }
        s->elapsed.f = s->elapsed.f + *(f32 *)msgData;
        break;
    case 4:
        renderMsg = msgData;
        drift[0] = drift[1] = drift[2] = 0.0f;
        if (s->followRef != 0xFFFF && 0.0f < s->elapsed.f) {
            followed = getNextNpcIndexInChain(s->followRef);
            if (followed != 0xFFFF) {
                followFrame = getNpcFrame(followed);
                one = 1.0f;
                buildMat34FromFrame((f32 (*)[3])mtx, (f32 (*)[3])followFrame, one);
                transformVec3ByMat34((f32 (*)[3])mtx, s->followOffset, drift);
                drift[0] = drift[0] - s->posX;
                s->posX = s->posX + drift[0];
                drift[1] = drift[1] - s->posY;
                s->posY = s->posY + drift[1];
                drift[2] = drift[2] - s->posZ;
                s->posZ = s->posZ + drift[2];
                s->inheritVel[0] = drift[0] / s->elapsed.f * s->inheritScale;
                s->inheritVel[1] = drift[1] / s->elapsed.f * s->inheritScale;
                s->inheritVel[2] = drift[2] / s->elapsed.f * s->inheritScale;
                if ((s->flags & 2) && one < s->spawnAccum.f) {
                    *(BurstV3w *)&s->fwdX = *(BurstV3w *)(followFrame + 0xC);
                    vec3Cross((f32 *)s->pad2C, (f32 *)(followFrame + 0xC), (f32 *)(followFrame + 0x18));
                }
            } else {
                s->finished = 1;
            }
        }
        drift[0] = -drift[0] * 0.25f;
        drift[1] = -drift[1] * 0.25f;
        drift[2] = -drift[2] * 0.25f;
        if (1.0f <= s->spawnAccum.f) {
            for (i = 1.0f; i <= s->spawnAccum.f; i += 1.0f) {
                t = i / s->spawnAccum.f + -1.0f;
                offset[0] = drift[0] * t;
                offset[1] = drift[1] * t;
                offset[2] = drift[2] * t;
                spawnEmitterParticle((u8 *)s, s->inheritVel, &s->particleHead, offset);
                if (s->particleLimit != 0) {
                    s->particleLimit = s->particleLimit - 1;
                    if (s->particleLimit == 0) {
                        s->finished = 1;
                        break;
                    }
                }
            }
            s->spawnAccum.f = s->spawnAccum.f - (i - 1.0f);
        }
        s->spawnRate = s->spawnRate - s->spawnRateDecay * s->elapsed.f;
        if (s->spawnRate < 0.0f) {
            s->finished = 1;
        }
        s->particleList = 0;
        updateEmitterParticles((u8 *)s, s->elapsed.f, drift, &s->particleList, renderMsg);
        s->elapsed.f = 0.0f;
        if (s->particleList != 0) {
            buildScaleMat34((f32 (*)[3])s->mtx, 0.25f, 0.25f, 0.25f);
            buildTranslationMat34((f32 (*)[3])s->mtx, s->posX, s->posY, s->posZ);
            if (isSphereInViewFrustum(*(void **)renderMsg, 0, &s->posX, s->cullRadius, 0) & 0xFF) {
                head = **(BurstNode ***)renderMsg;
                s->drawLink.a = head;
                if (head != NULL) {
                    head->b = &s->drawLink;
                }
                s->drawLink.b = NULL;
                **(BurstNode ***)renderMsg = &s->drawLink;
            }
        }
        break;
    case 0x1000:
        *(void **)msgData = s;
        break;
    }
    return 1;
}

extern s32 gNpcNextOpenSlot;
typedef struct { u8 b0, b1, b2, b3; } SfW4;
typedef struct { s32 a, b, c; } SfV3;

u16 spawnEmitterParticle(u8 *emitter, f32 *velOffset, void *listHead, f32 *basePos) {
    u8 *s;
    u16 id;
    f32 axis[3];
    f32 quatA[4];
    f32 quatB[4];
    f32 rot[4];
    void *childMsg[4];
    u16 nextFree;
    f32 ft;
    f32 speedScale;
    f32 scale;
    s16 ri;
    u16 animRate;

    id = (u16)gParticleFreeHead;
    if (id == 0xFFFF) {
        return 0xFFFF;
    }
    if ((*(u16 *)(emitter + 0x7C) & 0x40) && gNpcNextOpenSlot < 4) {
        return 0xFFFF;
    }
    {
        s = (u8 *)gParticlePool + (u16)id * sizeof(PartCell);
        nextFree = *(u16 *)(s + 2);
        gParticleFreeHead = nextFree;
        if (nextFree != 0xFFFF) {
            *(u16 *)((u8 *)gParticlePool + (u16)gParticleFreeHead * sizeof(PartCell)) = 0xFFFF;
        }
        if (listHead != 0) {
            *(u16 *)(s + 2) = *(u16 *)listHead;
            if (*(u16 *)(s + 2) != 0xFFFF) {
                *(u16 *)((u8 *)gParticlePool + *(u16 *)(s + 2) * sizeof(PartCell)) = id;
            }
            *(u16 *)(s + 0) = 0xFFFF;
            *(u16 *)listHead = id;
        }
        *(u16 *)(s + 0x20) = *(u16 *)(emitter + 0x7C);
        if (*(f32 *)(emitter + 0x38) != 0.0f) {
            vec3Cross(axis, (f32 *)(emitter + 0x20), (f32 *)(emitter + 0x2C));
            quatFromAxisAngleSafe(quatA, axis, (f32)(s16)((s16)rand() % 360));
            rotateVec3ByQuat(quatA, (f32 *)(emitter + 0x20), axis);
            ri = (s16)rand() % 100;
            ft = *(f32 *)(emitter + 0x38);
            ft *= (f32)ri;
            ft /= 100.0f;
            *(f32 *)(s + 4) = ft * axis[0] + basePos[0];
            *(f32 *)(s + 8) = ft * axis[1] + basePos[1];
            ft *= axis[2];
            ft += basePos[2];
            *(f32 *)(s + 0xC) = ft;
        } else {
            *(SfV3 *)(s + 4) = *(SfV3 *)basePos;
        }
        if (*(s16 *)(emitter + 0x3C) != 0) {
            quatFromAxisAngle(quatA, (f32 *)(emitter + 0x20), (f32)((s16)((rand() & 0xFFFF) % (s16)*(u16 *)(emitter + 0x3C)) - (s16)*(u16 *)(emitter + 0x3C) / 2));
        } else {
            quatFromCardinalAxis(quatA, 0, 0);
        }
        if (*(s16 *)(emitter + 0x3E) != 0) {
            quatFromAxisAngle(quatB, (f32 *)(emitter + 0x2C), (f32)((s16)((rand() & 0xFFFF) % (s16)*(u16 *)(emitter + 0x3E)) - (s16)*(u16 *)(emitter + 0x3E) / 2));
        } else {
            quatFromCardinalAxis(quatB, 0, 0);
        }
        quatMultiply(quatA, quatB, rot);
        if (*(f32 *)(emitter + 0x1C) != 0.0f) {
            speedScale = ((*(f32 *)(emitter + 0x1C) * (f32)(s16)((s16)rand() % 100)) / 100.0f + 1.0f) - *(f32 *)(emitter + 0x1C) * 0.5f;
            rotateVec3ByQuat(rot, (f32 *)(emitter + 0x10), axis);
            *(f32 *)(s + 0x10) = axis[0] * speedScale;
            *(f32 *)(s + 0x14) = axis[1] * speedScale;
            *(f32 *)(s + 0x18) = axis[2] * speedScale;
        } else {
            rotateVec3ByQuat(rot, (f32 *)(emitter + 0x10), (f32 *)(s + 0x10));
        }
        /* Only the x term is NULL-checked, as in the target. The only caller (particleEmitterNpcHandler)
         * passes s->inheritVel (an f32[3]), so velOffset is never NULL. */
        if (velOffset != 0) {
            *(f32 *)(s + 0x10) = *(f32 *)(s + 0x10) + velOffset[0];
        }
        *(f32 *)(s + 0x14) = *(f32 *)(s + 0x14) + velOffset[1];
        *(f32 *)(s + 0x18) = *(f32 *)(s + 0x18) + velOffset[2];
        ft = *(f32 *)(emitter + 0x4C) + (*(f32 *)(emitter + 0x50) * (f32)(s16)((s16)rand() % 100)) / 100.0f;
        *(f32 *)(s + 0x1C) = ft;
        if (*(u16 *)(emitter + 0x7C) & 0x40) {
            *(f32 *)(s + 0x28) = ft;
            childMsg[0] = emitter;
            childMsg[1] = s;
            childMsg[2] = 0;
            childMsg[3] = 0;
            *(u16 *)(s + 0x24) = spawnNpcOfType((npc_update)rs64_fn_ptr(*(u32 *)(emitter + 0x60)), childMsg, (*(u16 *)(emitter + 0x7C) & 0x80) ? 2 : 1, 0xF);
            *(u16 *)(s + 0x26) = createNpcReference(0xFFFF, *(u16 *)(s + 0x24));
        } else {
            *(u16 *)(s + PO(0x44)) = 0;
            if (*(u16 *)(emitter + 0x7C) & 8) {
                *(u16 *)(s + PO(0x44)) |= rand() & 0x1C00;
            }
            *(s32 *)(s + PO(0x64)) = *(s32 *)(emitter + 0x64);
            if (*(u8 *)(emitter + 0x6C) >= 2) {
                *(u16 *)(s + 0x24) = *(u8 *)(emitter + 0x6C) << 8;
                if (*(u16 *)(emitter + 0x7C) & 0x30) {
                    animRate = (u32)(f32)*(u16 *)(emitter + 0x6E);
                } else {
                    animRate = (u32)((f32)*(u16 *)(s + 0x24) / *(f32 *)(s + 0x1C));
                }
                *(u16 *)(s + 0x28) = animRate;
            } else {
                *(u16 *)(s + 0x24) = 0x100;
                *(u16 *)(s + 0x28) = 0;
            }
            *(u16 *)(s + 0x26) = 0;
            *(u16 *)(s + PO(0x46)) = *(u16 *)(uintptr_t)*(u32 *)(s + PO(0x64));
            *(s32 *)(s + PO(0x68)) = *(s32 *)(emitter + 0x68);
            if (*(u8 *)(emitter + 0x6D) != 0) {
                *(u16 *)(s + 0x2A) = *(u8 *)(emitter + 0x6D) << 8;
                *(s16 *)(s + 0x2E) = (u32)((f32)*(u16 *)(s + 0x2A) / *(f32 *)(s + 0x1C));
                *(u16 *)(s + PO(0x44)) |= 0x200;
                *(SfW4 *)(s + PO(0x60)) = *(SfW4 *)(uintptr_t)*(u32 *)(s + PO(0x68));
                *(u16 *)(s + 0x2C) = 0;
            } else {
                *(u16 *)(s + 0x2A) = 0x100;
                *(u16 *)(s + 0x2E) = 0;
                *(u16 *)(s + 0x2C) = 0;
            }
            scale = (f32)*(u16 *)(emitter + 0x70) * 0.00390625f;
            *(f32 *)(s + PO(0x58)) = scale;
            *(f32 *)(s + PO(0x54)) = scale;
            if (*(u16 *)(emitter + 0x72) != 0 && *(u16 *)(emitter + 0x72) != *(u16 *)(emitter + 0x70)) {
                *(s16 *)(s + 0x30) = (s32)((f32)(*(u16 *)(emitter + 0x72) - *(u16 *)(emitter + 0x70)) / *(f32 *)(s + 0x1C));
            } else {
                *(s16 *)(s + 0x30) = 0;
            }
            if (*(u16 *)(emitter + 0x7C) & 1) {
                *(u16 *)(s + PO(0x44)) |= 0x100;
            }
        }
        return id;
    }
}

#include "fp_asm_helpers.h"
#define F(p, o) (*(f32 *)((u8 *)(p) + (o)))
#define H(p, o) (*(u16 *)((u8 *)(p) + (o)))
void updateEmitterParticles(u8 *emitter, f32 dt, f32 *drift, void *drawList, void *renderMsg) {
    u8 **kids = (u8 **)(emitter + offsetof(ParticleEmitter, forceFields));
    f32 sx, sy, sz;
    f32 drag = F(emitter, 0x54);
    u16 i;
    f32 wind[3];
    u16 cur;
    u8 *part;
    u16 next;

    /* cur and next double as the first loop's index and active-child count */
    sx = sy = sz = 0.0f;
    cur = next = 0;
    if (kids[0] != NULL) {
        for (; kids[cur] != NULL; cur++) {
            u8 *k = kids[cur];
            if (*(u8 *)(k + 0x20) == 0) {
                sx += F(k, 0xC);
                sy += F(k, 0x10);
                sz += F(k, 0x14);
            } else {
                next++;
            }
        }
    }
    wind[0] = sx * dt;
    wind[1] = sy * dt;
    wind[2] = sz * dt;
    if (next == 0) {
        kids = NULL;
    }
    for (cur = H(emitter, offsetof(ParticleEmitter, particleHead)); cur != 0xFFFF; cur = next) {
        part = (u8 *)gParticlePool + cur * sizeof(PartCell);
        F(part, 0x1C) -= dt;
        next = H(part, 2);
        if (F(part, 0x1C) < 0.0f || ((H(part, 0x20) & 0x40) && getNextNpcIndexInChain(H(part, 0x26)) == 0xFFFF)) {
            if (H(part, 0x20) & 0x40) {
                if (getNextNpcIndexInChain(H(part, 0x26)) != 0xFFFF) {
                    destroyNpcSlotByIndex(H(part, 0x24));
                }
                destroyNpcSlotChain(H(part, 0x26));
            }
            if (H(part, 0) != 0xFFFF) {
                H((u8 *)gParticlePool + H(part, 0) * sizeof(PartCell), 2) = next;
                if (next != 0xFFFF) {
                    H((u8 *)gParticlePool + next * sizeof(PartCell), 0) = H(part, 0);
                }
            } else {
                H(emitter, offsetof(ParticleEmitter, particleHead)) = next;
                if (next != 0xFFFF) {
                    H((u8 *)gParticlePool + next * sizeof(PartCell), 0) = 0xFFFF;
                }
            }
            H(part, 2) = (u16)gParticleFreeHead;
            if ((u16)gParticleFreeHead == 0xFFFF) {
                H(part, 0) = 0xFFFF;
            } else {
                H((u8 *)gParticlePool + (u16)gParticleFreeHead * sizeof(PartCell), 0) = cur;
                H(part, 0) = 0xFFFF;
            }
            gParticleFreeHead = cur;
            continue;
        }
        {
            f32 t;
            /* i doubles as the frame-counter snapshot */

            sx = wind[0];
            sy = wind[1];
            sz = wind[2];

            if (kids != NULL) {
                for (i = 0; kids[i] != NULL; i++) {
                    u8 *k = kids[i];
                    if (*(u8 *)(k + 0x20) != 0) {
                        f32 px, cx, kx, py, cy, ky, pz, cz, kz;
                        f32 sq0, sq1, d2, r2;

                        px = F(part, 4);
                        cx = F(emitter, 4);
                        kx = F(k, 0);
                        t = px + cx - kx;
                        sq0 = t * t;
                        py = F(part, 8);
                        cy = F(emitter, 8);
                        ky = F(k, 4);
                        t = py + cy - ky;
                        sq1 = t * t;
                        pz = F(part, 0xC);
                        cz = F(emitter, 0xC);
                        kz = F(k, 8);
                        t = pz + cz - kz;
                        d2 = sq0 + sq1 + t * t;
                        r2 = F(k, 0x18);
                        if (d2 < r2) {
                            /* d2 is reused for the weight and t for the pull factor */
                            f32 d = sqrtfAsm(d2);
                            d2 = (1.0f - d2 / r2) * dt;
                            t = F(k, 0x1C) * d2 / d;
                            if (t != 0.0f) {
                                sx += (kx - px - cx) * t;
                                sy += (ky - py - cy) * t;
                                sz += (kz - pz - cz) * t;
                            }
                            sx += F(k, 0xC) * d2;
                            sy += F(k, 0x10) * d2;
                            sz += F(k, 0x14) * d2;
                        }
                    }
                }
            }
            F(part, 0x10) += sx;
            sx = F(part, 0x10) * dt;
            F(part, 0x14) += sy;
            sy = F(part, 0x14) * dt;
            F(part, 0x18) += sz;
            sz = F(part, 0x18) * dt;
            if (drag != 0.0f) {
                sx -= sx * drag;
                sy -= sy * drag;
                sz -= sz * drag;
            }
            F(part, 4) += sx + drift[0];
            F(part, 8) += sy + drift[1];
            F(part, 0xC) += sz + drift[2];
            if (H(part, 0x20) & 0x40) {
                if (getNextNpcIndexInChain(H(part, 0x26)) != 0xFFFF) {
                    void *st[4];
                    st[0] = emitter;
                    st[1] = part;
                    *(f32 *)&st[2] = dt;
                    st[3] = renderMsg;
                    slotDispatcherIter(H(part, 0x24), 4, st);
                }
                continue;
            }
            *(s16 *)(part + PO(0x3C)) = (s32)(F(part, 4) * 256.0f * 4.0f);
            *(s16 *)(part + PO(0x3E)) = (s32)(F(part, 8) * 256.0f * 4.0f);
            *(s16 *)(part + PO(0x40)) = (s32)(F(part, 0xC) * 256.0f * 4.0f);
            i = H(part, 0x26) & 0xFF00;
            H(part, 0x26) = (u32)((f32)H(part, 0x26) + (f32)H(part, 0x28) * dt);
            if ((H(part, 0x26) & 0xFF00) != i) {
                if (H(part, 0x26) >= H(part, 0x24)) {
                    if (H(part, 0x20) & 0x10) {
                        H(part, 0x26) = H(part, 0x24) - 0x100;
                        H(part, 0x28) = 0;
                    } else {
                        H(part, 0x26) = H(part, 0x26) - H(part, 0x24);
                    }
                }
                H(part, PO(0x46)) = ((u16 *)(uintptr_t)*(u32 *)(part + PO(0x64)))[H(part, 0x26) >> 8];
            }
            i = H(part, 0x2C) & 0xFF00;
            H(part, 0x2C) = (u32)((f32)H(part, 0x2C) + (f32)H(part, 0x2E) * dt);
            if ((H(part, 0x2C) & 0xFF00) != i) {
                *(SfW4 *)(part + PO(0x60)) = ((SfW4 *)(uintptr_t)*(u32 *)(part + PO(0x68)))[H(part, 0x2C) >> 8];
            }
            F(part, PO(0x54)) += (f32)*(s16 *)(part + 0x30) * 0.00390625f * dt;
            if (F(part, PO(0x54)) < 0.0001f) {
                F(part, PO(0x54)) = 0.0001f;
            }
            F(part, PO(0x58)) = F(part, PO(0x54));
            if (drawList != NULL) {
                BurstNode **head = (BurstNode **)drawList;
                BurstNode *n = *head;
                *(BurstNode **)(part + PO(0x34)) = n;
                if (n != NULL) {
                    n->b = (BurstNode *)(part + PO(0x34));
                }
                *(void **)(part + PO(0x38)) = NULL;
                *head = (BurstNode *)(part + PO(0x34));
            }
        }
    }
}
#undef F
#undef H

typedef struct {
    s32 a, b, c;
} NpcV3w;

typedef struct NpcCtxInit {
    f32 cullRadius;
    NpcV3w pos;
    f32 velX, velY, velZ, speedJitter;
    s32 fwdX, fwdY;
    f32 fwdZ;
    f32 side[3];
    f32 posJitter;
    s16 spreadAngleFwd, spreadAngleSide;
    f32 spawnRate, spawnRateJitter, spawnRateDecay, lifetime, lifetimeJitter, drag, f58, f5C;
    s32 childHandler;
    s32 spriteFrames;
    s32 paletteFrames;
    u8 spriteFrameCount, paletteFrameCount;
    u8 pad6E[2];
    s16 scaleStart, scaleEnd, particleLimit, h76;
    s32 w78;
    s16 flags;
} NpcCtxInit;

struct UnkTargetVec3Words {
    s32 v[3];
};

struct EmitterFollowView {
    u8 pad000[offsetof(ParticleEmitter, followRef)];
    u16 followRef;
    u8 pad142[2];
    struct UnkTargetVec3Words followOffset;
    u8 pad150[0xC];
    f32 inheritScale;
};
_Static_assert(offsetof(struct EmitterFollowView, inheritScale) == offsetof(ParticleEmitter, inheritScale), "EmitterFollowView inheritScale");

static inline void initEmitterTemplateInl(NpcCtxInit *self, u8 *tf) {
    f32 c10, c2, c1, c07, c5, zero;
    s32 sprites;

    self->pos = *(NpcV3w *)tf;
    *(NpcV3w *)&self->fwdX = *(NpcV3w *)(tf + 0xC);
    vec3Cross(self->side, (f32 *)(tf + 0xC), (f32 *)(tf + 0x18));
    sprites = (s32)gParticleSprites;
    zero = 0.0f;
    c10 = 10.0f;
    c2 = 2.0f;
    c1 = 1.0f;
    c07 = 0.7f;
    c5 = 5.0f;
    self->velZ = zero;
    self->velY = zero;
    self->velX = zero;
    self->speedJitter = zero;
    self->posJitter = zero;
    self->spreadAngleSide = 0;
    self->spreadAngleFwd = 0;
    self->spawnRateJitter = zero;
    self->spawnRateDecay = zero;
    self->lifetimeJitter = zero;
    self->drag = zero;
    self->paletteFrames = 0;
    self->spriteFrameCount = 0;
    self->scaleStart = 0xC;
    self->paletteFrameCount = 0;
    self->scaleEnd = 0;
    self->particleLimit = 0;
    self->flags = 1;
    self->w78 = 0;
    self->spawnRate = c10;
    self->lifetime = c2;
    self->f58 = c1;
    self->f5C = c07;
    self->spriteFrames = sprites;
    self->cullRadius = c5;
}


/* Inlined copy of attachEmitterToNpc (defined below); spawnRandomBurstNpc inlines its body. */
static inline void attachEmitterToNpcInl(u16 emitter, u16 npc, struct UnkTargetVec3Words *offset, f32 inheritScaleArg) {
    struct EmitterFollowView *ctx = NULL;

    if (emitter != 0xFFFF && npc != 0xFFFF) {
        slotDispatcherIter(emitter, 0x1000, (UNIDENTIFIED_TYPE *)&ctx);
        if (ctx != NULL) {
            if (ctx->followRef == 0xFFFF) {
                ctx->followRef = createNpcReference(emitter, npc);
            }
            if (offset != NULL) {
                ctx->followOffset = *offset;
            }
            ctx->inheritScale = inheritScaleArg;
        }
    }
}

void spawnRandomBurstNpc(u16 npc) {
    NpcCtxInit tmpl;
    u8 *ctx;
    /* needed to match: the key's address taken up front puts its lui after the 0xFFFF compare constant */
    u16 *key = &gPlayers[0].inner.npcSlot;
    u16 id;

    ctx = getNpcFrame(npc);
    if (ctx != NULL) {
        initEmitterTemplateInl(&tmpl, ctx);
        tmpl.cullRadius = 5.0f;
        tmpl.spriteFrames = (s32)gParticleSprites;
        tmpl.spriteFrameCount = 6;
        tmpl.paletteFrames = (s32)gParticlePalette;
        tmpl.paletteFrameCount = 0x10;
        tmpl.scaleStart = 0x19;
        tmpl.scaleEnd = 0x100;
        tmpl.f58 = 1.0f;
        tmpl.velY = -1.0f;
        tmpl.spreadAngleFwd = 0x168;
        tmpl.flags |= 2;
        id = spawnNpcOfType(particleEmitterNpcHandler, &tmpl, 4, 15);
        gBurstEmitterAttractor.isAttractor = 1;
        gBurstEmitterAttractor.posY = 0;
        gBurstEmitterAttractor.velX = 0;
        gBurstEmitterAttractor.velY = 0;
        gBurstEmitterAttractor.velZ = 0;
        gBurstEmitterAttractor.pull = 1.0f;
        gBurstEmitterAttractor.posX = 113.0f;
        gBurstEmitterAttractor.posZ = 115.0f;
        gBurstEmitterAttractor.radiusSq = 128.0f;
        /* struct view: the in_struct load depends on the stores above, so it stays last as in the target */
        attachEmitterToNpcInl(id, ((struct { u16 v; } *)key)->v, NULL, 0.0f);
    }
}


void freeParticlePool(void) {
    rs_free(gParticlePool);
    rs_free(gParticleSprites);
    rs_free(gParticlePalette);
}

void initEmitterTemplate(NpcCtxInit *self, u8 *tf, s32 unused UNUSED) {
    /* Matching artifact: the constants need named locals, loaded together before the stores. */
    f32 c10;
    f32 c2;
    f32 c1;
    f32 c07;
    f32 c5;
    f32 zero;
    s32 sprites;

    if (tf != NULL) {
        self->pos = *(NpcV3w *)tf;
        *(NpcV3w *)&self->fwdX = *(NpcV3w *)(tf + 0xC);
        vec3Cross(self->side, (f32 *)(tf + 0xC), (f32 *)(tf + 0x18));
    } else {
        f32 one = 1.0f;

        self->fwdX = 0;
        self->fwdY = 0;
        self->side[1] = 0.0f;
        self->side[2] = 0.0f;
        self->fwdZ = one;
        self->side[0] = one;
    }
    sprites = (s32)gParticleSprites;
    zero = 0.0f;
    c10 = 10.0f;
    c2 = 2.0f;
    c1 = 1.0f;
    c07 = 0.7f;
    c5 = 5.0f;
    self->scaleStart = 0xC;
    self->spreadAngleSide = 0;
    self->spreadAngleFwd = 0;
    self->paletteFrames = 0;
    self->spriteFrameCount = 0;
    self->paletteFrameCount = 0;
    self->scaleEnd = 0;
    self->particleLimit = 0;
    self->flags = 1;
    self->w78 = 0;
    self->velZ = zero;
    self->velY = zero;
    self->velX = zero;
    self->speedJitter = zero;
    self->posJitter = zero;
    self->spawnRate = c10;
    self->spawnRateJitter = zero;
    self->spawnRateDecay = zero;
    self->lifetime = c2;
    self->lifetimeJitter = zero;
    self->drag = zero;
    self->f58 = c1;
    self->f5C = c07;
    self->spriteFrames = sprites;
    self->cullRadius = c5;
}

u16 spawnParticleEmitter(void *tmpl) {
    return spawnNpcOfType(particleEmitterNpcHandler, tmpl, 4, 15);
}

void destroyNpcSlotByIndexU16(u16 slot) {
    destroyNpcSlotByIndex(slot);
}

struct EmitterForceFieldView {
    u8 pad000[offsetof(ParticleEmitter, forceFields)];
    void *forceFields[3];
};

void addEmitterForceField(u16 emitter, void *field) {
    struct EmitterForceFieldView *ctx = NULL;
    s32 i;

    if (emitter != 0xFFFF) {
        slotDispatcherIter(emitter, 0x1000, (UNIDENTIFIED_TYPE *)&ctx);
        if (ctx != NULL) {
            for (i = 0; i < 2; i++) {
                if (ctx->forceFields[i] == NULL) {
                    ctx->forceFields[i] = field;
                    ctx->forceFields[i + 1] = NULL;
                    return;
                }
            }
        }
    }
}

void attachEmitterToNpc(u16 emitter, u16 npc, struct UnkTargetVec3Words *offset, f32 inheritScaleArg) {
    struct EmitterFollowView *ctx = NULL;

    if (emitter != 0xFFFF && npc != 0xFFFF) {
        slotDispatcherIter(emitter, 0x1000, (UNIDENTIFIED_TYPE *)&ctx);
        if (ctx != NULL) {
            if (ctx->followRef == 0xFFFF) {
                ctx->followRef = createNpcReference(emitter, npc);
            }
            if (offset != NULL) {
                ctx->followOffset = *offset;
            }
            ctx->inheritScale = inheritScaleArg;
        }
    }
}

struct UnkNpcVec3Words {
    s32 v[3];
};

struct EmitterPositionView {
    u8 pad0[4];
    struct UnkNpcVec3Words pos;
};

void setEmitterPosition(u16 emitter, Vec3f pos) {
    struct EmitterPositionView *ctx = NULL;

    if (emitter != 0xFFFF) {
        slotDispatcherIter(emitter, 0x1000, (UNIDENTIFIED_TYPE *)&ctx);
        if (ctx != NULL) {
            ctx->pos = *(struct UnkNpcVec3Words *)pos;
        }
    }
}

void *resolveNpcContextByIndex(u16 slot) {
    void *ctx = NULL;

    if (slot != 0xFFFF) {
        slotDispatcherIter(slot, 0x1000, (UNIDENTIFIED_TYPE *)&ctx);
        if (ctx != NULL) {
            return ctx;
        }
    }
    return NULL;
}

INCLUDE_ASM("asm/nonmatchings/main/npc_spawn_groups", fake_func_80041EEC);

/* Garbage words in the alignment padding after the last literal. */
const u32 D_main_8003A4C8[2] = { 0x00220821, 0x8C30A770 };
