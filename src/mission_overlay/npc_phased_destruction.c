// The NPC handler for level dat items of type 70: a craft whose mesh is named by the dat item, with one of
// five variants (PhasedCraft.variant) that picks its engine sound, its path parameters (gPhasedCraftPathParams)
// and its death effects. It bobs while alive; on death spawnPhasedCraftDeathEffects spawns the variant's
// explosions and debris. Entry point: npcPhasedCraftUpdate (spawned from dat_npc_setup.c).
#include <stddef.h>
#include <stdint.h>
#include "common.h"
#include "main/npc_cues_emitters.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "main/mesh_objects.h"
#include "main/dat_file_loading.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/object_context_pool.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/npc_phased_destruction.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/dat_event_triggers.h"
#include "main/object_collision.h"
#include "factor5_list.h"

struct PhasedVec { f32 v[3]; };
/* PlayerFrame with the rows as PhasedVec, so a row copies as a struct */
union PhasedFrame {
    struct { struct PhasedVec pos, fwd, up, vel; } v;
    Mat4x3 m;
    f32 f[12];
};
struct PhasedMeshView { u8 pad0[offsetof(struct MeshInstance, meshdef0[0].mtx)]; Mat4x3 mtx; };
union PhasedMesh { struct MeshInstance *inst; struct PhasedMeshView *view; };
struct PhasedDatItem;
struct PhasedCurveCtx;

struct PhasedCraft {
    union PhasedFrame frame;   /* 0x00: pos, forward, up, velocity */ 
    union PhasedMesh mesh;     /* 0x30 */
    struct PhasedDatItem *item; /* 0x34 */
    struct UnkType1Actor *actor; /* 0x38 */
    s16 variant;                 /* 0x3C */
    s16 state;                 /* 0x3E */
    f32 radius;                /* 0x40 */
    f32 scale;                 /* 0x44 */
    f32 bobPhase;                 /* 0x48 */
    f32 bobSpeed;                 /* 0x4C */
    f32 pathSpeed;                 /* 0x50 */
    struct PhasedCurveCtx *curve; /* 0x54 */
    u16 slot58;                /* 0x58 */
    u16 slot5A;                /* 0x5A */
    u16 slot5C;                /* 0x5C */
    u16 slot5E;                /* 0x5E */
    struct SndEmitter sound;   /* 0x60 */
    u8 soundActive;            /* 0xA4 */
    u8 soundId;                /* 0xA5 */
    s16 outOfRangeTicks;       /* 0xA6 */
};


#include "fp_asm_helpers.h"

void spawnPhasedCraftDeathEffects(struct PhasedCraft *obj) {
    struct PhasedVec points[4];
    struct PhasedVec limb;
    struct PhasedVec part;
    struct PhasedVec pos;
    struct PhasedVec dir;
    f32 a;
    f32 b;
    s32 i;
    s32 count;

    getNpcModelExtentAndCenter(((struct ActorObject *)obj->actor)->npcSlot, limb.v, 0);
    transformMeshPartIntoWorld(obj->mesh.inst, part.v);
    switch (obj->variant) {
    case 0:
        spawnTerrainPointLight(obj->frame.v.pos.v);
        spawnExplosionSprite(obj, obj->radius * 1.2f);
        count = (s16)((s16)rand() % 3) + 5;
        for (i = 0; i < count; i++) {
            randomDirectionInCone(pos.v, dir.v, obj->radius * 0.25f, 0x46, 0, 0);
            pos.v[0] += obj->frame.v.pos.v[0];
            pos.v[1] += obj->frame.v.pos.v[1];
            pos.v[2] += obj->frame.v.pos.v[2];
            scaleVec3ByRandomRange(dir.v, 1.0f, 2.0f);
            a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f);
            a += 12.0f;
            b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 213.33333f);
            b += 0.6f;
            spawnDebris1Npc(pos.v, dir.v, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
        }
        spawnStaticShadowNpc(obj, obj->scale, obj->scale * 1.5f, 0xC);
        break;
    case 1:
        points[2] = obj->frame.v.up;
        points[1] = obj->frame.v.fwd;
        points[3] = limb;
        points[0] = part;
        spawnShockwaveAtFrame(2, points, 0, 0.8f, 1.2f, 0.6f);
        spawnExplosionSprite(obj, obj->radius * 5.0f);
        spawnTerrainPointLight(obj->frame.v.pos.v);
        for (i = 0; i < 15; i++) {
            randomDirectionInCone(pos.v, dir.v, obj->radius * 0.25f, 0x32, 0, 0);
            pos.v[0] += obj->frame.v.pos.v[0];
            pos.v[1] += obj->frame.v.pos.v[1];
            pos.v[2] += obj->frame.v.pos.v[2];
            scaleVec3ByRandomRange(dir.v, 1.5f, 4.0f);
            a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f);
            a += 12.0f;
            b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 25.6f);
            b += 2.5f;
            spawnDebris1Npc(pos.v, dir.v, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
        }
        spawnStaticShadowNpc(obj, obj->scale * 6.0f, obj->scale * 10.0f, 0xC);
        break;
    /* three identical bodies: needed for the 5-entry jump table */
    case 2:
        spawnExplosionSprite(obj, obj->radius * 3.0f);
        break;
    case 3:
        spawnExplosionSprite(obj, obj->radius * 3.0f);
        break;
    case 4:
        spawnExplosionSprite(obj, obj->radius * 3.0f);
        break;
    }
}

struct UnkChildNpcStats {
    u8 pad00[0x6C];
    s32 health[0x28 / 4];
    f32 pathSpeed;
    u8 pad98[0x14];
    s32 detailLevel;
};

struct UnkChildNpcCtx {
    u8 pad00[offsetof(struct PhasedCraft, item)];
    struct UnkChildNpcStats *item;
    void *actor;
    u8 pad3C[offsetof(struct PhasedCraft, state) - offsetof(struct PhasedCraft, variant)];
    s16 state;
    u8 pad40[offsetof(struct PhasedCraft, pathSpeed) - offsetof(struct PhasedCraft, radius)];
    f32 pathSpeed;
};

struct UnkChildNpcOwner {
    npc_update update;
    struct UnkChildNpcCtx *ctx;
};

void initPhasedCraftObject(struct NpcContext *, void *, struct UnkObjectSpawnData *);

struct PhasedDatItem {
    u8 pad0[0x10];
    f32 pos[3];
    f32 ang[3];
    f32 scale[3];
    u8 pad34[0x5C - 0x34];
    s32 meshName;
    u8 pad60[0x70 - 0x60];
    s32 f70;
    s32 f74;
    s32 f78;
    s32 f7C;
    s32 f80;
    s32 f84;
    s32 destroyWhenOutOfRange;
    u8 pad8C[2];
    u16 variant;
    s32 nameOff;
    u8 pad94[0x98 - 0x94];
    f32 f98;
    f32 f9C;
    f32 fA0;
    f32 fA4;
    f32 bobAmplitude;
    s32 detailLevel;
    s32 wantsFourthSlot;
};
typedef struct {
    f32 f0;
    f32 f4;
    f32 f8;
    f32 fC;
    f32 f10;
    f32 f14;
    u8 pad18[2];
    u16 h1A;
} PhasedCurveParams;
struct PhasedCurveCtx {
    u8 pad0[4];
    f32 f4;
    u8 pad8[8];
    f32 f10;
    f32 f14;
    f32 f18;
};
typedef struct PhasedNpc {
    npc_update update;
    struct PhasedCraft *obj;
    struct PhasedCraft *f8;
    u32 mesh;
    u32 object;
    u16 flags;
    u16 slotIndex;
} PhasedNpc;
typedef struct {
    u16 projectileSlot;
    u8 pad2[4];
    u16 damage;
} PhasedHitMessage;
typedef struct {
    union {
        s32 i;
        f32 f;
    } f0, f4;
    union {
        struct {
            u8 b8;
            u8 b9;
            u8 bA;
            u8 padB;
        } b;
        f32 f; /* subtype 5 */
    } w8;
    f32 fC;
    u8 b10;
    u8 pad11[7];
    u8 subKind;
} PhasedScriptMessage;
void setFrameFromEulerAngles(f32 (*)[3], f32, f32, f32);
struct SndEmitter;
struct SndFVector;
void rs_free(void *);
f32 sinf(f32);
PhasedCurveParams gPhasedCraftPathParams[5] = {
    { 1.0f, 0.25f, 1.2f, 0.6f, 0.02f, 0.92f, { 0, 0 }, 10 },
    { 0 },
    { 0 },
    { 1.0f, 0.25f, 1.0f, 0.25f, 0.5f, 0.92f, { 0, 0 }, 10 },
    { 0 },
};
u32 D_mission_overlay_8010B15C = 0x8FC30028;

s32 npcPhasedCraftUpdate(PhasedNpc *npc, u16 action, void *arg) {
    struct PhasedCraft *o;
    struct PhasedDatItem *it;
    PhasedHitMessage *hit;
    PhasedScriptMessage *msg;
    PhasedCurveParams *tbl;
    u8 *name;
    f32 dt;
    Mat4x3 m;
    f32 v[3];
    f32 out[3];

    o = npc->obj;
    switch (action) {
    case 1:
        o->item = arg;
        it = arg;
        o->mesh.inst = instantiateHobObjectByName((char *)it->meshName);
        o->variant = it->variant;
        o->frame.v.pos.v[0] = it->pos[0];
        o->frame.v.pos.v[1] = it->pos[1];
        o->frame.v.pos.v[2] = it->pos[2];
        setFrameFromEulerAngles(o->frame.m, it->ang[0], it->ang[1], it->ang[2]);
        o->frame.v.vel.v[0] = o->frame.v.vel.v[1] = o->frame.v.vel.v[2] = 0.0f;
        o->scale = it->scale[0];
        buildScaleMat34(o->mesh.view->mtx, it->scale[0], it->scale[1], it->scale[2]);
        rotateMat34X(o->mesh.view->mtx, it->ang[0]);
        rotateMat34Y(o->mesh.view->mtx, it->ang[1]);
        rotateMat34Z(o->mesh.view->mtx, it->ang[2]);
        translateMat34(o->mesh.view->mtx, o->frame.v.pos.v[0], o->frame.v.pos.v[1], o->frame.v.pos.v[2]);
        o->radius = o->mesh.inst->object_entry->afloat_list[2] * o->scale;
        npc->f8 = o;
        npc->mesh = (u32)(uintptr_t)o->mesh.inst;
        o->outOfRangeTicks = 0;
        o->bobPhase = ((f32)(rand() & 0x7F) - 64.0f) / 64.064064f;
        o->bobSpeed = 1.0f;
        o->slot58 = linkNpcIntoChain(gNpcCategoryHeads[14], (struct NpcContext *)npc);
        o->slot5A = linkNpcIntoChain(gNpcCategoryHeads[it->detailLevel == 1 ? 0x17 : it->detailLevel == 0 ? 0x16 : 0x15], (struct NpcContext *)npc);
        o->slot5C = linkNpcIntoChain(gNpcCategoryHeads[it->detailLevel == 1 ? 7 : 9], (struct NpcContext *)npc);
        if (it->wantsFourthSlot != 0) {
            o->slot5E = linkNpcIntoChain(gNpcCategoryHeads[it->detailLevel == 1 ? 13 : 12], (struct NpcContext *)npc);
        } else {
            o->slot5E = 0xFFFF;
        }
        createAndInitObject((struct ActorObject **)&o->actor, 0, (struct NpcContext *)npc, initPhasedCraftObject, 0);
        o->soundActive = 0;
        name = (u8 *)it + it->nameOff;
        if (*name != '-') {
            initActorAsType1(o->actor, getLevelDatItemByName((char *)name), o->pathSpeed, o->item->fA0, o->item->f98, o->item->f9C, 0);
            switch (o->variant) {
            case 0:
            case 1:
            case 3:
            case 4:
                updateActorFlags(o->actor, 0x14, 0);
                setType1ActorHeightOffset(o->actor, o->item->fA4);
                break;
            }
            switch (o->variant) {
            case 0:
                o->soundId = 0x78;
                o->soundActive = 1;
                sndAddEmitterEx(&o->sound, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 9.0f, 0.6f, 0xF, 0x52, 1, 0x78, 0);
                break;
            case 1:
                o->soundId = 0x7D;
                o->soundActive = 1;
                sndAddEmitterEx(&o->sound, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 18.0f, 0.8f, 0xF, 0x3D, 1, 0x7D, 0);
                break;
            case 2:
                o->soundId = 0x78;
                o->soundActive = 1;
                sndAddEmitterEx(&o->sound, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 15.0f, 0.6f, 0xF, 0x6B, 1, 0x78, 0);
                break;
            case 3:
                o->soundId = 0x7C;
                o->soundActive = 1;
                sndAddEmitterEx(&o->sound, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 15.0f, 0.6f, 0xF, 0x6C, 1, 0x7C, 0);
                break;
            }
        }
        tbl = gPhasedCraftPathParams;
        if (tbl[o->variant].f0 != 0.0f) {
            o->curve = (struct PhasedCurveCtx *)allocateCraftShadow(tbl[o->variant].fC * o->scale, tbl[o->variant].f8 * o->scale, tbl[o->variant].h1A);
            o->curve->f14 = tbl[o->variant].f0;
            o->curve->f4 = tbl[o->variant].f10 * o->scale;
            o->curve->f10 = tbl[o->variant].f4;
            o->curve->f18 = tbl[o->variant].f14;
        } else {
            o->curve = NULL;
        }
        break;
    case 2:
        if (o->soundActive == 1) {
            o->soundActive = 0;
            sndRemoveEmitter(&o->sound);
        }
        if (o->curve != NULL) {
            rs_free(o->curve);
        }
        initActorRenderDescriptorIfUninit((struct ActorObject *)o->actor, getNpcCurrentHealth((struct ActorObject *)o->actor) < 1, (struct UnkActorRenderDesc *)o->item, 0, (struct ObjectiveCallArgs *)&o->item->f70);
        clearPendingAndDestroyChildNpc((void **)&o->actor);
        releaseMeshInstance(o->mesh.inst);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        switch (o->state) {
        case 0:
            o->state = 1;
            /* fall through */
        case 1:
            checkDatTriggerZoneCrossings((struct MovingPoint *)o->frame.m, dt, (u16 *)((u8 *)o->item + 0x34));
            dispatchEffectByActorType(o->actor, dt);
            buildMat34FromFrame(o->mesh.view->mtx, o->frame.m, o->scale);
            o->bobPhase += dt * o->bobSpeed;
            if (o->bobPhase > 1.0f) {
                o->bobPhase -= 2.0f;
            }
            buildMat34FromFrame(m, o->frame.m, 1.0f);
            m[3][2] = 0.0f;
            m[3][1] = 0.0f;
            m[3][0] = 0.0f;
            v[2] = 0.0f;
            v[0] = 0.0f;
            v[1] = sinf(o->bobPhase * 3.1415927f) * o->item->bobAmplitude * 0.25f;
            transformVec3ByMat34(m, v, out);
            o->frame.v.pos.v[0] += out[0];
            o->frame.v.pos.v[1] += out[1];
            o->frame.v.pos.v[2] += out[2];
            break;
        case 2:
            spawnPhasedCraftDeathEffects(o);
            switch (o->variant) {
            case 0:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 20.0f, 0.8f, 0, 0x21, 0x7F, 0x50);
                break;
            case 1:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.8f, 0, 0x23, 0x7F, 0x50);
                break;
            case 2:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.8f, 0, 0x22, 0x7F, 0x50);
                break;
            case 3:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.8f, 0, 0x21, 0x7F, 0x50);
                break;
            case 4:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.8f, 0, 0x24, 0x7F, 0x50);
                break;
            }
            destroyNpcSlotByIndex(npc->slotIndex);
            return 1;
        }
        if (o->item->destroyWhenOutOfRange == 0 || isNpcWithinActiveReferenceRange(o->frame.v.pos.v)) {
            o->outOfRangeTicks = 0;
        } else if (++o->outOfRangeTicks > 0x14) {
            destroyNpcSlotByIndex(npc->slotIndex);
            return 1;
        }
        destroyObjectOwnedNpcSlot((struct ActorObject *)o->actor);
        return 1;
    case 4:
        if (o->soundActive != 0) {
            sndUpdateEmitter(&o->sound, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, o->soundId);
        }
        submitMeshInstanceIfVisible(((struct NpcRenderMsg *)arg)->ctx, o->mesh.inst, o->frame.v.pos.v, o->radius);
        if (o->curve != NULL) {
            updateCraftShadow(((struct NpcRenderMsg *)arg)->path, ((struct NpcRenderMsg *)arg)->ctx, (struct BankingBasis *)o->frame.m, (struct CraftShadow *)o->curve);
        }
        return 1;
    case 5:
        hit = arg;
        if (getNpcCurrentHealth((struct ActorObject *)o->actor) > 0) {
            spawnNpcHitImpactEffects(hit);
            switch (o->variant) {
            case 1:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.5f, 0, 0x2A, 0x7D, 0x50);
                break;
            case 3:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 12.0f, 0.5f, 0, 0x2A, 0x6E, 0x50);
                break;
            case 0:
            case 2:
            case 4:
                sndAddEmitter(0, (struct SndFVector *)o->frame.v.pos.v, (struct SndFVector *)o->frame.v.vel.v, 24.0f, 0.5f, 0, 0x2A, 0x6E, 0x50);
                break;
            }
            if (dealDamageToNpc((struct ActorObject *)o->actor, hit->damage) <= 0) {
                o->state = 2;
                unregisterAndFreeNpcSlot(o->slot58, (struct NpcContext *)npc);
                if (o->slot5E != 0xFFFF) {
                    unregisterAndFreeNpcSlot(o->slot5E, (struct NpcContext *)npc);
                }
                datItemSetObjectiveBooleanCount(o->item->f78, o->item->f7C, o->item->f70, o->item->f74, o->item->f80, o->item->f84);
                tallyMidDetailObject((struct NpcContext *)npc);
                clearPendingChildNpc((struct ActorObject *)o->actor);
                setObjectFlagBit4((struct NpcContext *)npc);
                if (o->soundActive == 1) {
                    o->soundActive = 0;
                    sndRemoveEmitter(&o->sound);
                }
            }
        }
        if (hit->projectileSlot != 0xFFFF) {
            destroyNpcSlotByIndex(hit->projectileSlot);
        }
        return 1;
    case 9:
        msg = arg;
        switch (msg->subKind) {
        case 1:
            setType1ActorParams(o->actor, msg->f0.f, msg->w8.b.b9, msg->w8.b.bA, msg->w8.b.b8, msg->f4.i);
            return 1;
        case 5:
            updateType1AnimRamp(o->actor, msg->f4.f, msg->w8.f, msg->fC, msg->b10);
            return 1;
        case 8:
            if (getNpcCurrentHealth((struct ActorObject *)o->actor) > 0) {
                unregisterAndFreeNpcSlot(o->slot5A, (struct NpcContext *)npc);
                o->slot5A = linkNpcIntoChain(gNpcCategoryHeads[msg->f0.i == 1 ? 0x17 : 0x16], (struct NpcContext *)npc);
                unregisterAndFreeNpcSlot(o->slot5C, (struct NpcContext *)npc);
                o->slot5C = linkNpcIntoChain(gNpcCategoryHeads[msg->f0.i == 1 ? 7 : 9], (struct NpcContext *)npc);
                if (o->slot5E != 0xFFFF) {
                    unregisterAndFreeNpcSlot(o->slot5E, (struct NpcContext *)npc);
                    if (o->item->wantsFourthSlot != 0) {
                        o->slot5E = linkNpcIntoChain(gNpcCategoryHeads[msg->f0.i == 1 ? 13 : 12], (struct NpcContext *)npc);
                    }
                }
                setObjectDetailLevel((struct ActorObject *)o->actor, msg->f0.i);
            }
            return 1;
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(npc, arg);
        break;
    }
    return 1;
}


void initPhasedCraftObject(struct NpcContext *self, void *unused1 UNUSED, struct UnkObjectSpawnData *unused2 UNUSED) {
    struct UnkChildNpcOwner *owner = (struct UnkChildNpcOwner *)self;
    struct UnkChildNpcCtx *ctx = owner->ctx;

    ctx->state = 0;
    ctx->pathSpeed = ctx->item->pathSpeed;
    setNpcHealth(ctx->actor, ctx->item->health, ctx->item);
    setObjectDetailLevel(ctx->actor, ctx->item->detailLevel);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_phased_destruction", fake_func_800E9AD8);

const u32 D_mission_overlay_800A86CC = 0x14610004;
