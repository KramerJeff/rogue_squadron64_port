// Helpers shared by the armed NPC actors (AT-AT, AT-ST, turrets, shuttles, wingmen...). Targeting:
// updateActorTargetSelection picks a target in a cone and keeps it as the actor's pending target (struct ActorTargeting at
// actor+0x114), and validateActorTargetLOS / evaluateTargetTrackingVisibility re-check it. Guns: two fire cycles
// (struct ActorGun guns[2] at actor+0x138) set up by initActorGun and ticked by
// tickActorGun; checkGunLineOfFire checks the line of fire. Also health (setNpcHealth,
// dealDamageToNpc), detail level, cone/turn math, raycastTerrainAndNpcs and the pipe-delimited name fields.
#include "common.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "mission_stats.h"

#include "main/math_vec_trig.h"
#include "main/terrain_sampling.h"
#include "main/object_collision.h"
/* The header takes the object as s32 (its callers pass it that way); the definition below uses its real type. */
#define updateActorTargetSelection updateActorTargetSelection_hdr
#include "mission_overlay/npc_actor_helpers.h"
#undef updateActorTargetSelection
#include "main/npc_slots.h"
#include "PR/ultratypes.h"
u8 isSphereInViewFrustumN64(void *camera, void *mat, void *center, f32 radius, f32 *outDepth);
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "main/npc_cues_emitters.h"
#include "main/dat_npc_setup.h"
#include "main/dat_file_loading.h"

struct UnkTargetDatItem {
    u8 pad00[6];
    u16 npcSlot;
};

extern s32 gMissionDifficulty;
struct UnkNpcGroupEnt { u8 grp; u8 kind; };
s32 gTargetPlayerChanceByDifficulty[4] = { 20, 40, 60, 80 };
s32 gTargetPlayerAltConeChanceByDifficulty[4] = { 0, 20, 40, 60 };
struct UnkNpcGroupEnt gRaycastNpcCategoryList[8] = {
    { 0, 1 }, { 1, 1 }, { 5, 1 }, { 6, 0 }, { 7, 1 }, { 8, 0 }, { 9, 1 }, { 0xFF, 1 },
};

u16 getPlayerNpcSlot(s32 playerIdx);

/* updateActorTargetSelection keeps these two results unmasked in a register (no andi after the call), so its
   original saw them returning s32 rather than the u16 that npc_slots.h declares. */
#define findActiveNpcInSlotChainS32 ((s32 (*)(u16, struct findActiveNpcInSlotChain_arg1 *))findActiveNpcInSlotChain)
#define revalidateNpcSlotIteratorS32 ((s32 (*)(struct findActiveNpcInSlotChain_arg1 *))revalidateNpcSlotIterator)

static inline void releasePendingChildInline(struct ActorTargeting *p) {
    if (p->hasTarget == 1 && p->targetIdx != 0xFFFF) {
        if (findActiveNpcInSlotChain(p->targetChain, NULL) != 0xFFFF) {
            unregisterAndFreeNpcSlot(p->targetLink, getNpcContextByIndex(p->targetLink));
        }
        p->targetIdx = 0xFFFF;
        p->targetLink = 0xFFFF;
        p->hasTarget = 0;
    }
}

static inline s32 attachPendingChildInline(struct ActorTargeting *p, u16 idx) {
    if (idx != 0xFFFF) {
        p->targetLink = linkNpcIntoChain(p->targetChain, getNpcContextByIndex(idx));
        if (p->targetLink != 0xFFFF) {
            p->targetIdx = idx;
            p->hasTarget = 1;
            return 1;
        }
        p->targetIdx = 0xFFFF;
        p->hasTarget = 0;
    }
    return 0;
}

static inline s32 isTargetInConeInline(Mat4x3 from, f32 range, f32 cone, Vec3f to, f32 *dist) {
    Vec3f v;

    v[0] = to[0] - from[0][0];
    v[1] = to[1] - from[0][1];
    v[2] = to[2] - from[0][2];
    if (range * range < v[0] * v[0] + v[2] * v[2] || vec3Dot(from[1], v) / (vec3Length(from[1]) * vec3Length(v)) < cone) {
        return 0;
    }
    *dist = vec3Length(v);
    return 1;
}

u8 updateActorTargetSelection(struct ActorObject *obj, s32 mode, s32 alt, f32 dt) {
    struct findActiveNpcInSlotChain_arg1 iter;
    u16 categories[8]; /* only 4 used; the frame has room for 8 */
    f32 dist;
    struct ActorTargeting *p = &obj->targeting;
    struct UnkTargetDatItem *item;
    s32 categoryCount;
    s32 k;
    s32 idx;
    u16 cur;
    u16 best;
    f32 bestDist;
    f32 range;
    f32 cone;
    u8 skipPick;
    u8 picked;
    s32 tryPlayer;
    s32 useAltCone;

    if (p->enabled == 0) {
        return 0;
    }
    p->retargetTimer -= dt;
    if (p->retargetTimer > 0.0f) {
        return 0;
    }
    p->retargetTimer = 1.0f;
    if (p->forcedTargetName != NULL) {
        item = getLevelDatItemByName(p->forcedTargetName);
        if (item != NULL && item->npcSlot != 0xFFFF && !(getNpcContextByIndex(item->npcSlot)->flags & 0x10)) {
            releasePendingChildInline(p);
            if (attachPendingChildInline(p, item->npcSlot) == 1) {
                return 1;
            }
        }
    }
    if (p->modeOverride != 6) {
        mode = p->modeOverride;
    }
    if (p->altModeOverride != 6) {
        alt = p->altModeOverride;
    }
retry:
    do {
        categoryCount = 1; // needed to match: the extra loop depth gives categoryCount a saved register ahead of obj
    } while (0);
    skipPick = 0;
    picked = 0;
    switch (mode) {
        /* Modes 7-10 set the flags and fall through into modes 0-3, so cases 8, 9 and 10 begin alike but are not
           duplicates (the target has a separate jump-table entry and fall-through for each). */
        case 7:
            picked = 1;
        case 0:
            categories[0] = 1;
            skipPick = 1;
            break;
        case 8:
            skipPick = 1;
            picked = 1;
        case 1:
            if (obj->detailLevel == 1) {
                categories[0] = 9;
            } else {
                categories[0] = 7;
            }
            break;
        case 9:
            skipPick = 1;
            picked = 1;
        case 2:
            if (obj->detailLevel == 1) {
                categories[0] = 0;
            } else {
                categories[0] = 5;
            }
            break;
        case 10:
            skipPick = 1;
            picked = 1;
        case 3:
            if (obj->detailLevel == 1) {
                categories[0] = 8;
            } else {
                categories[0] = 6;
            }
            break;
        case 5:
            if (obj->detailLevel == 1) {
                categories[0] = 12;
            } else {
                categories[0] = 13;
            }
            break;
        case 4:
            categoryCount = 4;
            if (obj->detailLevel == 1) {
                categories[0] = 12;
                categories[2] = 9;
                categories[1] = 0;
                categories[3] = 8;
            } else {
                categories[0] = 13;
                categories[1] = 5;
                categories[2] = 7;
                categories[3] = 6;
            }
            break;
        case 6:
            releasePendingChildInline(p);
            return 0;
    }
    best = 0xFFFF;
    bestDist = 0.0f;
    k = 0;
    if (categoryCount != 0) {
        do {
            for (idx = findActiveNpcInSlotChainS32(gNpcCategoryHeads[categories[k]], &iter); (u16)idx != 0xFFFF;
                 idx = revalidateNpcSlotIteratorS32(&iter)) {
                cur = idx;
                if (getNpcContextByIndex(cur)->flags & 0x10) {
                    break;
                }
                if (picked && getNpcDetailLevelByIndex(cur) != 0) {
                    continue;
                }
                if (isTargetInConeInline(getNpcFrame(obj->npcSlot), p->range, p->coneCos, getNpcFrame(cur), &dist) == 1) {
                    if (best == 0xFFFF || dist < bestDist) {
                        bestDist = dist;
                        best = idx;
                    }
                }
            }
        } while (++k < categoryCount);
    }
    if (best == 0xFFFF) {
        if (alt != 6) {
            mode = alt;
            alt = 6;
            goto retry;
        }
        mode = alt;
    }
    if (skipPick == 0 && obj->detailLevel == 1) {
        useAltCone = 0;
        tryPlayer = 0;
        if (best == 0xFFFF || (s16)((s16)rand() % 100) < gTargetPlayerChanceByDifficulty[gMissionDifficulty]) {
            tryPlayer = 1;
        }
        if ((s16)((s16)rand() % 100) < gTargetPlayerAltConeChanceByDifficulty[gMissionDifficulty]) {
            tryPlayer = 1;
            range = p->altRange;
            cone = p->altConeCos;
            useAltCone = 1;
        } else {
            range = p->range;
            cone = p->coneCos;
        }
        if (tryPlayer == 1) {
            for (idx = findActiveNpcInSlotChainS32(gNpcCategoryHeads[1], &iter); (u16)idx != 0xFFFF;
                 idx = revalidateNpcSlotIteratorS32(&iter)) {
                cur = idx;
                if (getNpcContextByIndex(cur)->flags & 0x10) {
                    break;
                }
                if ((u8)isTargetInConeInline(getNpcFrame(obj->npcSlot), range, cone, getNpcFrame(cur), &dist) == 1) {
                    if (useAltCone == 1) {
                        useAltCone = 0;
                        best = 0xFFFF;
                    }
                    if (best == 0xFFFF || dist < bestDist) {
                        bestDist = dist;
                        best = idx;
                        picked = 1;
                    }
                }
            }
        }
    }
    if (best == getPlayerNpcSlot(0) || p->unk23 == 1) {
        p->unk23 = (p->unk23 == 0);
        p->retargetTimer = 5.0f;
    }
    p->pickedTarget = picked;
    releasePendingChildInline(p);
    if (best != 0xFFFF) {
        return attachPendingChildInline(p, best);
    }
    return 0;
}

u8 isPendingChildNpcActive(struct ActorObject *holder) {
    struct ActorTargeting *pending = &holder->targeting;
    u16 idx;
    s32 none;

    if (pending->enabled == 0) {
        return 0;
    }
    if (pending->hasTarget != 0) {
        none = 0xFFFF;
        if (pending->targetChain == 0xFFFF) {
            return 0;
        }
        if (pending->targetLink == none) {
            return 0;
        }
        if (pending->targetIdx == none) {
            return 0;
        }
        idx = findActiveNpcInSlotChain(pending->targetChain, NULL);
        if (idx != none) {
            if (!(getNpcContextByIndex(idx)->flags & 0x10)) {
                return 1;
            }
        }
        if (pending->hasTarget == 1 && pending->targetIdx != none) {
            if (findActiveNpcInSlotChain(pending->targetChain, NULL) != none) {
                unregisterAndFreeNpcSlot(pending->targetLink, getNpcContextByIndex(pending->targetLink));
            }
            pending->targetIdx = none;
            pending->targetLink = none;
            pending->hasTarget = 0;
        }
    }
    return 0;
}

static inline s32 isVectorWithinConeAndRangeInline(Mat4x3 frame, f32 range, f32 cone, Vec3f target) {
    Vec3f delta;
    f32 cosAngle;
    f32 distSqXz;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    distSqXz = ((delta[0] * delta[0]) + (delta[2] * delta[2]));
    if ((range * range) < distSqXz) {
        return 0;
    }
    cosAngle = vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta));
    if (distSqXz < 1.0f && cosAngle >= 0.0f) {
        return 1;
    }
    if (cosAngle < cone) {
        return 0;
    }
    return 1;
}

u8 validateActorTargetLOS(struct ActorObject *actor) {
    struct ActorTargeting *pending = &actor->targeting;
    u16 idx;
    s32 none;

    if (pending->enabled == 0) {
        return 0;
    }
    if (pending->hasTarget != 0) {
        none = 0xFFFF;
        if (pending->targetChain == 0xFFFF) {
            return 0;
        }
        if (pending->targetLink == none) {
            return 0;
        }
        if (pending->targetIdx == none) {
            return 0;
        }
        idx = findActiveNpcInSlotChain(pending->targetChain, NULL);
        if (idx == none || (getNpcContextByIndex(idx)->flags & 0x10)) {
            if (pending->hasTarget == 1 && pending->targetIdx != none) {
                if (findActiveNpcInSlotChain(pending->targetChain, NULL) != none) {
                    unregisterAndFreeNpcSlot(pending->targetLink, getNpcContextByIndex(pending->targetLink));
                }
                pending->targetIdx = none;
                pending->targetLink = none;
                pending->hasTarget = 0;
            }
            return 0;
        }
        return isVectorWithinConeAndRangeInline(getNpcFrame(actor->npcSlot), pending->altRange, pending->altConeCos, getNpcFrame(idx));
    }
    return 0;
}

u8 computeActorAnchorDeltaAfterLOS(struct ActorObject *actor) {
    struct ActorTargeting *pending = &actor->targeting;
    u16 idx;
    s32 none;

    if (pending->enabled == 0) {
        return 0;
    }
    if (pending->hasTarget != 0) {
        none = 0xFFFF;
        if (pending->targetChain == 0xFFFF) {
            return 0;
        }
        if (pending->targetLink == none) {
            return 0;
        }
        if (pending->targetIdx == none) {
            return 0;
        }
        idx = findActiveNpcInSlotChain(pending->targetChain, NULL);
        if (idx == none || (getNpcContextByIndex(idx)->flags & 0x10)) {
            if (pending->hasTarget == 1 && pending->targetIdx != none) {
                if (findActiveNpcInSlotChain(pending->targetChain, NULL) != none) {
                    unregisterAndFreeNpcSlot(pending->targetLink, getNpcContextByIndex(pending->targetLink));
                }
                pending->targetIdx = none;
                pending->targetLink = none;
                pending->hasTarget = 0;
            }
            return 0;
        }
        return isVectorWithinConeAndRangeInline(getNpcFrame(actor->npcSlot), pending->range, actor->targeting.coneCos, getNpcFrame(idx));
    }
    return 0;
}

f32 cosf(f32);

u8 evaluateTargetTrackingVisibility(struct ActorObject *actor, f32 range, f32 coneDeg) {
    struct ActorTargeting *pending = &actor->targeting;
    u16 idx;
    s32 none;

    if (pending->enabled == 0) {
        return 0;
    }
    if (pending->hasTarget != 0) {
        none = 0xFFFF;
        if (pending->targetChain == 0xFFFF) {
            return 0;
        }
        if (pending->targetLink == none) {
            return 0;
        }
        if (pending->targetIdx == none) {
            return 0;
        }
        idx = findActiveNpcInSlotChain(pending->targetChain, NULL);
        if (idx == none || (getNpcContextByIndex(idx)->flags & 0x10)) {
            if (pending->hasTarget == 1 && pending->targetIdx != none) {
                if (findActiveNpcInSlotChain(pending->targetChain, NULL) != none) {
                    unregisterAndFreeNpcSlot(pending->targetLink, getNpcContextByIndex(pending->targetLink));
                }
                pending->targetIdx = none;
                pending->targetLink = none;
                pending->hasTarget = 0;
            }
            return 0;
        }
        return isVectorWithinConeAndRangeInline(getNpcFrame(actor->npcSlot), range * 0.25f, cosf(coneDeg * 0.017453292f), getNpcFrame(idx));
    }
    return 0;
}


f32 fabsf(f32);

#include "fp_asm_helpers.h"

void tickGunFireCycle(struct ActorObject *owner, struct ActorGun *sub, f32 dt, f32 unused UNUSED) {
    if (sub->fireCallback == NULL) {
        return;
    }
    sub->shotTimer -= dt;
    if (!(sub->shotTimer <= 0.0f) && !(sub->barrelDelay > 0.0f)) {
        return;
    }
    if (sub->barrelDelay > 0.0f) {
        sub->barrelDelay -= dt;
        if (sub->barrelDelay <= 0.0f && sub->active != 0) {
            sub->barrelDelay = 0.0f;
            sub->barrelIdx++;
            if (sub->fireCallback(getNpcContextByIndex(owner->npcSlot), sub->barrelIdx) != 0) {
                sub->fireCallback = NULL;
            }
        }
    } else if (sub->active != 0) {
        sub->barrelDelay = 0.0f;
        sub->barrelIdx = 0;
        if (sub->fireCallback(getNpcContextByIndex(owner->npcSlot), 0) != 0) {
            sub->fireCallback = NULL;
        }
        if (++sub->shotCount >= sub->shotsPerBurst) {
            if (sub->burstPause != 0.0f) {
                sub->active = 0;
                sub->shotTimer = sub->burstPause;
                return;
            }
            sub->shotCount = 0;
        }
        sub->shotTimer = sub->burstDuration / sub->shotsPerBurst;
        if (sub->jitter != 0.0f) {
            sub->shotTimer += fabsfAsm((((s16)rand() & 0x7F) - 64.0f) / (64.0f / sub->jitter));
        }
    } else {
        sub->shotTimer = 0.0f;
        sub->active = 1;
        sub->shotCount = 0;
        sub->barrelDelay = 0.0f;
        sub->barrelIdx = 0;
    }
}

void zmemcpy(void *, void *, u32);

static inline void *getObjectMeshTransformOrLocalInline(struct ActorObject *obj, u8 *buf) {
    struct NpcContext *ctx = getNpcContextByIndex(findActiveNpcInSlotChain(obj->targeting.targetChain, NULL));

    if (buf == NULL || ctx->mesh == NULL) {
        return ctx->frame;
    }
    zmemcpy(buf, ctx->frame, 0x30);
    transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, (f32 *)buf);
    return buf;
}

static inline f32 computeTurnVectorTowardTargetInline(Mat4x3 frame, Vec3f target, struct Struct3f *outAxis) {
    Vec3f delta;
    struct Struct3f axis;
    f32 angle;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    angle = acosfApprox(vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta))) * 57.29578f;
    vec3Cross((f32 *)&axis, frame[1], delta);
    if (vec3Length((f32 *)&axis) != 0.0f) {
        normalize_vector((f32 *)&axis);
    }
    *outAxis = axis;
    return angle;
}

void resolveNpcAttachmentPos(struct ActorObject *obj, Mat4x3 frame, f32 speed, f32 maxTurn) {
    Mat4x3 m;
    struct Struct3f v;
    f32 angle;

    predictTargetLeadPosition(frame[0], getObjectMeshTransformOrLocalInline(obj, (u8 *)m), speed, (f32 *)&v);
    *(struct Struct3f *)m[0] = v;
    angle = computeTurnVectorTowardTargetInline(frame, m[0], &v);
    // fabsfAsm, not fabsf: the target loads the 0.1f literal after the abs.s, not up beside the axis struct copy.
    if (fabsfAsm(angle) > 0.1f) {
        Vec4f q;

        if (angle > maxTurn) {
            angle = maxTurn;
        } else if (angle < -maxTurn) {
            angle = -maxTurn;
        }
        quatFromAxisAngleSafe(q, (f32 *)&v, angle);
        rotateVec3ByQuat(q, frame[1], frame[1]);
        rotateVec3ByQuat(q, frame[2], frame[2]);
    }
}

static inline void swapFloatKeyWithValue(f32 *keys, u16 *vals, s32 i, s32 j) {
    f32 tk;
    u16 tv;

    tk = keys[i];
    keys[i] = keys[j];
    keys[j] = tk;
    tv = vals[i];
    vals[i] = vals[j];
    vals[j] = tv;
}

void quicksortFloatKeysWithValues(f32 *keys, u16 *vals, s32 left, s32 right) {
    s32 i;
    s32 last;

    if (left < right) {
        swapFloatKeyWithValue(keys, vals, left, (left + right) / 2);
        last = left;
        for (i = left + 1; i <= right; i++) {
            if (keys[i] < keys[left]) {
                swapFloatKeyWithValue(keys, vals, ++last, i);
            }
        }
        swapFloatKeyWithValue(keys, vals, left, last);
        quicksortFloatKeysWithValues(keys, vals, left, last - 1);
        quicksortFloatKeysWithValues(keys, vals, last + 1, right);
    }
}

struct UnkARVec3 {
    s32 v[3];
};

struct UnkViewPointSet {
    s16 count;
    u16 ids[8];
    f32 rayLen;
    s16 done;
    f32 curDist;
    f32 dists[8];
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 dir[3];
    struct UnkARVec3 origin;
};

struct UnkViewHit {
    f32 pos[3];
    u8 pad0C[0xC];
    f32 dist;
    f32 scale;
    u8 pad20[8];
};

extern u8 D_main_bss_80138058[];

static inline s32 findNextViewPointHit(struct UnkViewPointSet *set, u16 idx) {
    struct UnkViewHit hit;

    while (idx != 0xFFFF) {
        if (findSegmentObjectSphereHit((struct MeshInstance *)getNpcContextByIndex(idx)->mesh, (struct Struct3f *)&set->origin, set->dir, (struct SegmentSphereHit *)&hit)) {
            set->curDist = hit.dist;
            return idx;
        }
        idx = revalidateNpcSlotIterator(&set->iter);
    }
    set->done = 1;
    return 0xFFFF;
}

s32 gatherAndSortNearbyNpcViewPoints(f32 *ray, u16 chain, struct UnkViewPointSet *set) {
    s32 idx;

    set->done = 0;
    set->origin = *(struct UnkARVec3 *)ray;
    set->curDist = 0;
    set->count = 0;
    set->dir[0] = ray[3] * set->rayLen;
    set->dir[1] = ray[4] * set->rayLen;
    set->dir[2] = ray[5] * set->rayLen;
    {
        struct UnkViewHit hit;

        if (raycastTerrain((f32 *)&set->origin, set->dir, D_main_bss_80138058, (f32 *)&hit)) {
        set->dir[0] = hit.pos[0] - ((f32 *)&set->origin)[0];
        set->dir[1] = hit.pos[1] - ((f32 *)&set->origin)[1];
        set->dir[2] = hit.pos[2] - ((f32 *)&set->origin)[2];
        set->rayLen = hit.scale;
        }
    }
    {
        // needed to match: going through a void * temporary moves set->count's register from a1 to v1
        void *t = (void *)findNextViewPointHit(set, findActiveNpcInSlotChain(chain, &set->iter));

        idx = (s32)t;
    }
    while (set->count < 8 && idx != 0xFFFF) {
        set->dists[set->count] = set->curDist;
        set->ids[set->count] = idx;
        set->count++;
        if (set->done == 0) {
            struct UnkViewHit hit;
            u16 j;

            j = revalidateNpcSlotIterator(&set->iter);
            while (j != 0xFFFF) {
                if (findSegmentObjectSphereHit((struct MeshInstance *)getNpcContextByIndex(j)->mesh, (struct Struct3f *)&set->origin, set->dir, (struct SegmentSphereHit *)&hit)) {
                    set->curDist = hit.dist;
                    idx = j;
                    goto next;
                }
                j = revalidateNpcSlotIterator(&set->iter);
            }
            set->done = 1;
        }
        idx = 0xFFFF;
    next:;
    }
    if (set->count >= 3) {
        quicksortFloatKeysWithValues(set->dists, set->ids, 0, set->count - 1);
    } else if (set->count == 2) {
        f32 a = set->dists[0];
        f32 b = set->dists[1];

        if (b < a) {
            u16 t = set->ids[0];

            set->dists[0] = b;
            set->dists[1] = a;
            set->ids[0] = set->ids[1];
            set->ids[1] = t;
        }
    }
    return set->count;
}


s32 acquireNpcTargetsInAimCone(struct UnkAimCone *c) {
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 diff[4];
    f32 dists[32];
    struct NpcContext *ctx;
    f32 *p;
    f32 cosA;
    f32 d2;
    f32 dot;
    s32 n;
    s32 i;
    u16 idx;

    n = 0;
    i = n;
    cosA = cosf(c->angleDeg * 0.017453292f);
    c->ids[0] = 0xFFFF;
    for (; c->slotTypes[i] != 0xFF; i++) {
        for (idx = findActiveNpcInSlotChain(gNpcCategoryHeads[c->slotTypes[i]], &iter); idx != 0xFFFF; idx = revalidateNpcSlotIterator(&iter)) {
            if (idx == c->self) {
                continue;
            }
            ctx = getNpcContextByIndex(idx);
            if (c->skipFlagged != 0 && (ctx->flags & 0x100)) {
                continue;
            }
            if (ctx->mesh != 0) {
                transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, (f32 *)diff);
                p = diff;
            } else {
                p = (f32 *)ctx->frame;
                if (p == NULL) {
                    continue;
                }
            }
            diff[0] = p[0] - c->pos.v[0];
            diff[1] = p[1] - c->pos.v[1];
            diff[2] = p[2] - c->pos.v[2];
            d2 = diff[0] * diff[0] + diff[1] * diff[1] + diff[2] * diff[2];
            if (!(d2 <= c->maxRange * c->maxRange)) {
                continue;
            }
            if (!(c->minRange * c->minRange <= d2)) {
                continue;
            }
            dot = vec3Dot(c->dir.v, diff) / vec3Length(diff);
            if (!(cosA <= dot)) {
                continue;
            }
            c->ids[n] = idx;
            d2 = sqrtfAsm(d2);
            dists[n] = (1.0f - dot) * 100.0f + d2;
            n++;
            if (n == 32) {
                goto done;
            }
        }
    }
done:
    if (n >= 3) {
        quicksortFloatKeysWithValues(dists, c->ids, 0, n - 1);
    } else if (n == 2) {
        f32 a = dists[0];
        f32 b = dists[1];

        if (b < a) {
            u16 t = c->ids[0];

            dists[0] = b;
            c->ids[0] = c->ids[1];
            dists[1] = a;
            c->ids[1] = t;
        }
    }
    return n;
}


static inline s32 getNpcDetailLevelByIndexInline(u16 npcIdx) {
    struct NpcContext *ctx = getNpcContextByIndex(npcIdx);
    struct ActorObject *obj = (struct ActorObject *)ctx->object;

    if (obj != NULL) {
        return obj->detailLevel;
    }
    return 3 - ((ctx->flags & 0xFF) >> 6);
}

u8 checkGunLineOfFire(struct ActorObject *owner, f32 *ray, s32 gun, f32 *outDist) {
    struct UnkViewPointSet set;
    f32 range;
    s32 hitCount;
    s32 i;
    u8 blocked;

    switch (gun) {
        case 0:
            range = owner->guns[0].rangeX100 / 100.0f;
            break;
        case 1:
            range = owner->guns[1].rangeX100 / 100.0f;
            break;
        default:
            range = ((struct ActorGun *)gun)->rangeX100 / 100.0f;
            break;
    }
    set.rayLen = range;
    blocked = 0;
    hitCount = gatherAndSortNearbyNpcViewPoints(ray, gNpcCategoryHeads[0xE], &set);
    if (set.rayLen != range) {
        blocked = 1;
        if (outDist != NULL) {
            *outDist = set.rayLen;
        }
    } else if (outDist != NULL) {
        *outDist = 0.0f;
    }
    switch (gun) {
        case 0:
            owner->guns[0].blocked = blocked;
            owner->guns[0].blockDist = set.rayLen;
            break;
        case 1:
            owner->guns[1].blocked = blocked;
            owner->guns[1].blockDist = set.rayLen;
            break;
        default:
            ((struct ActorGun *)gun)->blocked = blocked;
            ((struct ActorGun *)gun)->blockDist = set.rayLen;
            break;
    }
    if (hitCount == 0) {
        return 1;
    }
    if (owner->detailLevel == 1) {
        if (owner->targeting.pickedTarget == 0) {
            for (i = 0; i < hitCount; i++) {
                if (set.ids[i] == owner->npcSlot) {
                    if (i + 1 == hitCount) {
                        return 1;
                    }
                    continue;
                }
                if (getNpcDetailLevelByIndexInline(set.ids[i]) == 1) {
                    break;
                }
                return 1;
            }
        } else {
            for (i = 0; i < hitCount; i++) {
                if (set.ids[i] == owner->npcSlot) {
                    if (i + 1 == hitCount) {
                        return 1;
                    }
                    continue;
                }
                if (getNpcDetailLevelByIndexInline(set.ids[i]) != 0) {
                    break;
                }
                return 1;
            }
        }
    } else {
        for (i = 0; i < hitCount; i++) {
            if (set.ids[i] == owner->npcSlot) {
                if (i + 1 == hitCount) {
                    return 1;
                }
                continue;
            }
            if (getNpcDetailLevelByIndexInline(set.ids[i]) != 1) {
                break;
            }
            return 1;
        }
    }
    return 0;
}

struct UnkRayHit {
    f32 pos[3];
    struct UnkARVec3 normal;
    u8 pad18[4];
    f32 dist;
    u8 pad20[8];
};


f32 raycastTerrainAndNpcs(f32 *origin, f32 *dir, u16 self, u16 *outIdx, f32 len, f32 minDist, f32 *outDist,
                          struct UnkARVec3 *outNormal, u8 flags, u8 *outFlags) {
    struct UnkRayHit hit;
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 ray[3];
    struct NpcContext *ctx;
    s32 i;
    u16 idx;
    f32 d;

    *outIdx = self;
    *outFlags = 0;
    if (len == 0.0f) {
        return 0.0f;
    }
    ray[0] = dir[0] * len;
    ray[1] = dir[1] * len;
    ray[2] = dir[2] * len;
    if ((flags & 1) && raycastTerrain(origin, ray, D_main_bss_80138058, (f32 *)&hit)) {
        ray[0] = hit.pos[0] - origin[0];
        ray[1] = hit.pos[1] - origin[1];
        ray[2] = hit.pos[2] - origin[2];
        *outIdx = 0xFFFF;
        sampleTerrainSurfaceAtWorldXz(hit.pos[0], hit.pos[2], D_main_bss_80138058, (f32 *)&hit);
        *outNormal = hit.normal;
        *outFlags |= 1;
        if (outDist != NULL) {
            *outDist = hit.dist;
        }
        len = hit.dist;
        if (len <= minDist) {
            return len;
        }
    }
    if (flags & 2) {
        for (i = 0; gRaycastNpcCategoryList[i].grp != 0xFF; i++) {
            if (gRaycastNpcCategoryList[i].kind == 0) {
                for (idx = findActiveNpcInSlotChain(gNpcCategoryHeads[gRaycastNpcCategoryList[i].grp], &iter); idx != 0xFFFF && idx != self; idx = revalidateNpcSlotIterator(&iter)) {
                    ctx = getNpcContextByIndex(idx);
                    if (ctx->mesh != 0 && findSegmentObjectSphereHit((struct MeshInstance *)ctx->mesh, (struct Struct3f *)origin, ray, (struct SegmentSphereHit *)&hit) && hit.dist < len) {
                        len = hit.dist;
                        *outIdx = idx;
                        *outFlags |= 2;
                        if (len <= minDist) {
                            return len;
                        }
                    }
                }
            } else {
                for (idx = findActiveNpcInSlotChain(gNpcCategoryHeads[gRaycastNpcCategoryList[i].grp], &iter); idx != 0xFFFF; idx = revalidateNpcSlotIterator(&iter)) {
                    if (idx == self) {
                        break;
                    }
                    ctx = getNpcContextByIndex(idx);
                    if (ctx->mesh != 0) {
                        d = getSegmentSphereEntryT((struct MeshInstance *)ctx->mesh, (struct Struct3f *)origin, ray);
                        if (0.0f < d && d < len) {
                            len = d;
                            *outIdx = idx;
                            *outFlags |= 2;
                            if (len <= minDist) {
                                return len;
                            }
                        }
                    }
                }
            }
        }
    }
    return len;
}

struct UnkActorRenderDesc {
    u8 pad00[6];
    u16 npcSlot;
    u8 pad08[8];
    struct UnkARVec3 pos;
};

#include "npc_common.h"


s32 initActorRenderDescriptorIfUninit(struct ActorObject *owner, u8 destroyed, struct UnkActorRenderDesc *desc, u8 savePos, struct ObjectiveCallArgs *objective) {
    struct ObjectiveCallArgs *args = objective;

    if (owner->status.b.hasSpawnData == 0) {
        desc->npcSlot = 0xFFFF;
        if (destroyed == 0 && !(owner->status.word & 0xFF00FF00)) {
            if (savePos == 1) {
                desc->pos = *(struct UnkARVec3 *)getNpcFrame(owner->npcSlot);
            }
            insertDatItemIntoGrid(desc, (f32 *)&desc->pos);
        }
    } else {
        if (desc->npcSlot == owner->npcSlot) {
            desc->npcSlot = 0xFFFF;
        }
        if (destroyed == 0 && !(owner->status.word & 0xFF00FF00)) {
            if (owner->liveCountPtr != NULL) {
                (*owner->liveCountPtr)--;
            }
        } else {
            if (owner->liveCountPtr != NULL) {
                (*owner->liveCountPtr)--;
            }
            if (owner->destroyedCountPtr != NULL) {
                (*owner->destroyedCountPtr)++;
            }
        }
    }
    if (owner->status.b.unk1 != 0 && objective != NULL) {
        datItemSetObjectiveBooleanCount(args->v[0], args->v[1], args->v[2], args->v[3], args->v[4], args->v[5]);
    }
    return 1;
}

struct UnkRenderVec3Words {
    s32 v[3];
};

struct UnkRenderDescriptor {
    u8 pad00[0x10];
    struct UnkRenderVec3Words pos;
    struct UnkRenderVec3Words rot;
};

struct UnkNpcHealthStats {
    u8 pad00[0x54];
    s32 maxHealth;
};


void initActorRenderDescriptorWithNpcVelocity(struct ActorObject *src, struct UnkRenderDescriptor *desc) {
    struct UnkRenderVec3Words facing;
    struct UnkRenderVec3Words *pos;

    if (src->status.b.hasSpawnData == 0) {
        pos = getNpcFrame(src->npcSlot);
        computeFrameEulerAngles((f32 (*)[3])pos, (f32 *)&facing);
        desc->pos = *pos;
        desc->rot = facing;
    }
}

s32 setNpcHealth(struct ActorObject *obj, s32 *healthByDifficulty, void *tmpl) {
    struct UnkNpcHealthStats *stats = tmpl;

    if (obj->status.b.hasSpawnData == 0) {
        obj->health = (s32)healthByDifficulty;
        if ((u32)stats->maxHealth == 0x80000000) {
            stats->maxHealth = healthByDifficulty[gMissionDifficulty];
        }
        obj->maxHealth = stats->maxHealth;
    } else {
        obj->health = healthByDifficulty[gMissionDifficulty];
        obj->maxHealth = healthByDifficulty[gMissionDifficulty];
    }
    return healthByDifficulty[gMissionDifficulty];
}


s32 getNpcCurrentHealth(struct ActorObject *obj) {
    if (obj->status.b.hasSpawnData != 0) {
        return obj->health;
    }
    return ((s32 *)obj->health)[gMissionDifficulty];
}

s32 dealDamageToNpc(struct ActorObject *obj, s32 damage) {
    if (obj->status.b.hasSpawnData != 0) {
        return obj->health -= damage;
    }
    return ((s32 *)obj->health)[gMissionDifficulty] -= damage;
}

s32 getNpcMissingHealth(struct ActorObject *obj) {
    if (obj->status.b.hasSpawnData != 0) {
        return obj->maxHealth - obj->health;
    }
    return obj->maxHealth - ((s32 *)obj->health)[gMissionDifficulty];
}

f32 getNpcHealthPercentage(struct ActorObject *obj) {
    if (obj->status.b.hasSpawnData != 0) {
        return ((f32)obj->health / (f32)obj->maxHealth) * 100.0f;
    }
    return ((f32)((s32 *)obj->health)[gMissionDifficulty] / (f32)obj->maxHealth) * 100.0f;
}

s32 isVectorWithinConeAndRange(Mat4x3 frame, f32 range, f32 cone, Vec3f target) {
    Vec3f delta;
    f32 cosAngle;
    f32 distSqXz;
    s32 result;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    distSqXz = ((delta[0] * delta[0]) + (delta[2] * delta[2]));
    if ((range * range) < distSqXz) {
        return 0;
    }
    cosAngle = vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta));
    // I hate that this matches :(
    if (!(distSqXz < 1.0f) || (result = 1, !(cosAngle >= 0.0f))) {
        if (!(cosAngle < cone)) {
            result = 1;
        } else {
            result = 0;
        }
    }
    return result;
}

s32 isVectorInConeWriteDistance(Mat4x3 frame, f32 range, f32 cone, Vec3f target, f32 *outDist) {
    Vec3f delta;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    if (!((range * range) < ((delta[0] * delta[0]) + (delta[2] * delta[2])))) {
        if (!((vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta))) < cone)) {
            *outDist = vec3Length(delta);
            return 1;
        }
    }
    return 0;
}

s32 computeTurnAxisTowardTarget(Mat4x3 frame, f32 range, f32 cone, Vec3f target, UNIDENTIFIED_TYPE *unused UNUSED, struct Struct3f *outAxis) {
    Vec3f delta;
    union { Vec3f v; struct Struct3f s; } axis;
    f32 cosAngle;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    if (((range * range) < ((delta[0] * delta[0]) + (delta[2] * delta[2])))) return 0;

    normalize_vector(delta);
    cosAngle = vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta));
    if (cosAngle < cone) return 0;

    acosfApprox(cosAngle);
    vec3Cross(axis.v, frame[1], delta);
    if (vec3Length(axis.v) != 0.0f) {
        normalize_vector(axis.v);
    }
    *outAxis = axis.s;
    return 1;
}

f32 computeTurnVectorTowardTarget(Mat4x3 frame, Vec3f target, struct Struct3f *outAxis) {
    Vec3f delta;
    union { Vec3f v; struct Struct3f s; } axis;
    f32 angle;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    angle = acosfApprox(vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta))) * 57.29578f;
    vec3Cross(axis.v, frame[1], delta);
    if (vec3Length(axis.v) != 0.0f) {
        normalize_vector(axis.v);
    }
    *outAxis = axis.s;
    return angle;
}

f32 computeTurnVectorAndDistanceToTarget(Mat4x3 frame, Vec3f target, struct Struct3f *outAxis, f32 *outDist) {
    Vec3f delta;
    union { Vec3f v; struct Struct3f s; } axis;
    f32 angle;

    delta[0] = target[0] - frame[0][0];
    delta[1] = target[1] - frame[0][1];
    delta[2] = target[2] - frame[0][2];
    *outDist = vec3Length(delta);
    angle = acosfApprox(vec3Dot(frame[1], delta) / (vec3Length(frame[1]) * vec3Length(delta))) * 57.29578f;
    vec3Cross(axis.v, frame[1], delta);
    if (vec3Length(axis.v) != 0.0f) {
        normalize_vector(axis.v);
    }
    *outAxis = axis.s;
    return angle;
}


u8 isSphereVisibleInSceneView(void *pos, f32 radius) {
    f32 local[2];
    s32 i;
    struct SceneViewSlot *vol;
    f32 *out;

    i = 0;
    out = local;
    vol = gSceneViewSlots;
    for (; i < 1; i++) {
        if (vol->active != 0) {
            if (isSphereInViewFrustumN64(&vol->cam, 0, pos, radius, out) != 0) {
                return 1;
            }
        }
        vol++;
    }
    return 0;
}

s32 getNpcDetailLevelByIndex(u16 npcIdx) {
    struct NpcContext *ctx = getNpcContextByIndex(npcIdx);
    struct ActorObject *obj = (struct ActorObject *)ctx->object;

    if (obj != NULL) {
        return obj->detailLevel;
    }
    return 3 - ((ctx->flags & 0xFF) >> 6);
}

void setObjectDetailLevel(struct ActorObject *obj, s32 level) {
    struct NpcContext *ctx;

    obj->detailLevel = level;
    ctx = getNpcContextByIndex(obj->npcSlot);
    ctx->flags = (ctx->flags & 0xFF3F) | ((3 - level) << 6);
}

s32 getObjectDetailLevel(struct ActorObject *obj) {
    return obj->detailLevel;
}

f32 cosf(f32);

void initActorTargeting(struct ActorObject *obj, f32 coneDeg, f32 range, f32 altConeDeg, f32 altRange) {
    f32 retargetDelay;

    obj->targeting.coneCos = cosf(coneDeg * 0.017453292f);
    obj->targeting.range = range * 0.25f;
    obj->targeting.altConeCos = cosf(altConeDeg * 0.017453292f);
    obj->targeting.altRange = altRange * 0.25f;
    retargetDelay = (s16)((s16)rand() % 30) * 0.033333335f;
    obj->targeting.pickedTarget = 0;
    obj->targeting.unk23 = 0;
    obj->targeting.enabled = 1;
    obj->targeting.retargetTimer = retargetDelay;
}

void zmemcpy(void *, void *, u32);

void *getObjectMeshTransformOrLocal(struct ActorObject *obj, void *local) {
    u8 *buf = local;
    struct NpcContext *ctx = getNpcContextByIndex(findActiveNpcInSlotChain(obj->targeting.targetChain, NULL));

    if (buf == NULL || ctx->mesh == NULL) {
        return ctx->frame;
    }
    zmemcpy(buf, ctx->frame, 0x30);
    transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, (f32 *)buf);
    return buf;
}

u16 getActorTargetSlot(struct ActorObject *obj) {
    return findActiveNpcInSlotChain(obj->targeting.targetChain, NULL);
}

void clearPendingChildNpc(struct ActorObject *owner) {
    struct ActorTargeting *pending = &owner->targeting;

    if (pending->hasTarget == 1 && pending->targetIdx != 0xFFFF) {
        if (findActiveNpcInSlotChain(pending->targetChain, NULL) != 0xFFFF) {
            unregisterAndFreeNpcSlot(pending->targetLink, getNpcContextByIndex(pending->targetLink));
        }
        pending->targetIdx = 0xFFFF;
        pending->targetLink = 0xFFFF;
        pending->hasTarget = 0;
    }
}

void setObjectFlagBit4(struct NpcContext *obj) {
    obj->flags |= 0x10;
}

void clearObjectFlagBit4(struct NpcContext *obj) {
    obj->flags &= ~0x10;
}

void predictTargetLeadPosition(Vec3f from, Mat4x3 target, f32 speed, Vec3f out) {
    Vec3f delta;
    f32 dist;
    f32 leadTime;

    delta[0] = target[0][0] - from[0];
    delta[1] = target[0][1] - from[1];
    delta[2] = target[0][2] - from[2];
    dist = vec3Length(delta);
    if (speed > 0.0f) {
        leadTime = dist / speed;
    } else {
        leadTime = 0.0f;
    }
    out[0] = (f32) (target[0][0] + (target[3][0] * leadTime));
    out[1] = (f32) (target[0][1] + (target[3][1] * leadTime));
    out[2] = (f32) (target[0][2] + (target[3][2] * leadTime));
}

static inline void animSubInit(struct ActorGun *sub, f32 burstDuration, f32 burstPause, f32 shotsPerBurst, f32 jitter, void *fireCallback, f32 shotSpeed, f32 range, f32 aimJitterDeg) {
    s16 shots;

    sub->burstDuration = burstDuration;
    sub->burstPause = burstPause;
    shots = shotsPerBurst;
    sub->shotsPerBurst = shots;
    if (shots == 0) {
        sub->shotsPerBurst = shots + 1;
    }
    sub->jitter = jitter;
    sub->fireCallback = (s32 (*)(struct NpcContext *, s32))fireCallback;
    sub->shotTimer = 0.0f;
    sub->active = 1;
    sub->shotCount = 0;
    sub->barrelDelay = 0;
    sub->barrelIdx = 0;
    sub->intensity = 1.0f;
    sub->rangeX100 = range * 100.0f;
    sub->shotSpeedX100 = shotSpeed * 100.0f;
    if (aimJitterDeg > 45.0f) {
        aimJitterDeg = 45.0f;
    }
    sub->blocked = 0;
    sub->blockDist = 0;
    sub->aimJitter = aimJitterDeg * 2.8222222f;
}

void initActorGun(struct ActorObject *obj, f32 burstDuration, f32 burstPause, f32 shotsPerBurst, f32 jitter, void *fireCallback, s32 gunIdx, f32 shotSpeed, f32 range, f32 aimJitterDeg) {
    struct ActorGun *sub;

    if (gunIdx == 0) {
        sub = &obj->guns[0];
    } else {
        sub = &obj->guns[1];
    }
    animSubInit(sub, burstDuration, burstPause, shotsPerBurst, jitter, fireCallback, shotSpeed, range, aimJitterDeg);
}


void initGunFireCycle(struct ActorGun *sub, f32 burstDuration, f32 burstPause, f32 shotsPerBurst, f32 jitter, void *fireCallback, f32 shotSpeed, f32 range, f32 aimJitterDeg) {
    s16 shots;

    sub->burstDuration = burstDuration;
    sub->burstPause = burstPause;
    shots = shotsPerBurst;
    sub->shotsPerBurst = shots;
    if (shots == 0) {
        sub->shotsPerBurst = shots + 1;
    }
    sub->jitter = jitter;
    sub->fireCallback = (s32 (*)(struct NpcContext *, s32))fireCallback;
    sub->shotTimer = 0.0f;
    sub->active = 1;
    sub->shotCount = 0;
    sub->barrelDelay = 0;
    sub->barrelIdx = 0;
    sub->intensity = 1.0f;
    sub->rangeX100 = range * 100.0f;
    sub->shotSpeedX100 = shotSpeed * 100.0f;
    if (aimJitterDeg > 45.0f) {
        aimJitterDeg = 45.0f;
    }
    sub->blocked = 0;
    sub->blockDist = 0;
    sub->aimJitter = aimJitterDeg * 2.8222222f;
}

void tickActorGun(struct ActorObject *obj, f32 dt, f32 unused, s32 gunIdx) {
    struct ActorGun *sub;

    if (gunIdx == 0) {
        sub = &obj->guns[0];
    } else {
        sub = &obj->guns[1];
    }
    tickGunFireCycle(obj, sub, dt, unused);
}

void setActorGunBarrelDelay(struct ActorObject *obj, f32 delay, s32 gunIdx) {
    struct ActorGun *sub;

    if (gunIdx == 0) {
        sub = &obj->guns[0];
    } else {
        sub = &obj->guns[1];
    }
    if (sub->fireCallback != 0 && sub->active != 0) {
        sub->barrelDelay = delay;
    }
}

void setGunBarrelDelay(struct ActorGun *sub, f32 delay) {
    if (sub->fireCallback != 0 && sub->active != 0) {
        sub->barrelDelay = delay;
    }
}

f32 gEmitJitterPitch;
f32 gEmitJitterYaw;

void generatePerpEmitDirectionWithJitter(struct ActorObject *obj, f32 *frame, u8 keepJitter) {
    Vec3f axis;
    Vec4f q;
    Vec4f qa;
    Vec4f qb;
    f32 *up;
    f32 *fwd;
    f32 scale;

    if (obj->guns[0].aimJitter != 0) {
        up = frame + 6;
        fwd = frame + 3;
        vec3Cross(axis, up, fwd);
        if (keepJitter == 0) {
            scale = obj->guns[0].aimJitter * 0.35433072f;
            gEmitJitterPitch = (((s16)rand() & 0x7F) - 64.0f) / (64.0f / scale);
            gEmitJitterYaw = (((s16)rand() & 0x7F) - 64.0f) / (64.0f / scale);
        }
        quatFromAxisAngle(qa, axis, gEmitJitterPitch);
        quatFromAxisAngle(qb, up, gEmitJitterYaw);
        quatMultiply(qb, qa, q);
        rotateVec3ByQuat(q, fwd, fwd);
        rotateVec3ByQuat(q, up, up);
    }
}


u8 checkGunLineOfFireAhead(struct ActorObject *owner, u8 *frame, f32 step, s32 gun, f32 *outDist) {
    f32 m[4][3];

    zmemcpy(m, frame, 0x30);
    m[0][0] += m[1][0] * step;
    m[0][1] += m[1][1] * step;
    m[0][2] += m[1][2] * step;
    return checkGunLineOfFire(owner, m[0], gun, outDist);
}

f32 getEffectIntensity(struct ActorObject *obj) {
    return obj->guns[0].intensity;
}

s32 setEffectIntensity(struct ActorObject *obj, f32 intensity) {
    obj->guns[0].intensity = intensity;
    return 1;
}

struct UnkCueMsg {
    s16 id;
    u8 pad02[0x16];
    f32 value;
    s8 unk1C;
    u8 pad1D[3];
};


s32 triggerCueWithSlotEffect(struct ActorObject *src, s32 cueType, f32 *frame, f32 *scale, u8 withLight, f32 speed, f32 effectValue) {
    struct UnkCueMsg msg;
    u16 cue;

    cue = dispatchCueByCategory(cueType, src->npcSlot, frame, scale, withLight, speed, getEffectIntensity(src));
    if (effectValue >= 0.0f) {
        msg.value = effectValue;
        if (effectValue == 0.0f) {
            msg.unk1C = 2;
        } else {
            msg.unk1C = 1;
        }
        msg.id = 2;
        slotDispatcherIter(cue, 10, (UNIDENTIFIED_TYPE *)&msg);
    }
    return cue;
}

s32 copyPipeDelimitedField(char *src, s32 field, char *dst) {
    s32 count = 0;

    src++;
    while (*src != 0) {
        if (*src == '|') {
            src++;
            count++;
        } else if (src[1] == 0) {
            count++;
        }
        if (count == field) {
            while (*src != 0 && *src != '|') {
                *dst++ = *src++;
            }
            *dst = 0;
            if (*src != 0) {
                return field + 1;
            }
            return 0;
        }
        src++;
    }
    return 0;
}


static inline s32 copyPipeFieldInline(char *src, char *dst, s32 n) {
    s32 count = 0;
    char c;

    src++;
    for (c = *src; c != 0; c = *src) {
        if (c == '|') {
            src++;
            count++;
        } else if (src[1] == 0) {
            count++;
        }
        if (count == n) {
            while (*src != 0 && *src != '|') {
                *dst++ = *src++;
            }
            *dst = 0;
            if (*src != 0) {
                return n + 1;
            }
            return 0;
        }
        src++;
    }
    return 0;
}

s32 copyRandomPipeDelimitedField(char *src, char *dst) {
    if (*src != 0) {
        s32 n = (s16)rand() % *src;
        return copyPipeFieldInline(src, dst, n);
    }
    *dst = 0;
    return 0;
}

u8 returnZero_800F3258(struct UnkScriptOwner *owner UNUSED, s32 msg UNUSED) {
    return 0;
}

void tallyMidDetailObject(struct NpcContext *self) {
    if (((self->flags & 0xFF) >> 6) == 2) {
        missionStats.enemies_destroyed++;
    }
}
