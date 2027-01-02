// The World Devastator and the NPCs mounted on it. npcWorldDevastatorUpdate is its handler (WdCtx: sway,
// vacuum pull toward its "vacu0" mouth, four destructible parts, collapse and fall); it spawns the turrets
// (worldDevastatorTurretNpcHandler, one per "tpt"/"btg"/"sdh"/"spt"/"btm" attach point, configured by
// gTurretTypeParams), the shield generator (npcShieldGeneratorUpdate) and four vortices (npcVortexUpdate).
// The turrets aim with aimOrientNpcTowardTarget and fire through the fireWdTurretTwinShot* handlers that
// initWdTurretActor installs.
#include "common.h"
#include "factor5_list.h"
#include "common_types.h"

#include "main/world_devastator.h"
#include "main/main_heap.h"
#include "PR/ultratypes.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/random_numbers.h"
#include "main/mesh_objects.h"
#include "main/heavy_mech_effects.h"
#include "main/explosion_effects.h"
#include "main/npc_spawn_groups.h"
#include "main/math_vec_trig.h"
#include "main/dat_file_loading.h"
#include "main/npc_slots.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/object_context_pool.h"
#include "main/debris_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/random_effect_npcs.h"
#include "main/terrain_sampling.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "mission_overlay/dat_event_triggers.h"
#include "main/craft_npc_spawning.h"
#include "main/object_collision.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "main/npc_cues_emitters.h"
#include "mission_overlay/player_craft_physics.h"

typedef struct {
    f32 x, y, z;
} WdVec3;

/* one row of a frame, as a struct so that a row can be copied whole */
typedef struct {
    f32 v[3];
} WdRow;

Vec3f gTurretTypeForwardAxis = {0.0f, 0.0f, 1.0f};

struct TurretTypeParams {
    char *nodeNames[3];
    Vec3f aimOffset;
    Vec3f shotScale;
    f32 shotSpeed;
    f32 yawMin;
    f32 yawMax;
    f32 pitchMin;
    f32 pitchMax;
    f32 recoilDist;
};

struct TurretTypeParams gTurretTypeParams[] = {
    {{"top_tran", "barrel_t", "rohr_tra"},
     {0.064567f, 7.99805f, -0.1937f}, {1.0f, 1.0f, 1.0f},
     10.0f, -181.0f, 181.0f, 0.0f, 60.0f, -2.0f},
    {{"top_tran", "barrel_t", "rohr_tra"},
     {1.74563f, 6.63377f, 0.0f}, {1.0f, 1.0f, 1.0f},
     10.0f, -181.0f, 181.0f, -10.0f, 181.0f, -2.0f},
    {{"top_tran", "barrel_t", "rohr_tra"},
     {0.0f, 0.0f, 0.802509f}, {1.0f, 1.0f, 1.0f},
     10.0f, -25.0f, 25.0f, -7.0f, 7.0f, -2.0f},
    {{"top_tran", "barrel_t", "rohr_tra"}, 
     {-3.30829f, 13.6873f, 0.0f}, {1.0f, 1.0f, 1.0f},
     10.0f, -181.0f, 181.0f, -20.0f, 70.0f, -2.0f},
    {{"top_tran", "larm_tra", "rarm_tra"},
     {-3.27379f, 5.40009f, 0.0f}, {1.0f, 1.0f, 1.0f},
     5.0f, -181.0f, 181.0f, 0.0f, 70.0f, 0.0f},
};

u32 data_pad_7CEA0[] = {
    0x00000000,
    0x24020271,
};

struct WdTurretInitCtx {
    f32 frame[4][3];
    u8 *mesh;
    struct WdTurretTemplate *tmpl;
    struct ActorObject *actor;
    u8 *nodes[3];
    u8 *meshNodes[3];
    f32 mat[4][3];
    f32 scale;
    f32 radius;
    f32 yaw;
    f32 pitch;
    f32 turnRate;
    f32 recoilPhase;
    s32 recoil;
    s32 shotsLeft;
    s16 type;
    u16 link;
    u16 slotCat14;
    u16 slotCat6;
    s16 state;
    s16 muzzleIndex;
};

struct WdTurretShotCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    void *mesh;
    void *tmpl;
    void *actor;
    u8 pad3C[offsetof(struct WdTurretInitCtx, recoilPhase) - offsetof(struct WdTurretInitCtx, nodes)];
    s32 recoilPhase;
    u8 pad9C[0xA4 - 0x9C];
    s16 type;
};

struct WdTurretShotOwner {
    u8 pad0[offsetof(struct NpcContext, ctx)];
    struct WdTurretShotCtx *ctx;
};

extern char gTurretMuzzleAttachPoint[];
struct SndEmitter;
struct SndFVector;

struct WdTurretTemplate {
    u8 pad00[0x60];
    u8 healthData[0x98 - 0x60];
    f32 gunBurstDuration;
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
};

struct WdTurretInitOwner {
    u8 pad0[offsetof(struct NpcContext, ctx)];
    struct WdTurretInitCtx *ctx;
};

extern s32 gMissionDifficulty;

void initWdTurretActor(struct NpcContext *self, void *unused1 UNUSED, struct UnkObjectSpawnData *unused2 UNUSED) {
    struct WdTurretInitOwner *owner = (struct WdTurretInitOwner *)self;
    struct WdTurretInitCtx *ctx = owner->ctx;
    struct WdTurretTemplate *tmpl = ctx->tmpl;
    f32 b;
    f32 a;
    f32 c;
    f32 d;

    ctx->state = 0;
    ctx->actor->status.b.hasSpawnData = 1;
    setNpcHealth(ctx->actor, (s32 *)tmpl->healthData, 0);
    ctx->turnRate = (gMissionDifficulty + (f32 *)tmpl)[0x88 / 4] * 30.0f;
    ctx->recoil = 0;
    ctx->muzzleIndex = 0;
    ctx->recoilPhase = 1.0f;
    a = (gMissionDifficulty + (f32 *)tmpl)[0x84 / 4];
    b = (gMissionDifficulty + (f32 *)tmpl)[0x8C / 4];
    c = (gMissionDifficulty + (f32 *)tmpl)[0x90 / 4];
    d = (gMissionDifficulty + (f32 *)tmpl)[0x94 / 4];
    if (ctx->type != 4) {
        if (b > 50.0f) {
            b = 50.0f;
        }
        if (d > 50.0f) {
            d = 50.0f;
        }
        if (a > 70.0f) {
            a = 70.0f;
        }
        if (c > 70.0f) {
            c = 70.0f;
        }
    }
    initActorTargeting(ctx->actor, a, b, c, d);
    switch (ctx->type) {
        case 0:
            initActorGun(ctx->actor, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireWdTurretTwinShot, 0, gTurretTypeParams[ctx->type].shotSpeed, 15.0f, 0);
            break;
        case 1:
            initActorGun(ctx->actor, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireWdTurretAlternatingShot, 0, gTurretTypeParams[ctx->type].shotSpeed,
                                    15.0f, 0);
            break;
        case 2:
            initActorGun(ctx->actor, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireWdTurretTwinShotType2, 0, gTurretTypeParams[ctx->type].shotSpeed, 15.0f, 0);
            break;
        case 3:
            initActorGun(ctx->actor, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireWdTurretTripleMuzzleShot, 0, gTurretTypeParams[ctx->type].shotSpeed,
                                    15.0f, 0);
            break;
        case 4:
            initActorGun(ctx->actor, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireWdTurretGuidedShot, 0, gTurretTypeParams[ctx->type].shotSpeed,
                                    50.0f, 0);
            ctx->shotsLeft = (gMissionDifficulty + (s32 *)tmpl)[0xA8 / 4];
            break;
    }
    setObjectDetailLevel(ctx->actor, 1);
}

INCLUDE_RODATA("asm/nonmatchings/main/world_devastator", gTurretMuzzleAttachPoint);

s32 fireWdTurretTwinShot(struct WdTurretShotOwner *self) {
    struct WdTurretShotCtx *ctx = self->ctx;
    Mat4x3 buf0;
    Mat4x3 buf1;
    Mat4x3 buf2;
    f32 t0;
    f32 t1;
    u8 r;

    computeAttachPointTransform(ctx->mesh, gTurretMuzzleAttachPoint, 0, buf0[0], buf2, 0);
    computeAttachPointTransform(ctx->mesh, gTurretMuzzleAttachPoint, 1, buf1[0], buf2, 1);
    r = checkGunLineOfFireAhead(ctx->actor, (u8 *)buf0, 0.5f, 0, &t0);
    if (r == 1 && checkGunLineOfFireAhead(ctx->actor, (u8 *)buf1, 0.5f, 0, &t1) == r) {
        triggerCueWithSlotEffect(ctx->actor, 2, buf0[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t0);
        triggerCueWithSlotEffect(ctx->actor, 2, buf1[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t1);
        sndAddEmitter(0, (struct SndFVector *)ctx->frame[0], (struct SndFVector *)ctx->frame[3], 12.0f, 0.3f, 0, 0x16, 0x6E, 0x3C);
        ctx->recoilPhase = 0;
    }
    return 0;
}

s32 fireWdTurretTwinShotType2(struct WdTurretShotOwner *self) {
    struct WdTurretShotCtx *ctx = self->ctx;
    Mat4x3 buf0;
    Mat4x3 buf1;
    Mat4x3 buf2;
    f32 t0;
    f32 t1;
    u8 r;

    computeAttachPointTransform(ctx->mesh, gTurretMuzzleAttachPoint, 0, buf0[0], buf2, 0);
    computeAttachPointTransform(ctx->mesh, gTurretMuzzleAttachPoint, 1, buf1[0], buf2, 1);
    r = checkGunLineOfFireAhead(ctx->actor, (u8 *)buf0, 0.5f, 0, &t0);
    if (r == 1 && checkGunLineOfFireAhead(ctx->actor, (u8 *)buf1, 0.5f, 0, &t1) == r) {
        triggerCueWithSlotEffect(ctx->actor, 2, buf0[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t0);
        triggerCueWithSlotEffect(ctx->actor, 2, buf1[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t1);
        sndAddEmitter(0, (struct SndFVector *)ctx->frame[0], (struct SndFVector *)ctx->frame[3], 12.0f, 0.3f, 0, 0x16, 0x6E, 0x3C);
        ctx->recoilPhase = 0;
    }
    return 0;
}

s32 fireWdTurretTripleMuzzleShot(struct WdTurretShotOwner *self, s32 muzzle) {
    struct WdTurretShotCtx *ctx = self->ctx;
    Mat4x3 buf;
    f32 t;

    if (muzzle != 2) {
        setActorGunBarrelDelay(ctx->actor, 0.06666667f, 0);
        computeAttachPointTransform(ctx->mesh, "a_b_c", muzzle, buf[0], 0, 0);
    } else {
        computeAttachPointTransform(ctx->mesh, "a_b_c", 2, buf[0], 0, 0);
    }
    if (checkGunLineOfFireAhead(ctx->actor, (u8 *)buf, 0.5f, 0, &t) == 1) {
        triggerCueWithSlotEffect(ctx->actor, 2, buf[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t);
        sndAddEmitter(0, (struct SndFVector *)ctx->frame[0], (struct SndFVector *)ctx->frame[3], 12.0f, 0.3f, 0, 0x16, 0x6E, 0x3C);
        ctx->recoilPhase = 0;
    }
    return 0;
}

s32 fireWdTurretAlternatingShot(struct WdTurretShotOwner *self, s32 muzzle) {
    struct WdTurretShotCtx *ctx = self->ctx;
    Mat4x3 buf;
    f32 t;

    switch (muzzle) {
        case 0:
            setActorGunBarrelDelay(ctx->actor, 0.033333335f, 0);
        case 1:
            computeAttachPointTransform(ctx->mesh, gTurretMuzzleAttachPoint, muzzle, buf[0], 0, 0);
    }
    if (checkGunLineOfFireAhead(ctx->actor, (u8 *)buf, 0.5f, 0, &t) == 1) {
        triggerCueWithSlotEffect(ctx->actor, 2, buf[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                 gTurretTypeParams[ctx->type].shotSpeed, t);
        sndAddEmitter(0, (struct SndFVector *)ctx->frame[0], (struct SndFVector *)ctx->frame[3], 12.0f, 0.3f, 0, 0x16, 0x6E, 0x3C);
        ctx->recoilPhase = 0;
    }
    return 0;
}

struct WdGuidedTurretTemplate {
    u8 pad00[0xAC];
    s32 guided;           /* send the guided shot its target and homing delay */
    s32 steerPeriodFrames[1];
    f32 maxTargetHeight;  /* times 0.25: no shot at a target higher than this */
    f32 homingDelay;
    s32 requiredBoolean;
    s32 requiredCounter;
    s32 requiredCount;
};

struct WdGuidedShotCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    void *mesh;
    struct WdGuidedTurretTemplate *tmpl;
    void *actor;
    u8 pad3C[offsetof(struct WdTurretInitCtx, shotsLeft) - offsetof(struct WdTurretInitCtx, nodes)];
    s32 shotsLeft;
    s16 type;
    u8 padA6[0xAE - 0xA6];
    s16 muzzleIndex;
};

struct WdGuidedShotOwner {
    u8 pad0[offsetof(struct NpcContext, ctx)];
    struct WdGuidedShotCtx *ctx;
};

struct WdGuidedSetMsg {
    s16 id;
    s16 target;
    f32 steerPeriod;
    s32 lifetime;
    s32 maxSpeed;
    f32 turnRate;
    u8 avoidTerrain;
    f32 value;
};

extern s32 gObjectiveCounts[0x80];
extern u8 gObjectiveBooleans[0x80];
extern s32 gMissionDifficulty;

s32 fireWdTurretGuidedShot(struct WdGuidedShotOwner *self) {
    struct WdGuidedShotCtx *ctx = self->ctx;
    struct WdGuidedTurretTemplate *tmpl;
    Mat4x3 buf;
    struct WdGuidedSetMsg ev;
    f32 t;
    char done; /* needed to match: char, not s32 */
    u16 slot;
    f32 *m;
    f32 f;

    tmpl = ctx->tmpl;
    done = 0;
    if (tmpl->requiredBoolean != 0 && gObjectiveBooleans[tmpl->requiredBoolean - 1] == 0) {
        return done;
    }
    if (tmpl->requiredCounter != 0 && gObjectiveCounts[tmpl->requiredCounter - 1] < tmpl->requiredCount) {
        return 0;
    }
    m = getObjectMeshTransformOrLocal(ctx->actor, buf);
    if (ctx->tmpl->maxTargetHeight * 0.25f < m[1]) {
        return 0;
    }
    computeAttachPointTransform(ctx->mesh, ctx->muzzleIndex < 2 ? gTurretMuzzleAttachPoint : "c_d", ctx->muzzleIndex & 1, buf[0], 0, 0);
    ctx->muzzleIndex = (ctx->muzzleIndex + 1) % 4;
    if (checkGunLineOfFireAhead(ctx->actor, (u8 *)buf, 0.5f, 0, &t) != 1) {
        return done;
    }
    ev.id = 0;
    ev.target = getActorTargetSlot(ctx->actor);
    ev.steerPeriod = 0.0f;
    f = (gMissionDifficulty + (s32 *)ctx->tmpl)[0xB0 / 4] * 0.033333335f;
    ev.lifetime = 0;
    ev.maxSpeed = 0;
    ev.turnRate = -1.0f;
    ev.avoidTerrain = 0;
    ev.steerPeriod = f;
    slot = triggerCueWithSlotEffect(ctx->actor, 0xB, buf[0], gTurretTypeParams[ctx->type].shotScale, 0,
                                    gTurretTypeParams[ctx->type].shotSpeed, t);
    if (ctx->tmpl->guided != 0) {
        slotDispatcherIter(slot, 0xA, &ev);
        ev.id = 4;
        ev.value = ctx->tmpl->homingDelay;
        slotDispatcherIter(slot, 0xA, &ev);
    }
    sndAddEmitter(0, (struct SndFVector *)ctx->frame[0], (struct SndFVector *)ctx->frame[3], 12.0f, 0.3f, 0, 0x16, 0x6E, 0x3C);
    if (--ctx->shotsLeft == 0) {
        done = 1;
    }
    return done;
}

struct WdTurretAimCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    u8 pad30[offsetof(struct WdTurretInitCtx, actor) - sizeof(Mat4x3)];
    void *actor;
    u8 pad3C[offsetof(struct WdTurretInitCtx, scale) - offsetof(struct WdTurretInitCtx, nodes)];
    f32 radius;
    u8 pad88[4];
    f32 yaw;
    f32 pitch;
    f32 turnRate;
    u8 pad98[0xA4 - 0x98];
    s16 type;
};


void aimOrientNpcTowardTarget(struct WdTurretAimCtx *turret, f32 dt) {
    f32 m[4][3];
    f32 inv[4][3];
    f32 dir[3];
    f32 fwd[3];
    f32 rel[3];
    Mat4x3 buf;
    f32 axis[3];
    f32 q[4];
    f32 cr[3];
    WdRow a;
    WdRow b;
    f32 ang;
    f32 lim;
    f32 dot UNUSED;
    f32 len;
    u8 r;

    r = isPendingChildNpcActive(turret->actor);
    if (r == 1 && computeActorAnchorDeltaAfterLOS(turret->actor) == r) {
        predictTargetLeadPosition(turret->frame[0], (f32 (*)[3])getObjectMeshTransformOrLocal(turret->actor, buf),
                                                     gTurretTypeParams[turret->type].shotSpeed, rel);
        buildMat34FromFrame(m, turret->frame, 1.0f);
        mat3x3InverseInto(inv, m);
        transformVec3ByMat34(inv, rel, fwd);
        fwd[0] += gTurretTypeParams[turret->type].aimOffset[0] * turret->radius;
        fwd[1] += gTurretTypeParams[turret->type].aimOffset[1] * turret->radius;
        fwd[2] += gTurretTypeParams[turret->type].aimOffset[2] * turret->radius;
        vec3NormalizeInto(dir, fwd);
        buildRotationMatrixX(m, turret->pitch);
        rotateMat34Y(m, turret->yaw);
        transformVec3ByMat34(m, gTurretTypeForwardAxis, fwd);
        ang = acosfApprox(vec3Dot(fwd, dir)) * 57.29578f;
        if (ang > 0.001f) {
            lim = turret->turnRate * dt;
            if (lim < ang) {
                ang = lim;
            }
            vec3Cross(axis, fwd, dir);
            normalize_vector(axis);
            quatFromAxisAngle(q, axis, ang);
            rotateVec3ByQuat(q, fwd, dir);
            axis[1] = 0.0f;
            axis[0] = dir[0];
            axis[2] = dir[2];
            ang = acosfApprox(vec3Dot(gTurretTypeForwardAxis, axis) / (vec3Length(gTurretTypeForwardAxis) * vec3Length(axis))) * 57.29578f;
            a = *(WdRow *)gTurretTypeForwardAxis;
            a.v[1] = 0.0f;
            b = *(WdRow *)axis;
            b.v[1] = 0.0f;
            vec3Cross(cr, a.v, b.v);
            if (!(cr[1] >= 0.0f)) {
                ang = -ang;
            }
            buildRotationMatrixY(m, -ang);
            transformVec3ByMat34(m, dir, axis);
            axis[0] = 0.0f;
            turret->yaw = ang;
            len = acosfApprox(vec3Dot(gTurretTypeForwardAxis, axis) / (vec3Length(gTurretTypeForwardAxis) * vec3Length(axis))) * 57.29578f;
            if (!(axis[1] <= 0.0f)) {
                len = -len;
            }
            turret->pitch = len;
            if (gTurretTypeParams[turret->type].yawMax < turret->yaw) {
                turret->yaw = gTurretTypeParams[turret->type].yawMax;
            } else if (turret->yaw < gTurretTypeParams[turret->type].yawMin) {
                turret->yaw = gTurretTypeParams[turret->type].yawMin;
            }
            if (gTurretTypeParams[turret->type].pitchMax < turret->pitch) {
                turret->pitch = gTurretTypeParams[turret->type].pitchMax;
            } else if (turret->pitch < gTurretTypeParams[turret->type].pitchMin) {
                turret->pitch = gTurretTypeParams[turret->type].pitchMin;
            }
        }
    } else {
        clearPendingChildNpc(turret->actor);
    }
}

struct WdActorObject {
    u8 pad000[offsetof(struct ActorObject, npcSlot)];
    u16 ownerSlot;
};


struct WdTemplateTurretView {
    u8 pad00[0x28];
    f32 scaleX;
    u8 pad2C[0xBC - 0x2C];
    u8 healthData[0x10];
    u8 padCC[0xE4 - 0xCC];
    s32 tptNameOffset;
    s32 sdhNameOffset;
    s32 btgNameOffset;
    s32 btmNameOffset;
    s32 sptNameOffset;
};

struct WdTurretSpawnCtx {
    u8 pad00[0x30];
    void *mesh;
    struct WdTemplateTurretView *tmpl;
    struct WdActorObject *obj;
    u8 pad3C[0x128 - 0x3C];
    u8 audio1[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audio2[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 pad1B0[4];
    u16 emitterCount;
    u16 emitter[0x20];
    u16 shieldGen;
};

struct WdTurretSpawn {
    void *datItem;
    Mat4x3 frame;
    f32 scale;
    u16 parent;
    s16 type;
    u8 pad3C[4];
};

struct WdShieldSpawn {
    Mat4x3 frame;
    f32 scale;
    u8 healthData[0x10];
    u16 parent;
    u8 pad46[2];
};

struct WdNpcContextView {
    u8 pad00[0xC];
    void *unk0C;
    u8 pad10[0x19 - 0x10];
    u8 priority;
};

/* These two handlers take their own pointer types; given the npc_update form (as the other handlers are),
   their register allocation changes, so they are cast where they are registered. */
struct NpcContext;
s32 worldDevastatorTurretNpcHandler(u8 *, u16, u8 *);
struct WdNpcSelf;
s32 npcShieldGeneratorUpdate(struct WdNpcSelf *, u16, void *);

void spawnWorldDevastatorTurrets(struct WdTurretSpawnCtx *wd) {
    u8 name[0x10];
    struct WdTurretSpawn av;
    struct WdShieldSpawn sh;
    void *items[5];
    f32 rate;
    s32 i;
    u16 slot;
    u32 tag;
    u8 ok;

    rate = 0.033333335f;
    do { // needed to match: keeps the rate store first and its lwc1 above the prologue
        av.scale = wd->tmpl->scaleX;
    } while (0);
    items[0] = getLevelDatItemByName((char *)(wd->tmpl->tptNameOffset + (s32)wd->tmpl));
    items[1] = getLevelDatItemByName((char *)(wd->tmpl->sdhNameOffset + (s32)wd->tmpl));
    items[2] = getLevelDatItemByName((char *)(wd->tmpl->btgNameOffset + (s32)wd->tmpl));
    items[3] = getLevelDatItemByName((char *)(wd->tmpl->btmNameOffset + (s32)wd->tmpl));
    items[4] = getLevelDatItemByName((char *)(wd->tmpl->sptNameOffset + (s32)wd->tmpl));
    av.parent = wd->obj->ownerSlot;
    for (i = 0; i < 5; i++) {
        if (items[i] == NULL) {
            return;
        }
    }
    wd->emitterCount = 0;
    for (ok = readFirstAttachPoint(wd->mesh, (struct UnkNameTreeCursor *)name); ok != 0; ok = readNextAttachPoint((struct UnkNameTreeCursor *)name)) {
        computeAttachPointTransform(wd->mesh, (char *)name, 0, av.frame[0], 0, 0);
        tag = name[0] << 24 | name[1] << 16 | name[2] << 8;
        // Each tag has its own spawn call; cross-jumping merges them later. Five copies of the handler
        // address in the loop are what make loop.c hoist its %hi (and &av) out of the loop.
        if (tag == 0x73707400) { // "spt"
            av.type = 3;
            av.datItem = items[4];
            slot = spawnNpcOfType((npc_update)worldDevastatorTurretNpcHandler, &av, 2,
                                  getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
        } else if (tag == 0x62746D00) { // "btm"
            av.type = 4;
            av.datItem = items[3];
            slot = spawnNpcOfType((npc_update)worldDevastatorTurretNpcHandler, &av, 2,
                                  getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
        } else if (tag == 0x73646800) { // "sdh"
            av.type = 2;
            av.datItem = items[1];
            slot = spawnNpcOfType((npc_update)worldDevastatorTurretNpcHandler, &av, 2,
                                  getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
        } else if (tag == 0x74707400) { // "tpt"
            av.type = 0;
            av.datItem = items[0];
            slot = spawnNpcOfType((npc_update)worldDevastatorTurretNpcHandler, &av, 2,
                                  getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
        } else if (tag == 0x62746700) { // "btg"
            av.type = 1;
            av.datItem = items[2];
            slot = spawnNpcOfType((npc_update)worldDevastatorTurretNpcHandler, &av, 2,
                                  getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
        } else {
            continue;
        }
        if (slot != 0xFFFF) {
            slotDispatcherIter(slot, 3, &rate);
            wd->emitter[(s16)wd->emitterCount++] = slot;
        }
    }
    zmemcpy(sh.healthData, wd->tmpl->healthData, 0x10);
    sh.scale = wd->tmpl->scaleX;
    sh.parent = wd->obj->ownerSlot;
    computeAttachPointTransform(wd->mesh, "shld", 0, sh.frame[0], 0, 0);
    wd->shieldGen = spawnNpcOfType((npc_update)npcShieldGeneratorUpdate, &sh, 2, getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
    slotDispatcherIter(wd->shieldGen, 3, &rate);
}

struct WdVecFrame {
    f32 pos[3];
    f32 fwd[3];
    f32 up[3];
    f32 vel[3];
};

struct WdVortexSpawn {
    struct WdVecFrame tex;
    f32 scale[3];
    u16 parent;
    s16 idx;
    void *src;
    u8 pad34[4];
};

struct WdShieldPartSpawn {
    struct WdVecFrame tex;
    f32 scale[3];
    u16 parent;
    char *name;
    u8 pad44[4];
};

struct WdTemplateScaleView {
    u8 pad00[0x28];
    f32 scaleX;
    f32 scaleY;
    f32 scaleZ;
};

struct WdVortexSpawnCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    void *mesh;
    struct WdTemplateScaleView *tmpl;
    struct WdActorObject *obj;
    u8 pad3C[0xA8 - 0x3C];
    f32 partPos[4][3];
    u8 padD8[0xFC - 0xD8];
    u16 vortex[4];
    u16 deadVortex[4];
    u16 shieldPart[4];
    u16 partNpc[4];
    u16 partEffect[4];
};

extern u8 gCinematicActive;
int sprintf(char *, const char *, ...);
struct WdNpcSelf;
s32 npcVortexUpdate(struct WdNpcSelf *, u16, void *);
s32 attachedShieldNpcHandler(struct NpcContext *, u16, void *); /* main/shield_ripple_npcs */

/* v.src is set only in cinematic mode (gCinematicActive != 0), as in the original. npcVortexUpdate copies it
 * to s->cinematicMesh on message 1 but reads it only under the same flag (message 3). The flag is set for the whole
 * of cinematicLoopBody and cleared after its resources are freed, so it cannot change while a vortex lives. */
void spawnWorldDevastatorVortices(struct WdVortexSpawnCtx *wd, void *cinematicMesh) {
    char name[8];
    f32 rel[3];
    f32 m[4][3];
    f32 inv[4][3];
    struct WdVortexSpawn v;
    struct WdShieldPartSpawn h;
    f32 rate;
    s32 i;
    void *src;

    rate = 0.033333335f;
    if (gCinematicActive == 0) {
        v.scale[0] = wd->tmpl->scaleX * 100.0f;
        v.scale[1] = wd->tmpl->scaleX * 100.0f;
        v.scale[2] = wd->tmpl->scaleX * 100.0f;
        v.parent = wd->obj->ownerSlot;
    } else {
        v.parent = 0xFFFF;
        v.src = cinematicMesh;
        v.scale[0] = 5.0f;
        v.scale[1] = 5.0f;
        v.scale[2] = 5.0f;
    }
    for (i = 0; i < 4; i++) {
        src = cinematicMesh;
        name[0] = '0';
        name[1] = i + '1';
        name[2] = 0;
        if (gCinematicActive == 0) {
            src = wd->mesh;
        }
        computeAttachPointTransform(src, name, 0, (f32 *)&v.tex, 0, 0);
        v.idx = i;
        v.tex.up[0] = -v.tex.up[0];
        v.tex.up[1] = -v.tex.up[1];
        v.tex.up[2] = -v.tex.up[2];
        if (gCinematicActive == 0) {
            wd->vortex[i] = spawnNpcOfType((s32 (*)(struct NpcContext *, u16, void *))npcVortexUpdate, &v, 4, getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
            slotDispatcherIter(wd->vortex[i], 3, &rate);
            wd->deadVortex[i] = 0xFFFF;
        } else {
            slotDispatcherIter(spawnNpcOfType((s32 (*)(struct NpcContext *, u16, void *))npcVortexUpdate, &v, 4, 0x56), 3, &rate);
        }
        if (gCinematicActive == 0) {
            v.tex.pos[1] -= v.scale[1] * 0.25f;
            wd->partNpc[i] = spawnInheritedNpcVariantB(wd->obj->ownerSlot, &v);
            buildMat34FromFrame(m, wd->frame, 1.0f);
            m[3][0] = m[3][1] = m[3][2] = 0.0f;
            mat3x3InverseInto(inv, m);
            rel[0] = v.tex.pos[0] - wd->frame[0][0];
            rel[1] = v.tex.pos[1] - wd->frame[0][1];
            rel[2] = v.tex.pos[2] - wd->frame[0][2];
            transformVec3ByMat34(inv, rel, wd->partPos[i]);
            h.scale[0] = wd->tmpl->scaleX * 100.0f;
            h.scale[1] = wd->tmpl->scaleY * 100.0f;
            h.scale[2] = wd->tmpl->scaleZ * 100.0f;
            h.parent = wd->obj->ownerSlot;
            h.name = name;
            sprintf(name, "wshld%d", (int)(i + 1));
            h.tex = v.tex;
            h.tex.pos[1] += h.scale[1] * 0.08f;
            wd->shieldPart[i] = spawnNpcOfType(attachedShieldNpcHandler, &h, 4,
                                             getNpcContextByIndex(wd->obj->ownerSlot)->priority + 1);
            slotDispatcherIter(wd->shieldPart[i], 3, &rate);
            wd->partEffect[i] = 0xFFFF;
        }
    }
}

/* A force field for the vacuum debris emitters (EmitterForceField in npc_spawn_groups.c). */
struct WdForceField {
    WdVec3 pos;
    f32 vel[3];
    f32 radiusSq;
    f32 pull;
    u8 isAttractor;
};

#include "npc_common.h"

/* The level dat item a World Devastator is placed from. */
struct WdTemplate {
    u8 unk00[0x10];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1E];                    /* 0x34: to checkDatTriggerZoneCrossings */
    struct ObjectiveCallArgs objective;  /* 0x70: on death */
    s32 destroyOutOfRange;                          /* 0x88: destroy when out of range */
    s32 nameOffset;                     /* 0x8C */
    f32 pathSpeed;                          /* 0x90 */
    f32 pathOffsetDist;                          /* 0x94 */
    f32 pathOffsetAngle;                          /* 0x98 */
    f32 pathStartTime;                          /* 0x9C */
    f32 pathHeightOffset;                          /* 0xA0: setType1ActorHeightOffset */
    f32 swayAmp;                        /* 0xA4 */
    u8 padA8[0xB4 - 0xA8];
    s32 detail;                         /* 0xB4: detail level */
    s32 linkSlotCat12;                          /* 0xB8 */
    u8 padBC[4];
    struct ObjectiveCallArgs objective2; /* 0xC0: when the shield generator is destroyed */
};

/* Rows: position, forward, up, velocity. */
union WdFrame {
    Mat4x3 m;
    WdVec3 row[4];
};

/* World Devastator context (rs_malloc 0x2F4 in message 1). The leading part is shared with
 * tiltWorldDevastatorForDeadParts, updateWorldDevastatorFall, settleWorldDevastatorWreck and the emitter spawners, which view it
 * through their own partial structs. */
struct WdCtx {
    union WdFrame frame;             /* 0x000 */
    struct MeshInstance *mesh; /* 0x030 */
    struct WdTemplate *tmpl;         /* 0x034 */
    void *obj;                             /* 0x038 */
    f32 radius;                            /* 0x03C */
    f32 scale;                             /* 0x040 */
    f32 scaleY;                            /* 0x044 */
    u8 pad48[4];
    u16 slotCat14;                         /* 0x04C: NPC slot ids, by category list */
    u16 slotCat24;                         /* 0x04E: category 24, or 25 at detail level 1 */
    u16 slotCat5;
    u16 slotCat12;                         /* 0x052: category 12 (13 at detail 1) when tmpl->linkSlotCat12 */
    f32 sway;                              /* 0x054: -1..1 */
    f32 swaySpeed;                         /* 0x058 */
    u8 pad5C[0xD9 - 0x5C];
    u8 collapsing;                         /* 0x0D9: set by tiltWorldDevastatorForDeadParts */
    u8 padDA[2];
    f32 vacuumDot;                         /* 0x0DC */
    f32 vacuumRange;                       /* 0x0E0 */
    f32 vacuumPull;                        /* 0x0E4 */
    s32 partHealth[4];                     /* 0x0E8 */
    u8 shieldUp;                           /* 0x0F8 */
    u8 partsDead;                          /* 0x0F9: bit per destroyed part */
    s16 partsDeadCount;                    /* 0x0FA */
    u16 vortex[4];                         /* 0x0FC */
    u16 deadVortex[4];                     /* 0x104 */
    u16 shieldPart[4];                     /* 0x10C */
    u16 partNpc[4];                        /* 0x114: the intact part NPCs (spawnInheritedNpcVariantB) */
    u16 partEffect[4];                     /* 0x11C: a destroyed part falling off (spawnHeavyMechSubEffect) */
    s32 outOfRange;                        /* 0x124 */
    u8 audio1[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audio2[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audio1Active;                       /* 0x1B0 */
    u8 audio2Active;                       /* 0x1B1 */
    s16 state;                             /* 0x1B2 */
    s16 emitterCount;                      /* 0x1B4 */
    u16 emitter[0x20];                     /* 0x1B6 */
    u16 shieldGen;                         /* 0x1F6 */
    union WdFrame savedFrame;        /* 0x1F8 */
    struct WdForceField seg[4];         /* 0x228 */
    f32 vacuumTimer;                       /* 0x2B8 */
    struct GlowNode dat;                    /* 0x2BC */
}; // size = 0x2F4

/* Looks up the World Devastator's "vacu0" node (the vacuum mouth: position row, then facing row). The target has
 * the "vacu0" string here, between the literals of spawnWorldDevastatorVortices and
 * tiltWorldDevastatorForDeadParts: an inline's strings are emitted where it is defined. Message 4 calls
 * computeAttachPointTransform directly (through this inline its out pointer would be kept in a saved register). */
static inline void wdLookupVacuumNode(struct WdCtx *ctx, f32 *out) {
    computeAttachPointTransform(ctx->mesh, "vacu0", 0, out, NULL, 0);
}

struct WdTiltCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    u8 pad30[offsetof(struct WdCtx, pad5C) - sizeof(Mat4x3)];
    f32 tiltAngle;
    f32 tiltPhase;
    f32 tiltRate;
    f32 tiltAmplitude;
    f32 tiltBlend;
    f32 tiltQuat[4];
    f32 tiltTargetQuat[4];
    f32 tiltAxis[3];
    u8 pad9C[0xA8 - 0x9C];
    f32 part0Pos[3];
    f32 part1Pos[3];
    f32 part2Pos[3];
    f32 part3Pos[3];
    u8 firstDeadParts;
    u8 collapsing;
    u8 padDA[0xF9 - 0xDA];
    u8 partsDead;
    s16 partsDeadCount;
};

f32 sinf(f32);

// Every branch writes its quat rotate / copy tail out in full; cross-jumping merges the tails afterwards.
// Sharing one tail through a quat pointer variable swaps s0/s1 (the pointer becomes a global pseudo).
void tiltWorldDevastatorForDeadParts(struct WdTiltCtx *wd, f32 dt) {
    f32 m[4][3];
    f32 q[4];
    WdRow tmp;
    f32 a[3];
    f32 b[3];
    s32 flags UNUSED;
    f32 ang;

    buildMat34FromFrame(m, wd->frame, 1.0f);
    switch (wd->partsDeadCount) {
        case 0:
            break;
        case 1:
            wd->firstDeadParts = wd->partsDead;
            if (wd->partsDead & 5) {
                if (wd->partsDead & 1) {
                    transformVec3ByMat34(m, wd->part1Pos, a);
                    transformVec3ByMat34(m, wd->part3Pos, b);
                } else {
                    transformVec3ByMat34(m, wd->part1Pos, b);
                    transformVec3ByMat34(m, wd->part3Pos, a);
                }
            } else if (wd->partsDead & 2) {
                transformVec3ByMat34(m, wd->part0Pos, b);
                transformVec3ByMat34(m, wd->part2Pos, a);
            } else {
                transformVec3ByMat34(m, wd->part0Pos, a);
                transformVec3ByMat34(m, wd->part2Pos, b);
            }
            wd->tiltAxis[0] = b[0] - a[0];
            wd->tiltAxis[1] = b[1] - a[1];
            wd->tiltAxis[2] = b[2] - a[2];
            wd->tiltPhase += dt * wd->tiltRate;
            if (wd->tiltPhase > 0.5f) {
                wd->tiltPhase = 0.5f;
            }
            wd->tiltAngle = sinf(wd->tiltPhase * 3.1415927f) * wd->tiltAmplitude;
            quatFromAxisAngleSafe(wd->tiltQuat, wd->tiltAxis, wd->tiltAngle);
            rotateVec3ByQuat(wd->tiltQuat, wd->frame[1], tmp.v);
            *(WdRow *)wd->frame[1] = tmp;
            rotateVec3ByQuat(wd->tiltQuat, wd->frame[2], tmp.v);
            *(WdRow *)wd->frame[2] = tmp;
            break;
        case 2:
            switch (wd->partsDead) {
                case 3:
                    transformVec3ByMat34(m, wd->part0Pos, b);
                    transformVec3ByMat34(m, wd->part1Pos, a);
                    wd->collapsing = 1;
                    break;
                case 12:
                    transformVec3ByMat34(m, wd->part0Pos, a);
                    transformVec3ByMat34(m, wd->part1Pos, b);
                    wd->collapsing = 1;
                    break;
                case 6:
                    transformVec3ByMat34(m, wd->part1Pos, a);
                    transformVec3ByMat34(m, wd->part2Pos, b);
                    wd->collapsing = 1;
                    break;
                case 9:
                    transformVec3ByMat34(m, wd->part1Pos, b);
                    transformVec3ByMat34(m, wd->part2Pos, a);
                    wd->collapsing = 1;
                    break;
                case 5:
                    if (wd->firstDeadParts & 1) {
                        transformVec3ByMat34(m, wd->part0Pos, a);
                        transformVec3ByMat34(m, wd->part2Pos, b);
                    } else {
                        transformVec3ByMat34(m, wd->part0Pos, b);
                        transformVec3ByMat34(m, wd->part2Pos, a);
                    }
                    break;
                case 10:
                    if (wd->firstDeadParts & 2) {
                        transformVec3ByMat34(m, wd->part1Pos, b);
                        transformVec3ByMat34(m, wd->part3Pos, a);
                    } else {
                        transformVec3ByMat34(m, wd->part1Pos, a);
                        transformVec3ByMat34(m, wd->part3Pos, b);
                    }
                    break;
            }
            wd->tiltAxis[0] = b[0] - a[0];
            wd->tiltAxis[1] = b[1] - a[1];
            wd->tiltAxis[2] = b[2] - a[2];
            wd->tiltPhase += dt * wd->tiltRate;
            if (wd->tiltPhase > 0.5f) {
                if (wd->collapsing == 0) {
                    wd->tiltPhase = wd->tiltPhase - 2.0f;
                } else {
                    wd->tiltPhase = 0.5f;
                }
            }
            ang = sinf(wd->tiltPhase * 3.1415927f) * wd->tiltAmplitude;
            wd->tiltAngle = ang;
            wd->tiltBlend += dt * wd->tiltRate;
            if (wd->tiltBlend < 1.0f) {
                quatFromAxisAngleSafe(wd->tiltTargetQuat, wd->tiltAxis, ang);
                slerpQuaternions(wd->tiltQuat, wd->tiltTargetQuat, wd->tiltBlend, q);
                rotateVec3ByQuat(q, wd->frame[1], tmp.v);
                *(WdRow *)wd->frame[1] = tmp;
                rotateVec3ByQuat(q, wd->frame[2], tmp.v);
                *(WdRow *)wd->frame[2] = tmp;
            } else {
                quatFromAxisAngleSafe(wd->tiltQuat, wd->tiltAxis, wd->tiltAngle);
                rotateVec3ByQuat(wd->tiltQuat, wd->frame[1], tmp.v);
                *(WdRow *)wd->frame[1] = tmp;
                rotateVec3ByQuat(wd->tiltQuat, wd->frame[2], tmp.v);
                *(WdRow *)wd->frame[2] = tmp;
            }
            break;
        case 3:
        case 4:
            wd->collapsing = 1;
            wd->tiltPhase += dt * wd->tiltRate;
            if (wd->tiltPhase > 0.5f) {
                wd->tiltPhase = 0.5f;
            }
            ang = sinf(wd->tiltPhase * 3.1415927f) * wd->tiltAmplitude;
            wd->tiltAngle = ang;
            wd->tiltBlend += dt * wd->tiltRate;
            if (wd->tiltBlend < 1.0f) {
                quatFromAxisAngleSafe(wd->tiltTargetQuat, wd->tiltAxis, ang);
                slerpQuaternions(wd->tiltQuat, wd->tiltTargetQuat, wd->tiltBlend, q);
                rotateVec3ByQuat(q, wd->frame[1], tmp.v);
                *(WdRow *)wd->frame[1] = tmp;
                rotateVec3ByQuat(q, wd->frame[2], tmp.v);
                *(WdRow *)wd->frame[2] = tmp;
                orthonormalizeFrame(wd->frame);
            } else {
                quatFromAxisAngleSafe(wd->tiltQuat, wd->tiltAxis, wd->tiltAngle);
                rotateVec3ByQuat(wd->tiltQuat, wd->frame[1], tmp.v);
                *(WdRow *)wd->frame[1] = tmp;
                rotateVec3ByQuat(wd->tiltQuat, wd->frame[2], tmp.v);
                *(WdRow *)wd->frame[2] = tmp;
                orthonormalizeFrame(wd->frame);
            }
            break;
    }
}

struct WdEmitterTemplate {
    f32 cullRadius;
    WdVec3 pos;
    f32 velX;
    f32 velY;
    f32 velZ;
    f32 speedJitter;
    f32 fwdX;
    f32 fwdY;
    f32 fwdZ;
    f32 sideX;
    f32 sideY;
    f32 sideZ;
    f32 posJitter;
    s16 spreadAngleFwd;
    s16 spreadAngleSide;
    f32 spawnRate;
    f32 spawnRateJitter;
    f32 spawnRateDecay;
    f32 lifetime;
    f32 lifetimeJitter;
    f32 drag;
    f32 unk58;
    f32 unk5C;
    s32 childHandler;
    u32 spriteFrames;
    u32 paletteFrames;
    u8 spriteFrameCount;
    u8 paletteFrameCount;
    s16 unk6E;
    s16 scaleStart;
    s16 scaleEnd;
    s16 particleLimit;
    s32 unk78;
    s16 flags;
};

extern u8 D_main_bss_80138058[];

void emitGroundDustBurst(f32 *pos) {
    struct WdEmitterTemplate tmpl;
    f32 a;
    f32 b;
    u8 *pal;

    a = 10.0f;
    b = 15.0f;
    tmpl.cullRadius = 5.0f;
    tmpl.pos = *(WdVec3 *)pos;
    tmpl.velX = 0.0f;
    tmpl.velY = -3.0f;
    tmpl.velZ = 0.0f;
    tmpl.speedJitter = 0.0f;
    tmpl.fwdX = 0.0f;
    tmpl.fwdY = 0.0f;
    tmpl.fwdZ = 1.0f;
    tmpl.sideX = 1.0f;
    tmpl.sideY = 0.0f;
    tmpl.sideZ = 0.0f;
    tmpl.posJitter = 0.1f;
    tmpl.spreadAngleFwd = 0;
    tmpl.spreadAngleSide = 0;
    tmpl.spawnRate = 2.0f;
    tmpl.spawnRateJitter = 0.0f;
    tmpl.spawnRateDecay = 0.0f;
    tmpl.lifetime = 3.0f;
    tmpl.lifetimeJitter = 0.0f;
    tmpl.drag = 0.8f;
    tmpl.unk58 = 1.0f;
    tmpl.unk5C = 0.0f;
    tmpl.spriteFrames = (u32)(uintptr_t)(gParticleSprites + 0x1C);
    tmpl.spriteFrameCount = 1;
    if (isTerrainCellBlockedAtWorldXz(pos[0], pos[2], D_main_bss_80138058) == 0) {
        pal = (u8 *)gSmokeColorRamp;
    } else {
        pal = (u8 *)gSmokeColorRampAlt;
    }
    tmpl.paletteFrames = (u32)(uintptr_t)(pal);
    tmpl.paletteFrameCount = 0x10;
    tmpl.scaleStart = (u32)(a * 256.0f);
    tmpl.scaleEnd = (u32)(b * 256.0f);
    tmpl.particleLimit = 4;
    tmpl.unk78 = 0x09000000;
    tmpl.flags = 1;
    spawnParticleEmitter(&tmpl);
}

struct WdFallCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    u8 pad30[offsetof(struct WdCtx, obj) - sizeof(Mat4x3)];
    struct WdActorObject *obj;
    u8 pad3C[0x40 - 0x3C];
    f32 scale;
    f32 scaleY;
    f32 minScaleY;
    u8 pad4C[0x114 - 0x4C];
    u16 partNpc[4];
    u8 pad11C[offsetof(struct WdCtx, state) - offsetof(struct WdCtx, partEffect)];
    s16 state;
    s16 emitterCount;
    u16 emitter[1];
    u8 pad1B8[0x1F8 - 0x1B8];
    Mat4x3 savedFrame;
};


void updateWalkerLegStrideAndDust(struct WdFallCtx *wd) {
    f32 base[3];
    f32 a[3];
    f32 b[3];
    f32 p[3];
    s32 i;
    f32 fi;

    computeWalkerLimbStrideTargets(wd->obj->ownerSlot, base, a, b, 1.05f);
    for (i = 0; i < 3; i++) {
        fi = i;
        p[0] = base[0] + a[0] / 3.0f * fi;
        p[2] = base[2] + a[2] / 3.0f * fi;
        p[1] = sampleTerrainHeightAtWorldXz(p[0], p[2], D_main_bss_80138058, 0);
        emitGroundDustBurst(p);
        p[0] = base[0] + b[0] + a[0] / 3.0f * fi;
        p[2] = base[2] + b[2] + a[2] / 3.0f * fi;
        p[1] = sampleTerrainHeightAtWorldXz(p[0], p[2], D_main_bss_80138058, 0);
        emitGroundDustBurst(p);
    }
    for (i = 1; i < 4; i++) {
        fi = i;
        p[0] = base[0] + b[0] / 5.0f * fi;
        p[2] = base[2] + b[2] / 5.0f * fi;
        p[1] = sampleTerrainHeightAtWorldXz(p[0], p[2], D_main_bss_80138058, 0);
        emitGroundDustBurst(p);
        p[0] = base[0] + a[0] + b[0] / 5.0f * fi;
        p[2] = base[2] + a[2] + b[2] / 5.0f * fi;
        p[1] = sampleTerrainHeightAtWorldXz(p[0], p[2], D_main_bss_80138058, 0);
        emitGroundDustBurst(p);
    }
}

struct WdKillMsg {
    u16 projectile;
    u16 owner;
    u16 weaponType;
    u16 strength;
    void *hit;
};


static inline void walkerStepSound(struct WdFallCtx *wd, s32 sfx) {
    sndAddEmitter(0, (struct SndFVector *)wd->frame[0], (struct SndFVector *)wd->frame[3], 25.0f, 0.8f, 0, sfx, 0x7F, 0x64);
}

void updateWorldDevastatorFall(struct WdFallCtx *wd, f32 dt) {
    struct WdKillMsg ev;
    s32 i;
    f32 g;

    zmemcpy(wd->frame, wd->savedFrame, 0x30);
    wd->frame[3][1] += dt * 0.7f;
    wd->frame[0][0] += wd->frame[3][0] * dt;
    wd->frame[0][1] += wd->frame[3][1] * dt;
    wd->frame[0][2] += wd->frame[3][2] * dt;
    g = sampleTerrainHeightAtWorldXz(wd->frame[0][0], wd->frame[0][2], D_main_bss_80138058, 0);
    if (g <= wd->frame[0][1]) {
        wd->frame[0][1] = g;
        wd->state = 3;
        wd->scaleY = wd->scale;
        wd->minScaleY = wd->scale * 0.9f;
        for (i = 0; i < 4; i++) {
            if (wd->partNpc[i] != 0xFFFF) {
                destroyNpcSlotByIndex(wd->partNpc[i]);
                wd->partNpc[i] = 0xFFFF;
            }
        }
        ev.projectile = 0xFFFF;
        ev.owner = 0xFFFF;
        ev.weaponType = 7;
        ev.strength = 0xFFFF;
        ev.hit = 0;
        for (i = 0; i < wd->emitterCount; i++) {
            if (wd->emitter[i] != 0xFFFF) {
                slotDispatcherIter(wd->emitter[i], 5, &ev);
                wd->emitter[i] = 0xFFFF;
            }
        }
        updateWalkerLegStrideAndDust(wd);
        walkerStepSound(wd, 0x75);
        walkerStepSound(wd, 0x77);
    }
    zmemcpy(wd->savedFrame, wd->frame, 0x30);
}

struct WdSettleCtx {
    Mat4x3 frame; /* 0x00: pos, fwd, up, vel */
    u8 pad30[offsetof(struct WdCtx, scale) - sizeof(Mat4x3)];
    f32 scale;
    f32 scaleY;
    f32 minScaleY;
    u8 pad4C[0x70 - 0x4C];
    Vec4f tiltQuat;
    u8 pad80[0x90 - 0x80];
    Vec3f tiltAxis;
};


void settleWorldDevastatorWreck(struct WdSettleCtx *wd, f32 dt) {
    Vec3f tmp;
    Vec3f up = { 0.0f, 1.0f, 0.0f };
    f32 d;
    f32 lim;
    f32 v;

    d = vec3Dot(up, wd->frame[2]);
    if (d < 0.9996f) {
        vec3Cross(wd->tiltAxis, wd->frame[2], up);
        if (vec3Length(wd->tiltAxis) > 0.00001f) {
            d = acosfApprox(d) * 57.29578f;
            lim = dt * 3.0f;
            if (lim < d) {
                d = lim;
            }
            quatFromAxisAngleSafe(wd->tiltQuat, wd->tiltAxis, d);
            rotateVec3ByQuat(wd->tiltQuat, wd->frame[1], tmp);
            *(WdRow *)wd->frame[1] = *(WdRow *)tmp;
            rotateVec3ByQuat(wd->tiltQuat, wd->frame[2], tmp);
            *(WdRow *)wd->frame[2] = *(WdRow *)tmp;
            orthonormalizeFrame(wd->frame);
            v = wd->scaleY - (wd->scale - wd->minScaleY) * dt * 0.33f;
            wd->scaleY = v;
            if (v < wd->minScaleY) {
                wd->scaleY = wd->minScaleY;
            }
        }
    }
}

struct VacuumDebrisSrc {
    u8 pad00[4];
    f32 pos[3];
    u8 pad10[0x1C - 0x10];
    f32 lifetime;
    u8 pad20[0x70 - 0x20];
    u16 scaleStart;
    u16 scaleEnd;
};

struct VacuumDebrisMsg {
    struct VacuumDebrisSrc *emitter;
    struct VacuumDebrisSrc *particle;
    f32 time;
    struct UnkRenderCtx **renderCtx;
};

struct VacuumDebrisMesh {
    u8 pad00[offsetof(struct MeshInstance, meshdef0[0].mtx)];
    f32 mtx[4][3];
};

struct VacuumDebrisCtx {
    f32 frame[4][3];
    struct VacuumDebrisMesh *mesh;
    f32 baseScale;
    f32 scaleRate;
    f32 spinAxis[3];
    f32 spinRate;
};

struct VacuumDebrisOwner {
    u8 pad0[4];
    struct VacuumDebrisCtx *ctx;
};


s32 vacuumDebrisParticleHandler(struct VacuumDebrisOwner *self, u16 msg, struct VacuumDebrisMsg *arg) {
    struct VacuumDebrisCtx *ctx = self->ctx;
    f32 q[4];
    f32 t;
    f32 v;
    f32 startScale;

    switch (msg) {
        case 1:
            ctx->mesh = (struct VacuumDebrisMesh *)instantiateHobObjectByName("debris1");
            ctx->frame[0][0] = arg->emitter->pos[0] + arg->particle->pos[0];
            ctx->frame[0][1] = arg->emitter->pos[1] + arg->particle->pos[1];
            ctx->frame[0][2] = arg->emitter->pos[2] + arg->particle->pos[2];
            ctx->frame[1][0] = 0.0f;
            ctx->frame[1][1] = 0.0f;
            ctx->frame[1][2] = 1.0f;
            ctx->frame[2][0] = 0.0f;
            ctx->frame[2][1] = 1.0f;
            ctx->frame[2][2] = 0.0f;
            startScale = arg->emitter->scaleStart * 0.00390625f * 0.2f;
            ctx->baseScale = startScale;
            v = arg->emitter->scaleEnd * 0.00390625f * 0.2f - startScale;
            if (arg->particle->lifetime != 0.0f) {
                ctx->scaleRate = v / arg->particle->lifetime;
            } else {
                ctx->scaleRate = 0.0f;
            }
            do {
                ctx->spinAxis[0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                ctx->spinAxis[1] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                ctx->spinAxis[2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
            } while (vec3Length(ctx->spinAxis) == 0.0f);
            normalize_vector(ctx->spinAxis);
            ctx->spinRate = ((f32)(rand() & 0x7F) - 64.0f) / 0.35555556f;
            break;
        case 2:
            releaseMeshInstance((struct MeshInstance *)ctx->mesh);
            break;
        case 4:
            t = arg->time;
            ctx->frame[0][0] = arg->emitter->pos[0] + arg->particle->pos[0];
            ctx->frame[0][1] = arg->emitter->pos[1] + arg->particle->pos[1];
            ctx->frame[0][2] = arg->emitter->pos[2] + arg->particle->pos[2];
            quatFromAxisAngle(q, ctx->spinAxis, ctx->spinRate * t);
            rotateVec3ByQuat(q, ctx->frame[1], ctx->frame[1]);
            rotateVec3ByQuat(q, ctx->frame[2], ctx->frame[2]);
            v = ctx->baseScale + ctx->scaleRate * t;
            if (v != 0.0f) {
                buildMat34FromFrame(ctx->mesh->mtx, ctx->frame, v);
                submitMeshInstanceIfVisible(*arg->renderCtx, (struct MeshInstance *)ctx->mesh, ctx->frame[0], 1.0f);
            }
            break;
    }
    return 1;
}

struct WdVacuumCtx {
    u8 pad00[0x30];
    void *mesh;
    u8 pad34[offsetof(struct WdCtx, seg) - offsetof(struct WdCtx, tmpl)];
    struct WdForceField seg[4];
    f32 vacuumTimer;
};

f32 fabsf(f32);

void spawnWorldDevastatorVacuumDebris(struct WdVacuumCtx *wd) {
    struct WdVecFrame tex;
    f32 pos[3];
    char name[8];
    struct WdEmitterTemplate tmpl;
    f32 a;
    f32 b;
    u16 slot;
    u8 one;

    wd->vacuumTimer -= 0.033333335f;
    if (wd->vacuumTimer <= 0.0f) {
        wd->vacuumTimer = 0.4f;
        name[0] = 'v';
        name[1] = 'a';
        name[2] = 'c';
        name[3] = 'u';
        name[4] = (s16)rand() % 7 + '0';
        if (name[4] == '3' || name[4] == '6') {
            name[4] = '0';
        }
        name[5] = 0;
        computeAttachPointTransform(wd->mesh, name, 0, (f32 *)&tex, 0, 0);
        pos[0] = tex.pos[0] + tex.fwd[0] * 6.0f;
        pos[2] = tex.pos[2] + tex.fwd[2] * 6.0f;
        pos[1] = sampleTerrainHeightAtWorldXz(pos[0], pos[2], D_main_bss_80138058, 0);

        wd->seg[0].pos = *(WdVec3 *)tex.pos;
        wd->seg[0].vel[0] = 0.0f;
        wd->seg[0].vel[1] = 0.0f;
        wd->seg[0].vel[2] = 0.0f;
        wd->seg[0].isAttractor = 1;
        wd->seg[0].radiusSq = 144.0f;
        wd->seg[0].pull = 60.0f;
        wd->seg[1].pos.x = tex.pos[0] + tex.fwd[0] * 3.0f;
        wd->seg[1].pos.y = tex.pos[1] + tex.fwd[1] * 3.0f;
        wd->seg[1].pos.z = tex.pos[2] + tex.fwd[2] * 3.0f;
        wd->seg[1].vel[0] = 0.0f;
        wd->seg[1].vel[1] = 0.0f;
        wd->seg[1].vel[2] = 0.0f;
        wd->seg[1].radiusSq = 60.0f;
        wd->seg[1].pull = -24.0f;
        wd->seg[1].isAttractor = 1;
        wd->seg[2].pos = *(WdVec3 *)tex.pos;
        wd->seg[2].vel[0] = 0.0f;
        wd->seg[2].vel[1] = 0.0f;
        wd->seg[2].vel[2] = 0.0f;
        wd->seg[2].radiusSq = 160.0f;
        wd->seg[2].pull = 80.0f;
        wd->seg[2].isAttractor = 1;
        wd->seg[3].pos.x = tex.pos[0] + tex.fwd[0] * 3.0f;
        wd->seg[3].pos.y = tex.pos[1] + tex.fwd[1] * 3.0f;
        wd->seg[3].pos.z = tex.pos[2] + tex.fwd[2] * 3.0f;
        wd->seg[3].vel[0] = 0.0f;
        wd->seg[3].vel[1] = 0.0f;
        wd->seg[3].vel[2] = 0.0f;
        wd->seg[3].radiusSq = 60.0f;
        wd->seg[3].pull = -35.0f;
        wd->seg[3].isAttractor = 1;

        a = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 42.666668f) + 0.5f) * 0.7f;
        b = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 42.666668f) + 0.5f) * 0.3f;
        tmpl.cullRadius = 5.0f;
        tmpl.pos = *(WdVec3 *)pos;
        tmpl.velX = 0.0f;
        tmpl.velY = -2.0f;
        tmpl.velZ = 0.0f;
        tmpl.speedJitter = 0.0f;
        tmpl.fwdX = 0.0f;
        tmpl.fwdY = 0.0f;
        tmpl.fwdZ = 1.0f;
        tmpl.sideX = 1.0f;
        tmpl.sideY = 0.0f;
        tmpl.sideZ = 0.0f;
        tmpl.posJitter = 2.0f;
        tmpl.spreadAngleFwd = 0;
        tmpl.spreadAngleSide = 0;
        tmpl.spawnRate = 10.0f;
        tmpl.spawnRateJitter = 0.0f;
        tmpl.spawnRateDecay = 0.0f;
        tmpl.lifetime = 1.8f;
        tmpl.lifetimeJitter = 0.0f;
        tmpl.drag = 0.8f;
        tmpl.unk58 = 1.0f;
        tmpl.unk5C = 0.0f;
        tmpl.spriteFrames = (u32)(uintptr_t)(gParticleSprites + 0x1C);
        tmpl.spriteFrameCount = 1;
        tmpl.paletteFrames = (u32)(uintptr_t)(gParticlePalette);
        tmpl.paletteFrameCount = 0x10;
        tmpl.scaleStart = (u32)(a * 256.0f);
        tmpl.scaleEnd = (u32)(b * 256.0f);
        tmpl.particleLimit = (u32)tmpl.spawnRate;
        tmpl.unk78 = 0x09000000;
        tmpl.flags = 0x41;
        tmpl.childHandler = (s32)rs64_fn_handle((void *)vacuumDebrisParticleHandler);
        slot = spawnParticleEmitter(&tmpl);
        addEmitterForceField(slot, &wd->seg[0]);
        addEmitterForceField(slot, &wd->seg[1]);

        // needed to match: the 1 for tmpl.spriteFrameCount is set before the volatile abs.s (li v1,1 above it in the target);
        // the asm is a full sched barrier, so it has to be a register set in the source before the fabsfAsm call
        one = 1;
        a = (fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) + 0.6f) * 0.7f;
        b = 0.1f;
        tmpl.cullRadius = 5.0f;
        tmpl.pos = *(WdVec3 *)pos;
        tmpl.velX = 0.0f;
        tmpl.velY = -1.8f;
        tmpl.velZ = 0.0f;
        tmpl.speedJitter = 0.0f;
        tmpl.fwdX = 0.0f;
        tmpl.fwdY = 0.0f;
        tmpl.fwdZ = 1.0f;
        tmpl.sideX = 1.0f;
        tmpl.sideY = 0.0f;
        tmpl.sideZ = 0.0f;
        tmpl.posJitter = 0.8f;
        tmpl.spreadAngleFwd = 0;
        tmpl.spreadAngleSide = 0;
        tmpl.spawnRate = 40.0f;
        tmpl.spawnRateJitter = 0.0f;
        tmpl.spawnRateDecay = 0.0f;
        tmpl.lifetime = 1.0f;
        tmpl.lifetimeJitter = 0.0f;
        tmpl.drag = 0.8f;
        tmpl.unk58 = 1.0f;
        tmpl.unk5C = 0.0f;
        tmpl.spriteFrames = (u32)(uintptr_t)(gParticleSprites + 0x1C);
        tmpl.spriteFrameCount = one;
        tmpl.paletteFrames = (u32)(uintptr_t)(gParticlePalette);
        tmpl.paletteFrameCount = 0x10;
        tmpl.scaleStart = (u32)(a * 256.0f);
        tmpl.scaleEnd = (u32)(b * 256.0f);
        tmpl.particleLimit = (u32)tmpl.spawnRate;
        tmpl.unk78 = 0x09000000;
        tmpl.flags = 1;
        slot = spawnParticleEmitter(&tmpl);
        addEmitterForceField(slot, &wd->seg[2]);
        addEmitterForceField(slot, &wd->seg[3]);
    }
}

/* The actor object (ctx->obj); only its movement type at 0x112 is read here (0: not on a scripted path). */
struct WdActorMoveView {
    u8 pad000[offsetof(struct ActorObject, moveType)];
    u8 moveType;
};

/* Message 3. */
struct WdTickMsg {
    f32 dt;
};

/* Message 9 sent to slots (same layout as WdNotifyMsg). */
struct WdEvent {
    u16 sender;
    u16 kind;
    u8 pad04[0x18 - 0x4];
    u8 type;
    u8 pad19[3];
};

/* Message 4. */
struct WdDrawMsg {
    struct UnkRenderCtx *renderCtx;
};

/* What hit us (message 5): position first, the name of the part hit at 0x24. */
struct WdHitSrc {
    f32 pos[3];
    u8 pad0C[0x24 - 0xC];
    u32 part;
};

/* Message 5. */
struct WdHitMsg {
    u16 projectile;
    u16 owner;
    u16 weaponType;
    u16 damage;
    struct WdHitSrc *src;
};

/* Message 9. */
struct WdSetMsg {
    union {
        f32 asFloat;
        struct {
            u16 sender;
            s16 kind;
        } ev;
    } value;
    s32 waitCountMin;
    u8 waitCountIdx;
    u8 waitBooleanIdx;
    u8 waitBooleanValue;
    u8 pad0B[0x18 - 0xB];
    u8 type;
};

/* Message 15: a part's heavy-mech effect has finished at pos. */
struct WdPartDoneMsg {
    u16 slot;
    u8 pad02[2];
    WdRow pos;
};

/* Same layout as AtStHeavyMechTmpl in mission_overlay/npc_at_st.c. */
struct WdHeavyTmpl {
    u16 parent;
    u8 pad02[2];
    char *name;
    f32 velocity[3];
    f32 accelY;
    f32 timer;
    f32 bounce;
    f32 pivotX;
    f32 pivotY;
    f32 pivotZ;
    f32 spinRate;
};

u8 gVacuumTextureAnimsRegistered;
struct WdInitOwner;
void initWorldDevastatorActor(struct WdInitOwner *);
void spawnWorldDevastatorVacuumDebris(struct WdVacuumCtx *);
s32 registerTextureAnimSlot(char *, u8, u8, f32, u16);
void setRandomPartLaunch(f32 *);

/* Message 3, state 3. An inline: its scale vector is a stack temporary that is freed again, so message 4's locals
 * start at the bottom of the frame as in the target. */
static inline void wdFallUpdate(struct WdCtx *ctx, f32 dt) {
    f32 scale[3];

    settleWorldDevastatorWreck((void *)ctx, dt);
    scale[0] = scale[2] = ctx->scale;
    scale[1] = ctx->scaleY;
    buildMat34FromFrameScaled3(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, scale);
}

/* Message 3, states 0 and 1, after the movement update: the sway, the vacuum pull, and the switch to state 2 once
 * tiltWorldDevastatorForDeadParts reports all four parts destroyed. An inline: its locals are one stack temporary
 * at the bottom of the frame that is freed afterwards (messages 4 and 5 reuse it), and inside an inline the
 * addresses of v and w are recomputed for every call. Written in the handler, cse keeps &v in a saved register. */
static inline void wdSwayAndVacuum(struct WdCtx *ctx, struct NpcContext *self) {
    union {
        Mat4x3 m;
        struct WdEvent ev;
    } u;
    f32 v[3];
    f32 w[3];
    s32 i;

    buildMat34FromFrame(u.m, ctx->frame.m, 1.0f);
    u.m[3][2] = 0.0f;
    u.m[3][1] = 0.0f;
    u.m[3][0] = 0.0f;
    v[2] = 0.0f;
    v[0] = 0.0f;
    v[1] = sinf(ctx->sway * 3.1415927f) * ctx->tmpl->swayAmp * 0.25f;
    transformVec3ByMat34(u.m, v, w);
    ctx->frame.m[0][0] += w[0];
    ctx->frame.m[0][1] += w[1];
    ctx->frame.m[0][2] += w[2];
    buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
    spawnWorldDevastatorVacuumDebris((void *)ctx);
    wdLookupVacuumNode(ctx, u.m[0]);
    {
        f32 *p = getPlayerPosition(0);
        f32 dist;

        v[0] = p[0] - u.m[0][0];
        v[1] = p[1] - u.m[0][1];
        v[2] = p[2] - u.m[0][2];
        dist = normalize_vector(&v[0]);
        if (vec3Dot(u.m[1], &v[0]) > ctx->vacuumDot && dist < ctx->vacuumRange) {
            dist = ctx->vacuumRange - dist;
            dist *= ctx->vacuumPull;
            dist = dist * -dist;
            v[0] *= dist;
            v[1] *= dist;
            v[2] *= dist;
            setPlayerCraftPushVelocity(0, (struct UnkVec3Words *)&v[0]);
        }
    }
    if (ctx->collapsing != 0) {
        u.ev.type = 0x10;
        u.ev.sender = self->slot;
        u.ev.kind = 0;
        for (i = 0; i < 4; i++) {
            if (ctx->vortex[i] != 0xFFFF) {
                slotDispatcherIter(ctx->vortex[i], 9, &u.ev);
                ctx->vortex[i] = 0xFFFF;
            }
        }
        ctx->state = 2;
        if (ctx->audio2Active == 1) {
            ctx->audio2Active = 0;
            sndRemoveEmitter((void *)ctx->audio2);
        }
        {
            struct WdTemplate *t = ctx->tmpl;

            datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                            t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
        }
        unregisterAndFreeNpcSlot(ctx->slotCat24, self);
        ctx->slotCat24 = 0xFFFF;
        setObjectFlagBit4((void *)self);
        tallyMidDetailObject(self);
    }
}

s32 npcWorldDevastatorUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct WdCtx *ctx;
    struct WdTemplate *tmpl;
    f32 dt;
    s32 i;
    s32 j;

    ctx = self->ctx;
    switch (msg) {
    case 1:
        tmpl = arg;
        ctx = rs_malloc(sizeof(*ctx), 0);
        self->ctx = ctx;
        self->flags |= 0x100;
        ctx->tmpl = tmpl;
        ctx->mesh = instantiateHobObjectByName("wrld_dvstr");
        if (gVacuumTextureAnimsRegistered == 0) {
            gVacuumTextureAnimsRegistered = 1;
            registerTextureAnimSlot("vacuum", 0x80, 0x10, 10.0f, 1);
            registerTextureAnimSlot("vacuum", 0x90, 0x10, 25.0f, 1);
            registerTextureAnimSlot("vacuum", 0xA0, 0x10, 25.0f, 1);
            registerTextureAnimSlot("vacuum", 0xB0, 0x10, 25.0f, 1);
        }
        ctx->frame.m[0][0] = tmpl->pos[0];
        ctx->frame.m[0][1] = tmpl->pos[1];
        ctx->frame.m[0][2] = tmpl->pos[2];
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        {
            f32 inv = 1.0f / ctx->mesh->object_entry->afloat;

            ctx->scale = inv * tmpl->scale[0];
            buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1],
                                    inv * tmpl->scale[2]);
        }
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slotCat24 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 0x19 : 0x18], self);
        ctx->slotCat5 = linkNpcIntoChain(gNpcCategoryHeads[5], self);
        if (tmpl->linkSlotCat12 != 0) {
            ctx->slotCat12 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slotCat12 = 0xFFFF;
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        ctx->outOfRange = 0;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initWorldDevastatorActor, NULL);
        spawnWorldDevastatorTurrets((void *)ctx);
        spawnWorldDevastatorVortices((void *)ctx, NULL);
        {
            /* Integer add: a char * add puts the operands of the addu the other way round. */
            char *name = (char *)(tmpl->nameOffset + (s32)tmpl);

            if (*name != '-') {
                void *item = getLevelDatItemByName(name);

                initActorAsType1(ctx->obj, item, ctx->tmpl->pathSpeed, ctx->tmpl->pathStartTime, ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle,
                                 0.0f);
                setType1ActorHeightOffset(ctx->obj, ctx->tmpl->pathHeightOffset);
                updateActorFlags(ctx->obj, 4, 0);
            }
        }
        ctx->audio1Active = 1;
        sndAddEmitterEx((void *)ctx->audio1, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 34.0f, 0.8f, 7, 0x38, 1,
                                0x7F, 0x50);
        ctx->audio2Active = 1;
        sndAddEmitterEx((void *)ctx->audio2, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 14.0f, 0.6f, 7, 0x14, 1,
                                0x78, 0x28);
        createMeshGlows(&ctx->dat, (void *)ctx->mesh);
        return 1;
    case 2:
        for (i = 0; i < ctx->emitterCount; i++) {
            if (ctx->emitter[i] != 0xFFFF) {
                destroyNpcSlotByIndex(ctx->emitter[i]);
            }
        }
        for (i = 0; i < 4; i++) {
            if (ctx->shieldPart[i] != 0xFFFF) {
                destroyNpcSlotByIndex(ctx->shieldPart[i]);
            }
            if (ctx->vortex[i] != 0xFFFF) {
                destroyNpcSlotByIndex(ctx->vortex[i]);
            }
        }
        if (ctx->shieldGen != 0xFFFF) {
            destroyNpcSlotByIndex(ctx->shieldGen);
        }
        if (ctx->audio1Active == 1) {
            sndRemoveEmitter((void *)ctx->audio1);
        }
        if (ctx->audio2Active == 1) {
            sndRemoveEmitter((void *)ctx->audio2);
        }
        initActorRenderDescriptorIfUninit(ctx->obj, getNpcCurrentHealth(ctx->obj) < 1, (void *)ctx->tmpl, 0,
                                          &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshGlows(&ctx->dat, ctx->mesh);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = ((struct WdTickMsg *)arg)->dt;
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
            /* fall through */
        case 1:
            checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
            dispatchEffectByActorType(ctx->obj, dt);
            if (((struct WdActorMoveView *)ctx->obj)->moveType == 0) {
                setFrameFromEulerAngles(ctx->frame.m, ctx->tmpl->rot[0], ctx->tmpl->rot[1], ctx->tmpl->rot[2]);
            }
            ctx->savedFrame = ctx->frame;
            tiltWorldDevastatorForDeadParts((void *)ctx, dt);
            ctx->sway += dt * ctx->swaySpeed;
            if (ctx->sway > 1.0f) {
                ctx->sway -= 2.0f;
            }
            wdSwayAndVacuum(ctx, self);
            break;
        case 2:
            checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
            updateWorldDevastatorFall((void *)ctx, dt);
            tiltWorldDevastatorForDeadParts((void *)ctx, dt);
            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
            break;
        case 3:
            wdFallUpdate(ctx, dt);
            break;
        case 4:
            spawnExplosionSprite(ctx, ctx->radius * 3.0f);
            sndAddEmitter(NULL, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 25.0f, 0.8f, 0, 0x23, 0x7F, 0x64);
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->tmpl->destroyOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&ctx->dat, ctx->mesh, ((struct WdTickMsg *)arg)->dt);
        }
        destroyObjectOwnedNpcSlot(ctx->obj);
        return 1;
    case 4:
        {
            struct WdDrawMsg *draw = arg;
            f32 node[4][3];
            f32 v[3];

            if (submitMeshInstanceIfVisible(draw->renderCtx, ctx->mesh, ctx->frame.m[0], ctx->radius) != 0 &&
                ctx->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&ctx->dat, (void *)ctx->mesh, arg);
            }
            if (ctx->audio1Active != 0) {
                transformMeshPartIntoWorld(ctx->mesh, v);
                sndUpdateEmitter((void *)ctx->audio1, (void *)v, (void *)ctx->frame.m[3], 0x7F);
            }
            if (ctx->audio2Active != 0) {
                computeAttachPointTransform(ctx->mesh, "vacu0", 0, node[0], NULL, 0);
                sndUpdateEmitter((void *)ctx->audio2, (void *)node[0], (void *)ctx->frame.m[3], 0x78);
            }
            for (j = 0; j < 4; j++) {
                if (ctx->partEffect[j] != 0xFFFF) {
                    slotDispatcherIter(ctx->partEffect[j], 0xE, arg);
                }
            }
        }
        return 1;
    case 5:
        {
            struct WdHitMsg *hit = arg;

            if (hit->src != NULL) {
                if (ctx->shieldUp == 0) {
                    spawnNpcHitImpactEffects((void *)hit);
                    sndAddEmitter(NULL, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 24.0f, 0.7f, 0, 0x2A, 0x7F, 0x50);
                } else {
                    f32 at[3];

                    vec3ExtrapolateFirstOrder(hit->src->pos, 0, at, 0.2f);
                    spawnRandomScaleColoredEffectFromCaller(at, 0.2f, 0.8f, NULL);
                    sndAddEmitter(NULL, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 24.0f, 0.3f, 0, 0x35, 0x7F, 0x46);
                }
                if (ctx->state < 3) {
                    char *name = (char *)(uintptr_t)hit->src->part;

                    if (name != NULL && name[0] == 'f' && name[1] == '_' && ctx->shieldUp == 0) {
                        s32 idx = name[3] - '1';

                        if (ctx->partHealth[idx] > 0 && (ctx->partHealth[idx] -= hit->damage) <= 0) {
                            if (ctx->vortex[idx] != 0xFFFF) {
                                struct WdEvent ev;

                                ev.type = 0x10;
                                ev.sender = self->slot;
                                ev.kind = 0;
                                slotDispatcherIter(ctx->vortex[idx], 9, &ev);
                                ctx->deadVortex[idx] = ctx->vortex[idx];
                                ctx->vortex[idx] = 0xFFFF;
                            }
                            if (ctx->partNpc[idx] != 0xFFFF) {
                                struct WdHeavyTmpl ht;
                                f32 mtx[4][3];
                                f32 *p;

                                setRandomPartLaunch((void *)&ht);
                                p = getNpcFrame(ctx->partNpc[idx]);
                                if (p == NULL) {
                                    p = ctx->frame.m[0];
                                }
                                concatChildTransformAlongChain((struct MeshParentNode *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, name, NULL), mtx[0]);
                                ht.pivotX = p[0] - mtx[3][0];
                                ht.pivotY = p[1] - mtx[3][1];
                                ht.pivotZ = p[2] - mtx[3][2];
                                ht.velocity[0] = 0.0f;
                                ht.velocity[1] = 0.3f;
                                ht.velocity[2] = 0.0f;
                                ht.accelY = 1.2f;
                                ht.spinRate = 45.0f;
                                ht.timer = -1.0f;
                                ctx->partEffect[idx] = spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, name);
                                destroyNpcSlotByIndex(ctx->partNpc[idx]);
                                ctx->partNpc[idx] = 0xFFFF;
                                ctx->partsDead |= 1 << idx;
                                ctx->partsDeadCount++;
                            }
                        }
                    }
                }
            }
            if (hit->projectile != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectile);
            }
        }
        return 1;
    case 15:
        {
            struct WdPartDoneMsg *done = arg;
            s32 k;

            for (k = 0; k < 4; k++) {
                if (ctx->partEffect[k] == done->slot) {
                    WdRow pos;
                    f32 p2[3];
                    f32 v2[3];
                    u8 col[4] = {0xFF, 0xFF, 0xFF, 0xFF};
                    f32 spread;
                    f32 a;
                    f32 b;
                    s32 n;

                    ctx->partEffect[k] = 0xFFFF;
                    if (ctx->deadVortex[k] != 0xFFFF) {
                        destroyNpcSlotByIndex(ctx->deadVortex[k]);
                        ctx->deadVortex[k] = 0xFFFF;
                    }
                    /* spread and n are variables in the target: 4.0 * 0.5 is computed at run time and the loop
                     * compares against a register. n is set just before the loop. */
                    spread = 4.0f;
                    pos = done->pos;
                    spawnExplosionSprite(pos.v, 15.0f);
                    spawnTerrainPointLight(pos.v);
                    sndAddEmitter(NULL, (void *)ctx->frame.m[0], (void *)ctx->frame.m[3], 25.0f, 0.8f, 0, 0x23, 0x7F, 0x64);
                    /* 3.6000001f: the rodata word is 0x40666667, one ulp above 3.6f (probably a folded product in the original). */
                    spawnOrientedNpc(2, pos.v, NULL, 0, 2.25f, 3.6000001f, 1.0f, 0.6f);
                    spawnOrientedNpc(1, pos.v, NULL, col, 2.25f, 5.7f, 2.0f, 1.0f);
                    n = 40;
                    for (j = 0; j < n; j++) {
                        randomDirectionInCone(p2, v2, spread * 0.5f, 0x3C, 0, 0);
                        p2[0] += pos.v[0];
                        p2[1] += pos.v[1];
                        p2[2] += pos.v[2];
                        scaleVec3ByRandomRange(v2, 1.5f, 2.8f);
                        a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
                        b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 25.6f) + 2.8f;
                        spawnDebris1Npc(p2, v2, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
                    }
                    return 1;
                }
            }
        }
        return 1;
    case 9:
        {
            struct WdSetMsg *set = arg;
            s32 kind = set->type;

            switch (kind) {
            case 1:
                setType1ActorParams(ctx->obj, set->value.asFloat, set->waitBooleanIdx, set->waitBooleanValue, set->waitCountIdx, set->waitCountMin);
                return 1;
            case 15:
                switch (set->value.ev.kind) {
                case 0:
                    for (i = 0; i < ctx->emitterCount; i++) {
                        if (ctx->emitter[i] == set->value.ev.sender) {
                            ctx->emitter[i] = 0xFFFF;
                        }
                    }
                    return 1;
                case 1:
                    ctx->shieldGen = 0xFFFF;
                    ctx->shieldUp = 0;
                    for (i = 0; i < 4; i++) {
                        if (ctx->shieldPart[i] != 0xFFFF) {
                            destroyNpcSlotByIndex(ctx->shieldPart[i]);
                            ctx->shieldPart[i] = 0xFFFF;
                        }
                    }
                    {
                        struct WdTemplate *t = ctx->tmpl;

                        datItemSetObjectiveBooleanCount(t->objective2.v[2], t->objective2.v[3], t->objective2.v[0],
                                                        t->objective2.v[1], t->objective2.v[4],
                                                        ctx->tmpl->objective2.v[5]);
                    }
                    return 1;
                case 2:
                    for (i = 0; i < 4; i++) {
                        if (ctx->deadVortex[i] == set->value.ev.sender) {
                            ctx->deadVortex[i] = 0xFFFF;
                        }
                    }
                    return 1;
                }
            }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, arg);
        break;
    }
    return 1;
}

/* position, forward, up and velocity vectors at the start of an emitter object */
struct WdTurretFrame {
    WdRow pos;
    WdRow fwd;
    WdRow up;
    WdRow vel;
};

struct WdTurretCtx {
    union {
        struct WdTurretFrame r;
        Mat4x3 m;
    } frame;                               /* 0x00 */
    u8 *mesh;                              /* 0x30 */
    u8 *rec;
    void *obj;
    u8 *nodes[3];
    u8 *meshNodes[3];
    f32 mat[4][3];
    f32 scale;
    f32 radius;
    f32 yaw;
    f32 pitch;
    f32 turnRate;
    f32 recoilPhase;
    f32 recoil;
    f32 shotsLeft;
    s16 type;
    u16 link;
    u16 slotCat14;
    u16 slotCat6;
    s16 state;
    s16 padAE;
    f32 timer;
    s16 count;
};

struct WdTurretDeathMsg {
    u16 id;
    s16 zero;
    u8 pad4[0x14];
    u8 type;
};


#define WD_TURRET_JOINT_HEAD(k) \
    m = obj->meshNodes[k]; \
    n = ((struct meshdef0_inner *)obj->nodes[k])->mtx; \
    setMat34Identity(n); \
    if ((s32)((struct meshdef0 *)m)->flags & 1) { \
        translateMat34(n, -((struct meshdef0 *)m)->somevector0[0], -((struct meshdef0 *)m)->somevector0[1], -((struct meshdef0 *)m)->somevector0[2]); \
    } \
    if ((s32)((struct meshdef0 *)m)->flags & 2) { \
        applyScaleToMat3x4(n, ((struct meshdef0 *)m)->somevector1[0], ((struct meshdef0 *)m)->somevector1[1], ((struct meshdef0 *)m)->somevector1[2]); \
    } \
    if ((s32)((struct meshdef0 *)m)->flags & 4) { \
        rotateMat34ByQuat(n, ((struct meshdef0 *)m)->somequat0); \
    }
#define WD_TURRET_JOINT_TAIL() \
    { s32 fl = (s32)((struct meshdef0 *)m)->flags; \
    if ((fl & 9) == 9) { \
        translateMat34(n, ((struct meshdef0 *)m)->somevector2[0] + ((struct meshdef0 *)m)->somevector0[0], ((struct meshdef0 *)m)->somevector2[1] + ((struct meshdef0 *)m)->somevector0[1], ((struct meshdef0 *)m)->somevector2[2] + ((struct meshdef0 *)m)->somevector0[2]); \
    } else if ((fl & 9) == 8) { \
        translateMat34(n, ((struct meshdef0 *)m)->somevector2[0], ((struct meshdef0 *)m)->somevector2[1], ((struct meshdef0 *)m)->somevector2[2]); \
    } else if (fl & 1) { \
        translateMat34(n, ((struct meshdef0 *)m)->somevector0[0], ((struct meshdef0 *)m)->somevector0[1], ((struct meshdef0 *)m)->somevector0[2]); \
    } }

/* aim the object's forward and up vectors by its two joint angles, starting from the saved frame */
static inline void avRotateSaved(struct WdTurretCtx *obj, struct WdTurretFrame *saved) {
    f32 rm[4][3];
    buildRotationMatrixX(rm, obj->pitch);
    rotateMat34Y(rm, obj->yaw);
    transformVec3ByMat34(rm, saved->fwd.v, obj->frame.r.fwd.v);
    transformVec3ByMat34(rm, saved->up.v, obj->frame.r.up.v);
}

s32 worldDevastatorTurretNpcHandler(u8 *self, u16 action, u8 *arg) {
    struct WdTurretCtx *obj = (struct WdTurretCtx *)((struct NpcContext *)self)->ctx;
    f32 parentMat[4][3];
    f32 invMat[4][3];
    f32 rel[3];
    f32 localMat[4][3];
    f32 frameMat[4][3];
    f32 worldMat[4][3];
    /* one stack slot, used for a different purpose in each case */
    union {
        f32 pos[3];
        struct WdTurretFrame saved;
        struct WdTurretDeathMsg msg;
    } tmp;
    f32 dt;

    switch (action) {
    case 1:
        {
            /* separate copy of the message pointer; the target keeps it in its own register */
            u8 *spawn = arg;
            char *name = NULL;
            obj->rec = *(u8 **)arg;
            switch (*(s16 *)(arg + offsetof(struct WdTurretSpawn, type))) {
            case 0:
                name = "tpt";
                break;
            case 1:
                name = "btg";
                break;
            case 2:
                name = "sdh";
                break;
            case 3:
                name = "spt";
                break;
            case 4:
                name = "btm";
                break;
            }
            obj->mesh = (u8 *)instantiateHobObjectByName(name);
            obj->type = *(s16 *)(spawn + offsetof(struct WdTurretSpawn, type));
            obj->frame.r = *(struct WdTurretFrame *)(spawn + offsetof(struct WdTurretSpawn, frame));
            obj->frame.r.vel.v[0] = obj->frame.r.vel.v[1] = obj->frame.r.vel.v[2] = 0.0f;
            {
                f32 sc = (1.0f / ((struct MeshInstance *)obj->mesh)->object_entry->afloat) * *(f32 *)(spawn + offsetof(struct WdTurretSpawn, scale));
                obj->scale = sc;
                buildMat34FromFrame(((struct MeshInstance *)obj->mesh)->meshdef0[0].mtx, obj->frame.m, sc);
            }
            ((struct NpcContext *)self)->frame = (void *)obj;
            ((struct NpcContext *)self)->mesh = (u32)(uintptr_t)obj->mesh;
            obj->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], (struct NpcContext *)self);
            obj->slotCat6 = linkNpcIntoChain(gNpcCategoryHeads[6], (struct NpcContext *)self);
            obj->nodes[0] = findMeshInstanceNodeByName((struct UnkHmtOwner *)obj->mesh, gTurretTypeParams[obj->type].nodeNames[0], (obj->meshNodes[0] = 0, (s32 *)&obj->meshNodes[0]));
            obj->nodes[1] = findMeshInstanceNodeByName((struct UnkHmtOwner *)obj->mesh, gTurretTypeParams[obj->type].nodeNames[1], (obj->meshNodes[1] = 0, (s32 *)&obj->meshNodes[1]));
            obj->nodes[2] = findMeshInstanceNodeByName((struct UnkHmtOwner *)obj->mesh, gTurretTypeParams[obj->type].nodeNames[2], (obj->meshNodes[2] = 0, (s32 *)&obj->meshNodes[2]));
            obj->yaw = 0.0f;
            obj->pitch = 0.0f;
            obj->radius = ((struct MeshInstance *)obj->mesh)->object_entry->afloat_list[2] * obj->scale;
            createAndInitObject((struct ActorObject **)&obj->obj, 0, (struct NpcContext *)self, initWdTurretActor, 0);
            obj->link = *(u16 *)(spawn + offsetof(struct WdTurretSpawn, parent));
            {
                u8 *p = (u8 *)getNpcFrame(*(u16 *)(spawn + offsetof(struct WdTurretSpawn, parent)));
                buildMat34FromFrame(parentMat, (f32 (*)[3])p, 1.0f);
                parentMat[3][0] = parentMat[3][1] = parentMat[3][2] = 0.0f;
                mat3x3InverseInto(invMat, parentMat);
                rel[0] = obj->frame.r.pos.v[0] - ((f32 *)p)[0];
                rel[1] = obj->frame.r.pos.v[1] - ((f32 *)p)[1];
                rel[2] = obj->frame.r.pos.v[2] - ((f32 *)p)[2];
                transformVec3ByMat34(invMat, rel, localMat[0]);
                transformVec3ByMat34(invMat, obj->frame.r.fwd.v, localMat[1]);
                transformVec3ByMat34(invMat, obj->frame.r.up.v, localMat[2]);
                buildMat34FromFrame(obj->mat, localMat, 1.0f);
            }
            return 1;
        }
    case 2:
        clearPendingAndDestroyChildNpc(&obj->obj);
        releaseMeshInstance((struct MeshInstance *)obj->mesh);
        return 1;
    case 3:
        {
            u8 *p;
            dt = *(f32 *)arg;
            p = (u8 *)getNpcFrame(obj->link);
            if (p == NULL) {
                return 1;
            }
            buildMat34FromFrame(frameMat, (f32 (*)[3])p, 1.0f);
            mat3x4Multiply(frameMat, obj->mat, worldMat);
            extractFrameFromMat34(obj->frame.m, worldMat);
            obj->frame.r.vel = *(WdRow *)(p + 0x24);
            switch (obj->state) {
            case 0:
                {
                f32 inc = dt * 4.0f;
                if (obj->recoilPhase < 1.0f) {
                    obj->recoilPhase += inc;
                    if (1.0f < obj->recoilPhase) {
                        obj->recoilPhase = 1.0f;
                        obj->recoil = 0.0f;
                    } else if (obj->recoilPhase < 0.2f) {
                        obj->recoil = obj->recoilPhase * 5.0f;
                    } else {
                        obj->recoil = 1.0f - (obj->recoilPhase - 0.2f) * 1.25f;
                    }
                }
                {
                    s32 hit = 0;
                    updateActorTargetSelection(obj->obj, *(s32 *)(obj->rec + 0x7C), *(s32 *)(obj->rec + 0x80), dt);
                    aimOrientNpcTowardTarget((struct WdTurretAimCtx *)obj, dt);
                    if (isPendingChildNpcActive(obj->obj) == 1) {
                        tmp.saved = obj->frame.r;
                        avRotateSaved(obj, &tmp.saved);
                        if (validateActorTargetLOS(obj->obj) == 1) {
                            hit = 1;
                        }
                        obj->frame.r = tmp.saved;
                    }
                    if (hit == 1) {
                        tickActorGun(obj->obj, dt, 0.0f, 0);
                    }
                }
                }
                break;
            case 1:
                {
                f32 inc = dt * 4.0f;
                if (obj->recoilPhase < 1.0f) {
                    obj->recoilPhase += inc;
                    if (1.0f < obj->recoilPhase) {
                        obj->recoilPhase = 1.0f;
                        obj->recoil = 0.0f;
                    } else if (obj->recoilPhase < 0.2f) {
                        obj->recoil = obj->recoilPhase * 5.0f;
                    } else {
                        obj->recoil = 1.0f - (obj->recoilPhase - 0.2f) * 1.25f;
                    }
                }
                obj->timer -= dt;
                if (obj->timer <= 0.0f) {
                    if (--obj->count <= 0) {
                        spawnExplosionSprite(obj->frame.r.pos.v, obj->radius * 5.0f);
                        sndAddEmitter(0, (struct SndFVector *)obj->frame.r.pos.v, (struct SndFVector *)obj->frame.r.vel.v, 24.0f, 0.6f, 0, 0x22, 0x7D, 0x50);
                        destroyNpcSlotByIndex(((struct NpcContext *)self)->slot);
                        return 1;
                    }
                    obj->timer = (s16)((s16)rand() % 3) * 0.033333335f;
                    sndAddEmitter(0, (struct SndFVector *)obj->frame.r.pos.v, (struct SndFVector *)obj->frame.r.vel.v, 24.0f, 0.4f, 0, 0x2A, 0x7E, 0x3C);
                    tmp.pos[0] = obj->frame.r.pos.v[0] + ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / (obj->radius * 0.5f));
                    tmp.pos[1] = obj->frame.r.pos.v[1] - fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / (obj->radius * 0.5f)));
                    tmp.pos[2] = obj->frame.r.pos.v[2] + ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / (obj->radius * 0.5f));
                    spawnRandomScaleEffectDefault(tmp.pos);
                }
                }
                break;
            }
            destroyObjectOwnedNpcSlot(obj->obj);
            return 1;
        }
    case 4:
        {
            u8 *draw = arg;
            u8 *m;
            f32 (*n)[3];
            buildMat34FromFrame(((struct MeshInstance *)obj->mesh)->meshdef0[0].mtx, obj->frame.m, obj->scale);
            switch (obj->type) {
            default:
                WD_TURRET_JOINT_HEAD(0)
                rotateMat34Y(n, obj->yaw);
                WD_TURRET_JOINT_TAIL()
                WD_TURRET_JOINT_HEAD(1)
                rotateMat34X(n, obj->pitch);
                WD_TURRET_JOINT_TAIL()
                WD_TURRET_JOINT_HEAD(2)
                translateMat34(n, 0.0f, 0.0f, obj->recoil * gTurretTypeParams[obj->type].recoilDist);
                WD_TURRET_JOINT_TAIL()
                break;
            case 4:
                WD_TURRET_JOINT_HEAD(0)
                rotateMat34Y(n, obj->yaw);
                WD_TURRET_JOINT_TAIL()
                WD_TURRET_JOINT_HEAD(1)
                rotateMat34X(n, obj->pitch);
                WD_TURRET_JOINT_TAIL()
                WD_TURRET_JOINT_HEAD(2)
                rotateMat34X(n, obj->pitch);
                WD_TURRET_JOINT_TAIL()
                break;
            case 2:
                WD_TURRET_JOINT_HEAD(1)
                rotateMat34X(n, obj->pitch);
                rotateMat34Y(n, obj->yaw);
                WD_TURRET_JOINT_TAIL()
                WD_TURRET_JOINT_HEAD(2)
                translateMat34(n, 0.0f, 0.0f, obj->recoil * gTurretTypeParams[obj->type].recoilDist);
                WD_TURRET_JOINT_TAIL()
                break;
            }
            submitMeshInstanceIfVisible(((struct NpcRenderMsg *)draw)->ctx, (struct MeshInstance *)obj->mesh, obj->frame.m[0], obj->radius);
            return 1;
        }
    case 5:
        {
            /* separate copy of the message pointer; the target keeps it in its own register */
            u8 *hit = arg;
            if (getNpcCurrentHealth(obj->obj) > 0) {
                spawnNpcHitImpactEffects(arg);
                sndAddEmitter(0, (struct SndFVector *)obj->frame.r.pos.v, (struct SndFVector *)obj->frame.r.vel.v, 24.0f, 0.4f, 0, 0x2A, 0x7E, 0x3C);
                if (dealDamageToNpc(obj->obj, *(u16 *)(arg + 6)) <= 0) {
                    obj->state = 1;
                    obj->count = 3;
                    obj->timer = 0.0f;
                    unregisterAndFreeNpcSlot(obj->slotCat14, (struct NpcContext *)self);
                    unregisterAndFreeNpcSlot(obj->slotCat6, (struct NpcContext *)self);
                    linkNpcIntoChain(gNpcCategoryHeads[10], (struct NpcContext *)self);
                    {
                        u8 *r = obj->rec;
                        datItemSetObjectiveBooleanCount(*(s32 *)(r + 0x6C), *(s32 *)(r + 0x70), *(s32 *)(r + 0x64), *(s32 *)(r + 0x68), *(s32 *)(r + 0x74), *(s32 *)(obj->rec + 0x78));
                    }
                    clearPendingChildNpc(obj->obj);
                    setObjectFlagBit4((struct NpcContext *)self);
                    tmp.msg.type = 0xF;
                    tmp.msg.id = ((struct NpcContext *)self)->slot;
                    tmp.msg.zero = 0;
                    slotDispatcherIter(obj->link, 9, &tmp.msg);
                }
            }
            if (*(u16 *)hit != 0xFFFF) {
                destroyNpcSlotByIndex(*(u16 *)hit);
            }
            break;
        }
    case 7:
        dispatchSlotAction5IfActive(self, (struct UnkSlotAction5Source *)arg);
        break;
    }
    return 1;
}

struct WdVortexNode {
    struct WdVortexNode *next;
    struct WdVortexNode *prev;
};

struct WdVortexMeshDef {
    u8 pad00[offsetof(struct object_entry, afloat)];
    f32 scale;
    u8 pad38[offsetof(struct object_entry, afloat_list[2]) - offsetof(struct object_entry, afloat) - sizeof(f32)];
    f32 radius;
};

struct WdVortexMesh {
    struct WdVortexMeshDef *def;
    u8 pad04[offsetof(struct MeshInstance, meshdef0) - sizeof(struct WdVortexMeshDef *)];
    struct WdVortexNode node;
    u8 pad14[offsetof(struct MeshInstance, meshdef0[0].mtx) - offsetof(struct MeshInstance, meshdef0) - sizeof(struct WdVortexNode)];
    f32 rootMtx[4][3];
};

struct WdVortexCtx {
    struct WdVecFrame tex;
    struct WdVortexMesh *mesh;
    f32 scale;
    f32 scaleXyz[3];
    f32 radius;
    f32 spinAngle;
    u16 parent;
    u16 slotCat14;
    u16 slotCat6;
    u16 index;
    struct SndEmitter audio;
    u8 audioActive;
    u8 dying;
    u16 spray;
    void *cinematicMesh;
};

struct WdNpcSelf {
    void *unk00;
    struct WdVortexCtx *ctx;
    void *frame;
    u32 mesh;
    u32 object;
    u16 flags;
    u16 index;
};

struct WdNotifyMsg {
    u16 sender;
    u16 kind;
    u8 pad04[0x18 - 0x4];
    u8 type;
    u8 pad19[3];
};

struct WdVortexHitMsg {
    u16 projectile;
    u8 pad02[6];
    f32 *hit;
};

struct WdParentFrame {
    union {
        struct WdTurretFrame r;
        Mat4x3 m;
    } frame; /* 0x00: pos, fwd, up, vel */
};

extern f32 gMissionElapsedTime;

struct WdShieldCtx {
    struct WdVecFrame tex;
    struct WdVortexMesh *mesh;
    void *actor;
    f32 radius;
    f32 scale;
    f32 localFrame[4][3];
    u16 parent;
    u8 pad72[0x78 - 0x72];
    u16 slotCat14;
    u16 slotCat6;
    s16 state;
    u8 pad7E[2];
    struct SndEmitter audio;
    u8 audioActive;
};

struct WdShieldHitMsg {
    u16 projectile;
    u8 pad02[2];
    u16 weaponType;
    u16 strength;
};


s32 npcShieldGeneratorUpdate(struct WdNpcSelf *self, u16 action, void *arg) {
    f32 m[4][3];
    f32 inv[4][3];
    f32 rel[3];
    f32 out[4][3];
    f32 m2[4][3];
    f32 m3[4][3];
    f32 pos[3];
    f32 vel[3];
    struct WdNotifyMsg ev;
    s32 i;
    s32 n;
    struct WdShieldCtx *s;
    struct WdShieldSpawn *sp;
    struct WdParentFrame *p;
    struct WdParentFrame *q;
    struct WdShieldHitMsg *msg;
    f32 a;
    f32 b;
    f32 c;
    f32 t;

    s = (struct WdShieldCtx *)self->ctx;
    switch (action) {
        case 1:
            sp = arg;
            s->mesh = (struct WdVortexMesh *)instantiateHobObjectByName("shldgen");
            s->tex = *(struct WdVecFrame *)sp->frame;
            s->tex.vel[0] = s->tex.vel[1] = s->tex.vel[2] = 0.0f;
            s->scale = 1.0f / s->mesh->def->scale * sp->scale;
            buildMat34FromFrame(s->mesh->rootMtx, (f32 (*)[3])&s->tex, s->scale);
            self->frame = s;
            self->mesh = (u32)(uintptr_t)s->mesh;
            s->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], (struct NpcContext *)self);
            s->slotCat6 = linkNpcIntoChain(gNpcCategoryHeads[6], (struct NpcContext *)self);
            s->radius = s->mesh->def->radius * s->scale;
            createAndInitObject((struct ActorObject **)&s->actor, 0, (struct NpcContext *)self, initShieldGeneratorActor, (struct UnkObjectSpawnData *)sp);
            s->parent = sp->parent;
            q = getNpcFrame(sp->parent);
            buildMat34FromFrame(m, q->frame.m, 1.0f);
            m[3][0] = m[3][1] = m[3][2] = 0.0f;
            mat3x3InverseInto(inv, m);
            rel[0] = s->tex.pos[0] - q->frame.m[0][0];
            rel[1] = s->tex.pos[1] - q->frame.m[0][1];
            rel[2] = s->tex.pos[2] - q->frame.m[0][2];
            transformVec3ByMat34(inv, rel, out[0]);
            transformVec3ByMat34(inv, s->tex.fwd, out[1]);
            transformVec3ByMat34(inv, s->tex.up, out[2]);
            buildMat34FromFrame(s->localFrame, out, 1.0f);
            s->audioActive = 1;
            sndAddEmitterEx(&s->audio, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 18.0f, 0.6f, 7, 0x66, 1, 0x7D, 0x50);
            return 1;
        case 2:
            if (s->audioActive == 1) {
                sndRemoveEmitter(&s->audio);
            }
            clearPendingAndDestroyChildNpc(&s->actor);
            releaseMeshInstance((struct MeshInstance *)s->mesh);
            return 1;
        case 3:
            p = getNpcFrame(s->parent);
            if (p == NULL) {
                return 1;
            }
            buildMat34FromFrame(m2, p->frame.m, 1.0f);
            mat3x4Multiply(m2, s->localFrame, m3);
            extractFrameFromMat34((f32 (*)[3])&s->tex, m3);
            *(WdRow *)s->tex.vel = p->frame.r.vel;
            switch (s->state) {
            case 0:
                break;
            case 1:
                n = (s16)((s16)rand() % 3) + 7;
                for (i = 0; i < n; i++) {
                    randomDirectionInCone(pos, vel, s->radius / 3.0f, 0x3C, 0, 0);
                    pos[0] += s->tex.pos[0];
                    pos[1] += s->tex.pos[1];
                    pos[2] += s->tex.pos[2];
                    scaleVec3ByRandomRange(vel, 1.5f, 3.0f);
                    t = ((rand() & 0x7F) - 64.0f) / 12.8f;
                    a = fabsfAsm(t) + 12.0f;
                    t = ((rand() & 0x7F) - 64.0f) * 0.015625f;
                    b = fabsfAsm(t) + 1.5f;
                    t = ((rand() & 0x7F) - 64.0f) / 320.0f;
                    c = fabsfAsm(t) + 0.2f;
                    spawnDebris1Npc(pos, vel, a, b, c);
                    spawnCameraConeSparkBurst(pos, 0.1f, 2.0f);
                }
                spawnOrientedNpc(2, s->tex.pos, 0, 0, s->scale * 25.0f, s->scale * 30.0f, 1.0f, 1.0f);
                spawnOrientedNpc(3, s->tex.pos, 0, 0, s->scale * 22.0f, s->scale * 34.0f, 1.0f, 0.8f);
                spawnExplosionSprite(s->tex.pos, s->radius * 4.0f);
                sndAddEmitter(0, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 24.0f, 0.7f, 0, 0x22, 0x7F, 0x50);
                destroyNpcSlotByIndex(self->index);
                return 1;
            }
            destroyObjectOwnedNpcSlot(s->actor);
            return 1;
        case 4:
            buildMat34FromFrame(s->mesh->rootMtx, (f32 (*)[3])&s->tex, s->scale);
            submitMeshInstanceIfVisible(((struct NpcRenderMsg *)arg)->ctx, (struct MeshInstance *)s->mesh, s->tex.pos, s->radius);
            if (s->audioActive != 0) {
                sndUpdateEmitter(&s->audio, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 0x7D);
            }
            break;
        case 5:
            msg = arg;
            if (msg->weaponType != 7 || getNpcCurrentHealth(s->actor) >= 0) {
                spawnNpcHitImpactEffects(msg);
                sndAddEmitter(0, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 20.0f, 0.4f, 0, 0x2A, 0x78, 0x3C);
                if (dealDamageToNpc(s->actor, msg->strength) <= 0) {
                    s->state = 1;
                    unregisterAndFreeNpcSlot(s->slotCat14, (struct NpcContext *)self);
                    unregisterAndFreeNpcSlot(s->slotCat6, (struct NpcContext *)self);
                    linkNpcIntoChain(gNpcCategoryHeads[10], (struct NpcContext *)self);
                    setObjectFlagBit4((struct NpcContext *)self);
                    ev.type = 0xF;
                    ev.sender = self->index;
                    ev.kind = 1;
                    slotDispatcherIter(s->parent, 9, &ev);
                    if (s->audioActive == 1) {
                        sndRemoveEmitter(&s->audio);
                    }
                    s->audioActive = 0;
                }
            }
            if (msg->projectile != 0xFFFF) {
                destroyNpcSlotByIndex(msg->projectile);
            }
            break;
        case 7:
            dispatchSlotAction5IfActive(self, arg);
            break;
    }
    return 1;
}

s32 npcVortexUpdate(struct WdNpcSelf *self, u16 msg, void *arg) {
    f32 spray[3];
    char name[8];
    f32 q[4];
    struct WdNotifyMsg ev;
    struct WdVortexCtx *s;
    struct WdVortexSpawn *v;
    f32 f;
    f32 dt;
    void *src;
    struct WdVortexNode *head UNUSED;

    s = self->ctx;
    switch (msg) {
        case 1:
            v = arg;
            s = rs_malloc(sizeof(*s), 0);
            self->ctx = s;
            self->flags |= 0x100;
            s->mesh = (struct WdVortexMesh *)instantiateHobObjectByName("vortex");
            setMeshInstanceFlags((struct MeshInstance *)s->mesh, 0, 0x10000, 0);
            s->tex = v->tex;
            s->tex.vel[0] = s->tex.vel[1] = s->tex.vel[2] = 0.0f;
            f = s->mesh->def->scale;
            s->scale = f * v->scale[0];
            s->scaleXyz[0] = f * v->scale[0];
            s->scaleXyz[1] = f * v->scale[1];
            s->scaleXyz[2] = f * v->scale[2];
            buildMat34FromFrameScaled3(s->mesh->rootMtx, (f32 (*)[3])&s->tex, s->scaleXyz);
            self->frame = s;
            self->mesh = (u32)(uintptr_t)s->mesh;
            s->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], (struct NpcContext *)self);
            s->slotCat6 = linkNpcIntoChain(gNpcCategoryHeads[6], (struct NpcContext *)self);
            s->radius = s->mesh->def->radius * f * v->scale[1] * 100.0f;
            s->dying = 0;
            s->parent = v->parent;
            s->cinematicMesh = v->src;
            s->index = v->idx;
            s->audioActive = 1;
            s->spinAngle = 0.0f;
            sndAddEmitterEx(&s->audio, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 10.0f, 0.6f, 0xF, 0x66, 1, 0x78, 0x28);
            spray[0] = s->scale * 0.9f;
            spray[1] = s->scale * 0.6f;
            spray[2] = s->scale * 0.9f;
            s->spray = spawnWaterSprayNpc(self->index, spray);
            break;
        case 2:
            if (s->audioActive == 1) {
                sndRemoveEmitter(&s->audio);
            }
            releaseMeshInstance((struct MeshInstance *)s->mesh);
            break;
        case 3:
            dt = *(f32 *)arg;
            name[0] = '0';
            name[1] = s->index + '1';
            name[2] = 0;
            if (gCinematicActive != 0) {
                src = s->cinematicMesh;
            } else if (getNpcFrame(s->parent) == NULL) {
                return 1;
            } else {
                src = (void *)(getNpcContextByIndex(s->parent)->mesh);
            }
            computeAttachPointTransform(src, name, 0, (f32 *)&s->tex, 0, 0);
            s->tex.up[0] = -s->tex.up[0];
            s->tex.up[1] = -s->tex.up[1];
            s->tex.up[2] = -s->tex.up[2];
            if (gCinematicActive == 0) {
                *(WdRow *)s->tex.vel = ((struct WdParentFrame *)getNpcFrame(s->parent))->frame.r.vel;
            } else {
                s->tex.vel[0] = 0.0f;
                s->tex.vel[1] = 0.0f;
                s->tex.vel[2] = 0.0f;
            }
            s->spinAngle = floatModulo(s->spinAngle + 2.0f, 360.0f);
            quatFromAxisAngle(q, s->tex.up, s->spinAngle);
            rotateVec3ByQuat(q, s->tex.fwd, s->tex.fwd);
            if (s->dying == 0) {
                s->scaleXyz[1] = (sampleTerrainHeightAtWorldXz(s->tex.pos[0], s->tex.pos[2], D_main_bss_80138058, 0) -
                               s->tex.pos[1] + 0.7f) / s->scale;
                if (gCinematicActive != 0) {
                    s->scaleXyz[1] *= sinf(gMissionElapsedTime * 3.0f) * 0.3f + 2.5f;
                }
                if (s->scaleXyz[1] <= 0.0f) {
                    s->scaleXyz[1] = 0.001f;
                }
            } else {
                if (s->spray != 0xFFFF) {
                    destroyNpcSlotByIndex(s->spray);
                    s->spray = 0xFFFF;
                }
                s->scaleXyz[1] -= dt * 3.0f;
                if (s->scaleXyz[1] <= 0.0f) {
                    if (gCinematicActive == 0) {
                        ev.type = 0xF;
                        ev.sender = self->index;
                        ev.kind = 2;
                        slotDispatcherIter(s->parent, 9, &ev);
                    }
                    destroyNpcSlotByIndex(self->index);
                    return 1;
                }
            }
            s->radius = s->mesh->def->radius * s->scaleXyz[1];
            break;
        case 4:
            buildMat34FromFrameScaled3(s->mesh->rootMtx, (f32 (*)[3])&s->tex, s->scaleXyz);
            if (gCinematicActive != 0) {
                if ((s->mesh->node.next = **(struct WdVortexNode ***)arg) != NULL) {
                    s->mesh->node.next->prev = &s->mesh->node;
                }
                s->mesh->node.prev = NULL;
                **(struct WdVortexNode ***)arg = &s->mesh->node;
            } else {
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)arg)->ctx, (struct MeshInstance *)s->mesh, s->tex.pos, 100.0f);
            }
            if (s->audioActive != 0) {
                sndUpdateEmitter(&s->audio, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 0x78);
            }
            break;
        case 5:
            if (((struct WdVortexHitMsg *)arg)->hit != NULL) {
                spawnRandomScaleColoredEffectAltVariant(((struct WdVortexHitMsg *)arg)->hit, 0.4f);
            }
            sndAddEmitter(0, (struct SndFVector *)s->tex.pos, (struct SndFVector *)s->tex.vel, 20.0f, 0.4f, 0, 0x2A, 0x78, 0x50);
            if (((struct WdVortexHitMsg *)arg)->projectile != 0xFFFF) {
                destroyNpcSlotByIndex(((struct WdVortexHitMsg *)arg)->projectile);
            }
            break;
        case 9:
            if (((struct WdNotifyMsg *)arg)->type == 0x10) {
                s->dying = 1;
            }
            break;
    }
    return 1;
}


void resetVacuumTextureAnimsRegistered(void) {
    gVacuumTextureAnimsRegistered = 0;
}

struct WdTemplateInitView {
    u8 pad00[0x6C];
    u8 healthData[0xA8 - 0x6C];
    f32 swaySpeed;
    f32 tiltAmplitude;
    f32 tiltPeriod;
    s32 detail;
    u8 padB8[0xD8 - 0xB8];
    f32 vacuumRange[1];
    f32 vacuumAngle[1];
    f32 vacuumPull[1];
};

struct WdInitCtx {
    u8 pad00[offsetof(struct WdCtx, tmpl)];
    struct WdTemplateInitView *tmpl;
    struct ActorObject *actor;
    u8 pad3C[0x54 - 0x3C];
    f32 sway;
    f32 swaySpeed;
    f32 tiltAngle;
    f32 tiltPhase;
    f32 tiltRate;
    f32 tiltAmplitude;
    s32 tiltBlend;
    u8 pad70[0xD8 - 0x70];
    u8 firstDeadParts;
    u8 collapsing;
    u8 padDA[2];
    f32 vacuumDot;
    f32 vacuumRange;
    f32 vacuumPull;
    s32 part0Health;
    s32 part1Health;
    s32 part2Health;
    s32 part3Health;
    u8 shieldUp;
    u8 partsDead;
    s16 partsDeadCount;
    u8 padFC[offsetof(struct WdCtx, state) - offsetof(struct WdCtx, vortex)];
    s16 state;
    u8 pad1B4[offsetof(struct WdCtx, vacuumTimer) - offsetof(struct WdCtx, emitterCount)];
    s32 vacuumTimer;
};

struct WdInitOwner {
    u8 pad0[offsetof(struct NpcContext, ctx)];
    struct WdInitCtx *ctx;
};

extern s32 gMissionDifficulty;
f32 cosf(f32);

void initWorldDevastatorActor(struct WdInitOwner *self) {
    struct WdInitCtx *ctx = self->ctx;
    struct WdTemplateInitView *p;
    struct WdTemplateInitView *data;
    s32 health;
    struct ActorObject *obj;
    u8 *healthData;
    f32 vacuumDot;

    obj = ctx->actor;
    p = ctx->tmpl;
    // TODO(revisit): identical-arms trick, needed to match. Both ifs below have identical arms, which jump2
    // cross-jumps away (no code).
    // This one is a cse block boundary between the data = p copy and the call, so the load stays in a2
    // and data gets its own saved register (move s1,a2 in the delay slot).
    if (obj) {
        ctx->state = 0;
        healthData = p->healthData;
        data = p;
    } else {
        ctx->state = 0;
        healthData = p->healthData;
        data = p;
    }
    health = setNpcHealth(obj, (s32 *)healthData, p);
    ctx->part0Health = ctx->part1Health = ctx->part2Health = ctx->part3Health = health;
    ctx->partsDead = 0;
    ctx->partsDeadCount = 0;
    ctx->shieldUp = 1;
    ctx->sway = ((f32)(rand() & 0x7F) - 64.0f) / 64.064064f;
    ctx->swaySpeed = data->swaySpeed;
    ctx->tiltAngle = 0.0f;
    ctx->tiltPhase = 0.0f;
    ctx->tiltRate = 1.0f / data->tiltPeriod;
    ctx->tiltAmplitude = data->tiltAmplitude;
    ctx->firstDeadParts = 0;
    ctx->collapsing = 0;
    ctx->tiltBlend = 0;
    ctx->vacuumTimer = 0;
    vacuumDot = cosf(0.017453292f * (gMissionDifficulty + (f32 *)data)[0xDC / 4]);
    // TODO(revisit): identical-arms trick (see above). The block split makes the %hi(gMissionDifficulty) pseudo
    // span blocks (global), so it gets s2 after ctx/data. Straight-line code scores 35; the stores alone in a
    // do/while(0), 36; the stores alone under the NULL check (a real branch), 4.
    if (ctx != NULL) {
        ctx->vacuumDot = vacuumDot;
        ctx->vacuumRange = (gMissionDifficulty + (f32 *)data)[0xD8 / 4];
        ctx->vacuumPull = (gMissionDifficulty + (f32 *)data)[0xE0 / 4];
        setObjectDetailLevel(ctx->actor, ctx->tmpl->detail);
    } else {
        ctx->vacuumDot = vacuumDot;
        ctx->vacuumRange = (gMissionDifficulty + (f32 *)data)[0xD8 / 4];
        ctx->vacuumPull = (gMissionDifficulty + (f32 *)data)[0xE0 / 4];
        setObjectDetailLevel(ctx->actor, ctx->tmpl->detail);
    }
}

struct WdShieldInitCtx {
    u8 pad00[0x34];
    struct ActorObject *actor;
    u8 pad38[0x44];
    s16 state;
};

struct WdShieldInitOwner {
    u8 pad0[4];
    struct WdShieldInitCtx *ctx;
};


void initShieldGeneratorActor(struct NpcContext *self, void *unused1 UNUSED, struct UnkObjectSpawnData *spawn) {
    struct WdShieldInitOwner *owner = (struct WdShieldInitOwner *)self;
    u8 *spawnData = (u8 *)spawn;
    struct WdShieldInitCtx *ctx = owner->ctx;

    ctx->actor->status.b.hasSpawnData = 1;
    setNpcHealth(ctx->actor, (s32 *)(spawnData + 0x34), 0);
    setObjectDetailLevel(ctx->actor, 1);
    ctx->state = 0;
}

INCLUDE_ASM("asm/nonmatchings/main/world_devastator", fake_func_80082268);
