// The ground transport NPC (level dat types 0x2B reb_transport, 0x2D cargo_v01, 0x2E r_combat): it follows its
// path, casts a shadow (CraftShadow), bobs, and aims one or two turrets at its target (aimGroundTransportTurrets,
// updateGroundTransportTurretMatrices) that fire through the fire*TransportGun* callbacks. NpcActor is its context,
// NpcTmpl its dat item, gGroundTransportTurretDefs / gGroundTransportShadowParams / gGroundTransportGunParams its
// per-kind tables. Entry points: npcGroundTransportUpdate (the message handler) and resetGroundTransportSpeechTimer.
#include "common.h"

#include <stddef.h>

#include "factor5_list.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "PR/ultratypes.h"

#include "mission_overlay/npc_ground_transport.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/math_vec_trig.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/mesh_objects.h"
#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/speech_playback.h"
#include "main/craft_npc_spawning.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "common_variables.h"
#include "levels.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/scripted_actor_effects.h"

#include "npc_common.h"

/* The level dat item a ground transport is placed from (type 0x2B rebel transport, 0x2D cargo, 0x2E combat). */
struct NpcTmpl {
    u16 type;                           /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1C];             /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                         /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70 */
    s32 destroyWhenOutOfRange;          /* 0x88 */
    s32 nameOffset;                     /* 0x8C */
    f32 pathSpeed;                      /* 0x90: initActorAsType1 speed */
    f32 pathOffsetDist;                 /* 0x94 */
    f32 pathOffsetAngle;                /* 0x98 */
    f32 pathStartTime;                  /* 0x9C */
    f32 pathHeightOffset;               /* 0xA0: setType1ActorHeightOffset */
    f32 bobAmplitude;                   /* 0xA4 */
    s32 detailLevel;                    /* 0xA8 */
    s32 wantsFourthSlot;                /* 0xAC */
    s32 targetMode;                     /* 0xB0: to updateActorTargetSelection */
    s32 targetAltMode;                  /* 0xB4 */
    u8 padB8[0xCC - 0xB8];              /* 0xB8: per-difficulty arrays (0xC0 turret turn rate, 0xDC aim weight) */
    f32 gunBurstDuration;               /* 0xCC: to initActorGun */
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
};

typedef struct {
    f32 m[4][3];
} NpcMat;

typedef struct {
    f32 v[3];
} NpcVec3;

/* Rows: position, forward, up, velocity. */
union NpcFrame {
    Mat4x3 m;
    NpcMat mat;
    struct BankingBasis basis;
    NpcVec3 row[4];
};

struct NpcNodeXform {
    u8 pad00[offsetof(struct meshdef0, flags)];
    u32 flags;
    f32 pivot[3];
    f32 scale[3];
    f32 rot[4];
    f32 pos[3];
};

struct NpcActor {
    union NpcFrame frame;                   /* 0x00 */
    struct MeshInstance *mesh;                  /* 0x30 */
    struct NpcTmpl *tmpl;                   /* 0x34 */
    void *object;                           /* 0x38 */
    u8 *yawNodes[2];                        /* 0x3C: turret parts that yaw (mesh nodes) */
    u8 *barrelNodes[2];                     /* 0x44: barrel parts that pitch and recoil */
    struct NpcNodeXform *yawNodeDefs[2];    /* 0x4C */
    struct NpcNodeXform *barrelNodeDefs[2]; /* 0x54 */
    f32 radius;                             /* 0x5C */
    f32 scale;                              /* 0x60 */
    f32 turretYaw[2];                       /* 0x64 */
    f32 turretPitch[2];                     /* 0x6C */
    u16 slot74;                             /* 0x74: NPC slot ids */
    u16 slot76;
    u16 slot78;
    u16 slot7A;                             /* 0xFFFF when not wanted */
    struct CraftShadow *shadow;             /* 0x7C */
    f32 bobPhase;                           /* 0x80 */
    f32 bobSpeed;                           /* 0x84 */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u16 pitchBend;                          /* 0xCC: 0x2000, the centre value */
    u8 engineAudioActive;                   /* 0xCE */
    u8 kind;                                /* 0xCF: 0 rebel transport, 1 cargo, 2 combat */
    s8 outOfRangeTicks;                     /* 0xD0 */
    u8 state;                               /* 0xD1: 0 start, 1 alive, 2 destroyed */
    s16 unkD2;
    f32 turretTurnRate;                     /* 0xD4: degrees per 1/30 s */
    f32 pathSpeed;                          /* 0xD8: tmpl->pathSpeed */
    f32 recoilTime[2];                      /* 0xDC: 0 when the gun fires, back to 1 at 4 per second */
    f32 recoilAmount[2];                    /* 0xE4: 0 -> 1 -> 0 over recoilTime */
};

struct NpcOwner {
    u8 pad0[4];
    struct NpcActor *ctx;
};

struct NpcCueDef {
    f32 scale[3]; /* shot scale (dispatchCueByCategory) */
    f32 val;
};

extern s32 gMissionDifficulty;
extern char strTransportAttachPointA[];

struct SndEmitter;
struct SndFVector;

struct NpcTurretDef {
    char *yawNodeNames[2];
    char *barrelNodeNames[2];
    NpcVec3 aimOffset[2];
    f32 yawMax[2];
    f32 yawMin[2];
    f32 pitchMax[2];
    f32 pitchMin[2];
    f32 recoilDistance[2];
};

struct NpcShadowDef {
    f32 fadeHeight;
    f32 lightShift;
    f32 halfLength;
    f32 halfWidth;
    f32 forwardOffset;
    f32 alphaScale;
    u16 unk18;
    u16 shadowType;
};

f32 gGroundTransportLodDistances[] = { 19.0f };
NpcVec3 gGroundTransportForwardAxis = { { 0.0f, 0.0f, 1.0f } };
struct NpcShadowDef gGroundTransportShadowParams[3] = {
    { 1.0f, 1.0f, 42.0f, 8.0f, -1.0f, 0.85f, 0, 10 },
    { 1.0f, 1.0f, 42.0f, 8.0f, -1.0f, 0.85f, 0, 10 },
    { 1.0f, 1.0f, 18.0f, 8.0f, 0.0f, 0.85f, 0, 11 },
};
struct NpcCueDef gGroundTransportGunParams[3] = {
    { { 0.5f, 0.5f, 1.0f }, 10.0f },
    { { 0.5f, 0.5f, 1.0f }, 10.0f },
    { { 1.0f, 1.0f, 1.5f }, 10.0f },
};
struct NpcCueDef gCombatTransportTwinGunParams = { { 0.5f, 0.5f, 0.5f }, 10.0f };
struct NpcTurretDef gGroundTransportTurretDefs[3] = {
    {
        { "top_tran", NULL },
        { "rohr_tra", NULL },
        { { { 0.0f, 8.13333f, 0.0f } }, { { 0.0f, 0.0f, 0.0f } } },
        { 181.0f, 0.0f },
        { -181.0f, 0.0f },
        { 45.0f, 0.0f },
        { 0.0f, 0.0f },
        { 1.2f, 0.0f },
    },
    {
        { "top_tran", NULL },
        { "rohr_tra", NULL },
        { { { 0.0f, 8.13333f, 0.0f } }, { { 0.0f, 0.0f, 0.0f } } },
        { 181.0f, 0.0f },
        { -181.0f, 0.0f },
        { 45.0f, 0.0f },
        { 0.0f, 0.0f },
        { 1.2f, 0.0f },
    },
    {
        { "top_tran", "top_tr2" },
        { "barrel_t", "rohr_tr2" },
        { { { 0.0f, 7.69f, 0.0f } }, { { 0.0f, 12.16f, 0.0f } } },
        { 100.0f, 181.0f },
        { -100.0f, -181.0f },
        { 45.0f, 45.0f },
        { 0.0f, 0.0f },
        { 1.2f, 1.2f },
    },
};
u32 D_mission_overlay_8010AAF4[3] = { 0, 0xC7C00058, 0x3C018010 };

f32 gGroundTransportNextHitSpeechTime;

s32 fireRebelTransportGun(struct NpcOwner *owner, s32 channel);
s32 fireCargoTransportGun(struct NpcOwner *owner, s32 channel);
s32 fireCombatTransportTwinGuns(struct NpcOwner *owner, s32 channel);
s32 fireCombatTransportGun(struct NpcOwner *owner, s32 channel);

void initGroundTransportObject(struct NpcOwner *owner) {
    struct NpcActor *actor = owner->ctx;
    struct NpcTmpl *tmpl = actor->tmpl;
    s32 j;
    s32 i;

    actor->state = 0;
    for (j = 0; j < 2; j++) {
        actor->turretYaw[j] = 0;
        actor->turretPitch[j] = 0;
        actor->recoilTime[j] = 1.0f;
        actor->recoilAmount[j] = 0;
    }
    actor->unkD2 = 0;
    actor->pathSpeed = actor->tmpl->pathSpeed;
    setNpcHealth(actor->object, &actor->tmpl->health, actor->tmpl);
    setObjectDetailLevel(actor->object, actor->tmpl->detailLevel);
    i = gMissionDifficulty;
    actor->turretTurnRate = ((f32 *)(i + (s32 *)actor->tmpl))[0xC0 / 4];
    initActorTargeting(actor->object, (i + (f32 *)actor->tmpl)[0xB8 / 4], (i + (f32 *)actor->tmpl)[0xBC / 4],
                          (i + (f32 *)actor->tmpl)[0xC4 / 4], ((f32 *)(i + (s32 *)actor->tmpl))[0xC8 / 4]);
    switch (actor->kind) {
    case 0:
        initActorGun(actor->object, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireRebelTransportGun, 0, gGroundTransportGunParams[actor->kind].val, 15.0f, 0);
        break;
    case 1:
        initActorGun(actor->object, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireCargoTransportGun, 0, gGroundTransportGunParams[actor->kind].val, 15.0f, 0);
        break;
    case 2:
        initActorGun(actor->object, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireCombatTransportGun, 0, gGroundTransportGunParams[actor->kind].val,
                                15.0f, 0);
        initActorGun(actor->object, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireCombatTransportTwinGuns, 1, gCombatTransportTwinGunParams.val, 15.0f, 0);
        break;
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_ground_transport", strTransportAttachPointA);

s32 fireRebelTransportGun(struct NpcOwner *owner, s32 channel UNUSED) {
    struct NpcActor *actor = owner->ctx;
    Mat4x3 buf;
    f32 progress;
    f32 weight;
    u8 hit;

    computeAttachPointTransform(actor->mesh, strTransportAttachPointA, 0, buf[0], 0, 0);
    weight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gGroundTransportGunParams[actor->kind].val, weight);
    }
    hit = checkGunLineOfFire(actor->object, buf[0], 0, &progress);
    if (hit == 1) {
        actor->recoilTime[0] = 0.0f;
        triggerCueWithSlotEffect(actor->object, 0, buf[0], gGroundTransportGunParams[actor->kind].scale, hit,
                                 gGroundTransportGunParams[actor->kind].val, progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 18.0f, 0.5f, 0, 0x48, 0x6E, 0x28);
    }
    return 0;
}

s32 fireCargoTransportGun(struct NpcOwner *owner, s32 channel UNUSED) {
    struct NpcActor *actor = owner->ctx;
    Mat4x3 buf;
    f32 progress;
    f32 weight;
    u8 hit;

    computeAttachPointTransform(actor->mesh, strTransportAttachPointA, 0, buf[0], 0, 0);
    weight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gGroundTransportGunParams[actor->kind].val, weight);
    }
    hit = checkGunLineOfFire(actor->object, buf[0], 0, &progress);
    if (hit == 1) {
        actor->recoilTime[0] = 0.0f;
        triggerCueWithSlotEffect(actor->object, 2, buf[0], gGroundTransportGunParams[actor->kind].scale, hit,
                                 gGroundTransportGunParams[actor->kind].val, progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 18.0f, 0.4f, 0, 0x48, 0x6E, 0x28);
    }
    return 0;
}

s32 fireCombatTransportTwinGuns(struct NpcOwner *owner, s32 channel UNUSED) {
    struct NpcActor *actor = owner->ctx;
    Mat4x3 buf0;
    Mat4x3 buf1;
    Mat4x3 mtx;
    f32 progress;
    f32 weight;
    u8 hit;

    computeAttachPointTransform(actor->mesh, "a_b", 0, buf0[0], mtx, 0);
    computeAttachPointTransform(actor->mesh, "a_b", 1, buf1[0], mtx, 1);
    weight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf0, gCombatTransportTwinGunParams.val, weight);
        resolveNpcAttachmentPos(actor->object, buf1, gCombatTransportTwinGunParams.val, weight);
    }
    hit = checkGunLineOfFire(actor->object, buf0[0], 1, &progress);
    if (hit == 1) {
        actor->recoilTime[1] = 0.0f;
        triggerCueWithSlotEffect(actor->object, 0, buf0[0], gCombatTransportTwinGunParams.scale, hit,
                                 gCombatTransportTwinGunParams.val, progress);
        triggerCueWithSlotEffect(actor->object, 0, buf1[0], gCombatTransportTwinGunParams.scale, 0,
                                 gCombatTransportTwinGunParams.val, progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 18.0f, 0.3f, 0, 0x1D, 0x78, 0x28);
    }
    return 0;
}

s32 fireCombatTransportGun(struct NpcOwner *owner, s32 channel UNUSED) {
    struct NpcActor *actor = owner->ctx;
    Mat4x3 buf;
    f32 progress;
    f32 weight;
    u8 hit;

    computeAttachPointTransform(actor->mesh, strTransportAttachPointA, 0, buf[0], 0, 0);
    weight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gGroundTransportGunParams[actor->kind].val, weight);
    }
    hit = checkGunLineOfFire(actor->object, buf[0], 0, &progress);
    if (hit == 1) {
        actor->recoilTime[0] = 0.0f;
        triggerCueWithSlotEffect(actor->object, 0, buf[0], gGroundTransportGunParams[actor->kind].scale, hit,
                                 gGroundTransportGunParams[actor->kind].val, progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 19.0f, 0.5f, 0, 0x48, 0x78, 0x28);
    }
    return 0;
}


void fireGroundTransportGunsWhenVisible(struct NpcActor *actor, f32 dt) {
    s32 i;
    NpcMat saved;
    NpcMat mtx;

    for (i = 0; i < 2; i++) {
        if (isPendingChildNpcActive(actor->object) != 1) {
            continue;
        }
        saved = actor->frame.mat;
        buildRotationMatrixX(mtx.m, actor->turretPitch[i]);
        rotateMat34Y(mtx.m, actor->turretYaw[i]);
        transformVec3ByMat34(mtx.m, saved.m[1], actor->frame.m[1]);
        transformVec3ByMat34(mtx.m, saved.m[2], actor->frame.m[2]);
        if (validateActorTargetLOS(actor->object) == 1) {
            switch (i) {
            case 0:
                tickActorGun(actor->object, dt, 0, 0);
                break;
            case 1:
                tickActorGun(actor->object, dt, 0, 1);
                break;
            }
        }
        actor->frame.mat = saved;
    }
}

struct NpcObjState {
    u8 node[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u16 pitchBend;       /* 0x44 */
    u8 turretAudioActive; /* 0x46 */
    struct GlowNode dat;  /* 0x48 */
};

struct NpcObj {
    u8 pad0[offsetof(struct ActorObject, payload)];
    struct NpcObjState *objState;
};


/* The yaw/pitch helpers, the same as craftSignedYaw/craftSignedPitch in npc_train_car.c and npc_water_craft.c. The yaw inline's locals are
   one stack chunk, so the second branch's locals reuse the first branch's slots. */
static inline f32 npcSignedYaw(NpcVec3 *v) {
    NpcVec3 cross;
    NpcVec3 ref;
    NpcVec3 cur;
    f32 angle;

    angle = acosfApprox(vec3Dot(gGroundTransportForwardAxis.v, v->v) /
                                 (vec3Length(gGroundTransportForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    ref = gGroundTransportForwardAxis;
    ref.v[1] = 0.0f;
    cur = *v;
    cur.v[1] = 0.0f;
    vec3Cross(cross.v, ref.v, cur.v);
    if (0.0f <= cross.v[1]) {
        return angle;
    }
    return -angle;
}

static inline f32 npcSignedPitch(NpcVec3 *v) {
    f32 angle;

    angle = acosfApprox(vec3Dot(gGroundTransportForwardAxis.v, v->v) /
                                 (vec3Length(gGroundTransportForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    if (v->v[1] <= 0.0f) {
        return angle;
    }
    return -angle;
}

#define TURRET_DEF (gGroundTransportTurretDefs[actor->kind])

void aimGroundTransportTurrets(struct NpcActor *actor, f32 dt) {
    NpcMat m;
    NpcMat inv;
    NpcVec3 dir;
    NpcVec3 local;
    u8 meshBuf[0x30];
    struct NpcObjState *st;
    f32 *mesh;
    s32 i;
    u8 startMotorSound;
    f32 angle;
    f32 limit;

    for (i = 0; i < 2; i++) {
        if (isPendingChildNpcActive(actor->object) == 1 && computeActorAnchorDeltaAfterLOS(actor->object) == 1) {
            NpcVec3 axis;
            f32 quat[4];

            mesh = getObjectMeshTransformOrLocal(actor->object, meshBuf);
            buildMat34FromFrame(m.m, actor->frame.m, 1.0f);
            mat3x3InverseInto(inv.m, m.m);
            transformVec3ByMat34(inv.m, mesh, local.v);
            local.v[0] += TURRET_DEF.aimOffset[i].v[0] * actor->scale;
            local.v[1] += TURRET_DEF.aimOffset[i].v[1] * actor->scale;
            local.v[2] += TURRET_DEF.aimOffset[i].v[2] * actor->scale;
            vec3NormalizeInto(dir.v, local.v);
            buildRotationMatrixX(m.m, actor->turretPitch[i]);
            rotateMat34Y(m.m, actor->turretYaw[i]);
            transformVec3ByMat34(m.m, gGroundTransportForwardAxis.v, local.v);
            angle = acosfApprox(vec3Dot(local.v, dir.v)) * 57.29578f;
            /* if/else with the stop-sound code in each branch (cross-jumping merges them): a goto to a shared
               label keeps this block's locals from being freed, and the frame grows by 0x20. */
            if (angle > 0.001f) {
                startMotorSound = 0;
                if (angle > 10.0f) {
                    startMotorSound = 1;
                }
                limit = actor->turretTurnRate * (dt * 30.0f);
                if (limit < angle) {
                    angle = limit;
                }
                vec3Cross(axis.v, local.v, dir.v);
                normalize_vector(axis.v);
                quatFromAxisAngle(quat, axis.v, angle);
                rotateVec3ByQuat(quat, local.v, dir.v);
                axis.v[1] = 0.0f;
                axis.v[0] = dir.v[0];
                axis.v[2] = dir.v[2];
                angle = npcSignedYaw(&axis);
                buildRotationMatrixY(m.m, -angle);
                transformVec3ByMat34(m.m, dir.v, axis.v);
                axis.v[0] = 0.0f;
                actor->turretYaw[i] = angle;
                actor->turretPitch[i] = npcSignedPitch(&axis);
                if (TURRET_DEF.yawMax[i] < actor->turretYaw[i]) {
                    actor->turretYaw[i] = TURRET_DEF.yawMax[i];
                    startMotorSound = 0;
                } else if (actor->turretYaw[i] < TURRET_DEF.yawMin[i]) {
                    actor->turretYaw[i] = TURRET_DEF.yawMin[i];
                    startMotorSound = 0;
                }
                if (TURRET_DEF.pitchMax[i] < actor->turretPitch[i]) {
                    actor->turretPitch[i] = TURRET_DEF.pitchMax[i];
                    startMotorSound = 0;
                } else if (actor->turretPitch[i] < TURRET_DEF.pitchMin[i]) {
                    actor->turretPitch[i] = TURRET_DEF.pitchMin[i];
                    startMotorSound = 0;
                }
                if (startMotorSound) {
                    st = ((struct NpcObj *)actor->object)->objState;
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        st->pitchBend = 0x2000;
                        switch (actor->kind) {
                        case 0:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        case 1:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        case 2:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        }
                    }
                }
            } else {
                st = ((struct NpcObj *)actor->object)->objState;
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter((void *)st);
                }
            }
        } else {
            NpcMat m2;
            NpcVec3 rotated;
            NpcVec3 tvec;
            NpcVec3 flat;
            f32 quat2[4];

            buildRotationMatrixX(m2.m, actor->turretPitch[i]);
            rotateMat34Y(m2.m, actor->turretYaw[i]);
            transformVec3ByMat34(m2.m, gGroundTransportForwardAxis.v, tvec.v);
            angle = acosfApprox(vec3Dot(gGroundTransportForwardAxis.v, tvec.v)) * 57.29578f;
            if (angle > 0.001f) {
                if (angle > 10.0f) {
                    st = ((struct NpcObj *)actor->object)->objState;
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        st->pitchBend = 0x2000;
                        switch (actor->kind) {
                        case 0:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        case 1:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        case 2:
                            sndAddEmitterEx((struct SndEmitter *)st, (struct SndFVector *)actor,
                                                    (struct SndFVector *)actor->frame.m[3], 8.0f, 0.1f, 7, 0x4B, 1, 0x7F, 0x28);
                            break;
                        }
                    }
                }
                limit = actor->turretTurnRate * (dt * 30.0f);
                if (limit < angle) {
                    angle = limit;
                }
                vec3Cross(flat.v, tvec.v, gGroundTransportForwardAxis.v);
                normalize_vector(flat.v);
                quatFromAxisAngle(quat2, flat.v, angle);
                rotateVec3ByQuat(quat2, tvec.v, rotated.v);
                flat.v[1] = 0.0f;
                flat.v[0] = rotated.v[0];
                flat.v[2] = rotated.v[2];
                angle = npcSignedYaw(&flat);
                buildRotationMatrixY(m2.m, -angle);
                transformVec3ByMat34(m2.m, rotated.v, flat.v);
                flat.v[0] = 0.0f;
                actor->turretYaw[i] = angle;
                actor->turretPitch[i] = npcSignedPitch(&flat);
            } else {
                st = ((struct NpcObj *)actor->object)->objState;
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter((void *)st);
                }
            }
        }
    }
}

#undef TURRET_DEF

void updateGroundTransportTurretMatrices(struct NpcActor *actor, f32 dt UNUSED) {
    f32 (*mtx)[3];
    struct NpcNodeXform *node;
    s32 i;

    for (i = 0; i < 2; i++) {
        if (actor->yawNodes[i] != NULL) {
            mtx = ((struct meshdef0_inner *)actor->yawNodes[i])->mtx;
            node = actor->yawNodeDefs[i];
            setMat34Identity(mtx);
            if (node->flags & 1) {
                translateMat34(mtx, -node->pivot[0], -node->pivot[1], -node->pivot[2]);
            }
            if (node->flags & 2) {
                applyScaleToMat3x4(mtx, node->scale[0], node->scale[1], node->scale[2]);
            }
            if (node->flags & 4) {
                rotateMat34ByQuat(mtx, node->rot);
            }
            rotateMat34Y((f32 (*)[3])mtx, actor->turretYaw[i]);
            if ((node->flags & 9) == 9) {
                translateMat34(mtx, node->pos[0] + node->pivot[0], node->pos[1] + node->pivot[1],
                              node->pos[2] + node->pivot[2]);
            } else if ((node->flags & 9) == 8) {
                translateMat34(mtx, node->pos[0], node->pos[1], node->pos[2]);
            } else if (node->flags & 1) {
                translateMat34(mtx, node->pivot[0], node->pivot[1], node->pivot[2]);
            }
        }
        if (actor->barrelNodes[i] != NULL) {
            mtx = ((struct meshdef0_inner *)actor->barrelNodes[i])->mtx;
            node = actor->barrelNodeDefs[i];
            setMat34Identity(mtx);
            if (node->flags & 1) {
                translateMat34(mtx, -node->pivot[0], -node->pivot[1], -node->pivot[2]);
            }
            if (node->flags & 2) {
                applyScaleToMat3x4(mtx, node->scale[0], node->scale[1], node->scale[2]);
            }
            if (node->flags & 4) {
                rotateMat34ByQuat(mtx, node->rot);
            }
            translateMat34(mtx, 0.0f, 0.0f, -actor->recoilAmount[i] * gGroundTransportTurretDefs[actor->kind].recoilDistance[i]);
            rotateMat34X(mtx, actor->turretPitch[i]);
            if ((node->flags & 9) == 9) {
                translateMat34(mtx, node->pos[0] + node->pivot[0], node->pos[1] + node->pivot[1],
                              node->pos[2] + node->pivot[2]);
            } else if ((node->flags & 9) == 8) {
                translateMat34(mtx, node->pos[0], node->pos[1], node->pos[2]);
            } else if (node->flags & 1) {
                translateMat34(mtx, node->pivot[0], node->pivot[1], node->pivot[2]);
            }
        }
    }
    buildMat34FromFrame(actor->mesh->meshdef0[0].mtx, actor->frame.m, actor->scale);
}

/* Message 4 (draw). */
struct NpcDrawMsg {
    struct UnkRenderCtx *render;  /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;     /* 0x08 */
};

/* Message 5 (hit). */
struct NpcHitMsg {
    u16 projectileSlot;            /* 0x00 */
    u16 shooter;                   /* 0x02 */
    u16 hitKind;
    u16 damage;                    /* 0x06 */
};

/* Message 9: the layout after the first word depends on the sub-kind at 0x18. */
struct NpcSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;                       /* 0x00: waitTime (sub-kind 1) or detail level (8) */
    union {
        s32 asInt;
        f32 asFloat;
    } arg1;                        /* 0x04: waitCountMin (1) or ramp speed (2) */
    struct {
        u8 waitCountIdx;
        u8 waitBooleanIdx;
        u8 waitBooleanValue;
    } arg2;                        /* 0x08: setType1ActorParams bytes (1) or ramp min speed (2) */
    u8 pad0B[0x18 - 0xB];
    u8 subKind;                    /* 0x18 */
};

void setFrameFromEulerAngles(Mat4x3, f32, f32, f32);
f32 sinf(f32);
void zmemcpy(void *, void *, u32);

/* Bobs the transport up and down. An inline: its locals form one stack chunk that the destruction
   vectors reuse afterwards. */
static inline void groundTransportBob(struct NpcActor *ctx, f32 dt) {
    NpcMat m;
    f32 off[3];
    f32 out[3];

    ctx->bobPhase += dt * ctx->bobSpeed;
    if (ctx->bobPhase > 1.0f) {
        ctx->bobPhase -= 2.0f;
    }
    buildMat34FromFrame(m.m, ctx->frame.m, 1.0f);
    m.m[3][2] = 0.0f;
    m.m[3][1] = 0.0f;
    m.m[3][0] = 0.0f;
    off[2] = 0.0f;
    off[0] = 0.0f;
    off[1] = sinf(ctx->bobPhase * 3.1415927f) * ctx->tmpl->bobAmplitude * 0.25f;
    transformVec3ByMat34(m.m, off, out);
    ctx->frame.m[0][0] += out[0];
    ctx->frame.m[0][1] += out[1];
    ctx->frame.m[0][2] += out[2];
}

s32 npcGroundTransportUpdate(struct NpcContext *self, u16 msg, void *data) {
    struct NpcActor *ctx;
    struct NpcTmpl *tmpl;
    struct NpcObjState *st;
    struct NpcObjState *state; /* message 1 only (s2 there; st is s0 in messages 2-4, message 5 has its own) */
    char *meshName;
    char *name;
    f32 inv;
    f32 dt;
    f32 step;
    s32 i;
    s32 j;
    s32 n;
    s32 k;                     /* debris loops; the material loop counter i gets its own register */

    ctx = self->ctx;
    switch (msg) {
    case 1:
        tmpl = data;
        ctx->tmpl = data;
        meshName = NULL;
        switch (tmpl->type) {
        case 0x2B:
            ctx->kind = 0;
            meshName = "reb_transport";
            break;
        case 0x2D:
            ctx->kind = 1;
            meshName = "cargo_v01";
            break;
        case 0x2E:
            ctx->kind = 2;
            meshName = "r_combat";
            break;
        }
        ctx->mesh = instantiateHobObjectByName(meshName);
        ctx->mesh->lodDistances = gGroundTransportLodDistances;
        ctx->frame.m[0][0] = tmpl->pos[0];
        ctx->frame.m[0][1] = tmpl->pos[1];
        ctx->frame.m[0][2] = tmpl->pos[2];
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1],
                                inv * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->slot74 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slot76 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
        ctx->outOfRangeTicks = 0;
        ctx->bobPhase = ((f32)(rand() & 0x7F) - 64.0f) / 64.064064f;
        ctx->bobSpeed = 1.0f;
        for (i = 0; i < 2; i++) {
            if (gGroundTransportTurretDefs[ctx->kind].yawNodeNames[i] != NULL) {
                ctx->yawNodes[i] = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, gGroundTransportTurretDefs[ctx->kind].yawNodeNames[i],
                                                        (ctx->yawNodeDefs[i] = 0, (s32 *)&ctx->yawNodeDefs[i]));
            } else {
                ctx->yawNodes[i] = NULL;
            }
            if (gGroundTransportTurretDefs[ctx->kind].barrelNodeNames[i] != NULL) {
                ctx->barrelNodes[i] = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, gGroundTransportTurretDefs[ctx->kind].barrelNodeNames[i],
                                                        (ctx->barrelNodeDefs[i] = 0, (s32 *)&ctx->barrelNodeDefs[i]));
            } else {
                ctx->barrelNodes[i] = NULL;
            }
        }
        ctx->slot78 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slot7A = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slot7A = 0xFFFF;
        }
        createAndInitObject((struct ActorObject **)&ctx->object, 0x80, self, (void *)initGroundTransportObject, NULL);
        state = ((struct NpcObj *)ctx->object)->objState;
        state->turretAudioActive = 0;
        ctx->engineAudioActive = 0;
        /* Integer add: a char * add puts the operands of the addu the other way round. */
        name = (char *)(tmpl->nameOffset + (s32)tmpl);
        if (*name != '-') {
            initActorAsType1(ctx->object, getLevelDatItemByName(name), ctx->pathSpeed, ctx->tmpl->pathStartTime, ctx->tmpl->pathOffsetDist,
                             ctx->tmpl->pathOffsetAngle, 0.0f);
            setType1ActorHeightOffset(ctx->object, ctx->tmpl->pathHeightOffset);
            updateActorFlags(ctx->object, 0x17, 0);
            ctx->engineAudioActive = 1;
            ctx->pitchBend = 0x2000;
            switch (ctx->kind) {
            case 0:
                sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 5.0f, 0.4f, 0xF, 0x4C, 1,
                                        0x50, 0);
                break;
            case 1:
                sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 5.0f, 0.1f, 0xF, 0x4C, 1,
                                        0x50, 0);
                break;
            case 2:
                sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 8.0f, 0.6f, 0xF, 0x4C, 1,
                                        0x78, 0);
                break;
            }
        }
        ctx->shadow = allocateCraftShadow(gGroundTransportShadowParams[ctx->kind].halfWidth * ctx->scale,
                                                    gGroundTransportShadowParams[ctx->kind].halfLength * ctx->scale,
                                                    gGroundTransportShadowParams[ctx->kind].shadowType);
        ctx->shadow->fadeHeight = gGroundTransportShadowParams[ctx->kind].fadeHeight;
        ctx->shadow->forwardOffset = gGroundTransportShadowParams[ctx->kind].forwardOffset * ctx->scale;
        ctx->shadow->lightShift = gGroundTransportShadowParams[ctx->kind].lightShift;
        ctx->shadow->alphaScale = gGroundTransportShadowParams[ctx->kind].alphaScale;
        createMeshGlows(&state->dat, (void *)ctx->mesh);
        return 1;
    case 2:
        st = ((struct NpcObj *)ctx->object)->objState;
        if (st->turretAudioActive == 1) {
            st->turretAudioActive = 0;
            sndRemoveEmitter((void *)st);
        }
        if (ctx->engineAudioActive == 1) {
            ctx->engineAudioActive = 0;
            sndRemoveEmitter((void *)ctx->audio);
        }
        releaseMeshGlows(&st->dat, ctx->mesh);
        if (ctx->shadow != NULL) {
            rs_free(ctx->shadow);
        }
        initActorRenderDescriptorIfUninit(ctx->object, getNpcCurrentHealth(ctx->object) < 1, (void *)ctx->tmpl, 0,
                                          &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->object);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        step = dt * 4.0f;
        st = ((struct NpcObj *)ctx->object)->objState;
        for (j = 0; j < 2; j++) {
            if (ctx->recoilTime[j] < 1.0f) {
                ctx->recoilTime[j] += step;
                if (ctx->recoilTime[j] > 1.0f) {
                    ctx->recoilTime[j] = 1.0f;
                    ctx->recoilAmount[j] = 0.0f;
                } else if (ctx->recoilTime[j] < 0.2f) {
                    ctx->recoilAmount[j] = ctx->recoilTime[j] * 5.0f;
                } else {
                    ctx->recoilAmount[j] = 1.0f - (ctx->recoilTime[j] - 0.2f) * 1.25f;
                }
            }
        }
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
            dispatchEffectByActorType(ctx->object, dt);
            groundTransportBob(ctx, dt);
            updateGroundTransportTurretMatrices(ctx, dt);
            updateActorTargetSelection(ctx->object, ctx->tmpl->targetMode, ctx->tmpl->targetAltMode, dt);
            aimGroundTransportTurrets(ctx, dt);
            fireGroundTransportGunsWhenVisible(ctx, dt);
            break;
        case 2:
            updateGroundTransportTurretMatrices(ctx, dt);
            {
                f32 pos[3];
                f32 vel[3];
                NpcMat mat;

                switch (ctx->kind) {
                case 0:
                case 1:
                    n = (rand() & 1) + 2;
                    for (k = 0; k < n; k++) {
                        randomDirectionInCone(pos, vel, ctx->radius * 0.5f, 0x5A, 0, 0);
                        pos[0] += ctx->frame.m[0][0] + ctx->frame.m[1][0] * ctx->radius / 1.5f;
                        pos[1] += ctx->frame.m[0][1] + ctx->frame.m[1][1] * ctx->radius / 1.5f;
                        pos[2] += ctx->frame.m[0][2] + ctx->frame.m[1][2] * ctx->radius / 1.5f;
                        scaleVec3ByRandomRange(vel, 3.0f, 4.0f);
                        spawnDebris1Npc(pos, vel, 30.0f, 0.8f, 0.3f);
                        randomDirectionInCone(pos, vel, ctx->radius * 0.5f, 0x5A, 0, 0);
                        pos[0] += ctx->frame.m[0][0] - ctx->frame.m[1][0] * ctx->radius / 1.5f;
                        pos[1] += ctx->frame.m[0][1] - ctx->frame.m[1][1] * ctx->radius / 1.5f;
                        pos[2] += ctx->frame.m[0][2] - ctx->frame.m[1][2] * ctx->radius / 1.5f;
                        scaleVec3ByRandomRange(vel, 3.0f, 4.0f);
                        spawnDebris1Npc(pos, vel, 30.0f, 0.8f, 0.3f);
                    }
                    spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 1.0f, 0.7f, 1.2f, 0.5f);
                    zmemcpy(&mat, ctx, 0x30);
                    mat.m[3][0] = ctx->radius * 0.4f;
                    mat.m[3][1] = ctx->radius * 0.4f;
                    mat.m[3][2] = ctx->radius * 0.9f;
                    spawnShockwaveAtFrame(2, &mat, 0, ctx->radius, ctx->radius * 1.5f, 0.35f);
                    spawnStaticShadowNpc(ctx, gGroundTransportShadowParams[ctx->kind].halfWidth * ctx->scale * 4.0f,
                                           gGroundTransportShadowParams[ctx->kind].halfLength * ctx->scale * 1.5f, 0xC);
                    break;
                default:
                    n = (s16)((s16)rand() % 3) + 3;
                    for (k = 0; k < n; k++) {
                        randomDirectionInCone(pos, vel, ctx->radius * 0.5f, 0x5A, 0, 0);
                        pos[0] += ctx->frame.m[0][0];
                        pos[1] += ctx->frame.m[0][1];
                        pos[2] += ctx->frame.m[0][2];
                        scaleVec3ByRandomRange(vel, 3.0f, 4.0f);
                        spawnDebris1Npc(pos, vel, 30.0f, 0.8f, 0.3f);
                    }
                    spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 1.0f, 0.7f, 1.2f, 0.5f);
                    zmemcpy(&mat, ctx, 0x30);
                    mat.m[3][0] = ctx->radius * 0.8f;
                    mat.m[3][1] = ctx->radius * 0.4f;
                    mat.m[3][2] = ctx->radius * 0.8f;
                    spawnShockwaveAtFrame(2, &mat, 0, ctx->radius, ctx->radius * 1.5f, 0.35f);
                    spawnStaticShadowNpc(ctx, gGroundTransportShadowParams[ctx->kind].halfWidth * ctx->scale * 2.5f,
                                           gGroundTransportShadowParams[ctx->kind].halfLength * ctx->scale * 1.5f, 0xC);
                    break;
                }
            }
            spawnExplosionSprite(ctx, ctx->radius * 5.0f);
            switch (ctx->kind) {
            case 0:
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x21, 0x7D, 0x50);
                break;
            case 1:
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x21, 0x7D, 0x50);
                break;
            case 2:
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x22, 0x7D, 0x50);
                break;
            }
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0 || ctx->tmpl->destroyWhenOutOfRange == 0) {
            ctx->outOfRangeTicks = 0;
        } else if (++ctx->outOfRangeTicks >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->object);
        if (st->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&st->dat, ctx->mesh, *(f32 *)data);
        }
        return 1;
    case 4:
        {
            struct NpcDrawMsg *draw = data;

            st = ((struct NpcObj *)ctx->object)->objState;
            if (st->turretAudioActive != 0) {
                sndUpdateEmitter((void *)st, (void *)ctx, (void *)ctx->frame.m[3], 0x7F);
            }
            if (ctx->engineAudioActive != 0) {
                sndUpdateEmitter((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 0x7F);
            }
            if (submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)data, ctx->mesh, ctx->frame.m[0], ctx->radius) != 0 &&
                st->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&st->dat, (void *)ctx->mesh, data);
            }
            if (ctx->shadow != NULL) {
                updateCraftShadow(draw->nodes, draw->render, &ctx->frame.basis, ctx->shadow);
            }
        }
        return 1;
    case 5:
        {
            struct NpcHitMsg *hit = data;

            if (getNpcCurrentHealth(ctx->object) > 0) {
                spawnNpcHitImpactEffects(data);
                switch (ctx->kind) {
                case 0:
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.5f, 0, 0x2A, 0x78, 0x50);
                    break;
                case 1:
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.5f, 0, 0x2A, 0x78, 0x50);
                    break;
                case 2:
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.5f, 0, 0x2A, 0x78, 0x50);
                    break;
                }
                if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(ctx->object, hit->damage) <= 0) {
                    ctx->state = 2;
                    unregisterAndFreeNpcSlot(ctx->slot74, self);
                    unregisterAndFreeNpcSlot(ctx->slot76, self);
                    unregisterAndFreeNpcSlot(ctx->slot78, self);
                    if (ctx->slot7A != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot7A, self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct NpcTmpl *t = ctx->tmpl;

                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(ctx->object);
                    setObjectFlagBit4((void *)self);
                    {
                        struct NpcObjState *s = ((struct NpcObj *)ctx->object)->objState;

                        if (s->turretAudioActive == 1) {
                            s->turretAudioActive = 0;
                            sndRemoveEmitter((void *)s);
                        }
                    }
                    if (ctx->engineAudioActive == 1) {
                        ctx->engineAudioActive = 0;
                        sndRemoveEmitter((void *)ctx->audio);
                    }
                } else if (gCurrentLevel != 0x14 && hit->shooter != 0xFFFF && getObjectDetailLevel(ctx->object) == 0 &&
                           hit->shooter == getPlayerNpcSlot(0) && gGroundTransportNextHitSpeechTime < gMissionElapsedTime) {
                    gGroundTransportNextHitSpeechTime = gMissionElapsedTime + 20.0f;
                    playSpeechClip(0x217, 0x73, 0, 0);
                }
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 9:
        {
            struct NpcSetMsg *set = data;
            /* Read before the case dispatch: the target loads it at the switch head for case 8 only. */
            void *obj = ctx->object;

            switch (set->subKind) {
            case 1:
                setType1ActorParams(ctx->object, set->value.asFloat, set->arg2.waitBooleanIdx, set->arg2.waitBooleanValue,
                                    set->arg2.waitCountIdx, set->arg1.asInt);
                return 1;
            case 2: /* no-op cases: they give the target's case tree */
            case 3:
                break;
            case 8:
                if (getNpcCurrentHealth(obj) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slot76, self);
                    ctx->slot76 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slot78, self);
                    ctx->slot78 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                    if (ctx->slot7A != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot7A, self);
                        if (ctx->tmpl->wantsFourthSlot != 0) {
                            ctx->slot7A =
                                linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
                        }
                    }
                    setObjectDetailLevel(ctx->object, set->value.asInt);
                }
                return 1;
            }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, data);
        break;
    }
    return 1;
}

void resetGroundTransportSpeechTimer(void) {
    gGroundTransportNextHitSpeechTime = 0.0f;
}

void func_mission_overlay_800DFB84(void) {
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_ground_transport", fake_func_800DFB8C);
