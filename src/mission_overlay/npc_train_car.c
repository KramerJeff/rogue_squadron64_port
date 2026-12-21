// The train car NPC (level dat types 0x2F tr_engine, 0x30 tr_defense, 0x31 tr_container, 0x34 r_tr_engine,
// 0x35 r_tr_cargo): each car follows its path and bobs; the engine and the defense car aim up to three guns
// (aimTrainCarGuns, updateTrainCarTurretMatrices) that fire through the fireTrain* callbacks, and the engine keeps
// the list of cars behind it and tells the dead ones to fall. A destroyed car burns, explodes and falls to the
// ground. AttachActor is the car context, CraftTemplate its dat item, AttachState its object state.
// Entry point: npcTrainCarUpdate (the message handler).
#include "common.h"
#include <stdint.h>
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "level_objectives.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"

#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/npc_spawn_groups.h"
#include "main/math_vec_trig.h"
#include "main/terrain_sampling.h"
#include "main/npc_slots.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/mesh_objects.h"
#include "main/animation_phase_pools.h"
#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/dat_file_loading.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/speech_playback.h"
#include "main/craft_npc_spawning.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "common_variables.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "factor5_list.h"

typedef struct {
    f32 v[3];
} AttVec3;

/* obj->payload: the object state createAndInitObject allocates (0xE0 bytes). */
struct AttachState {
    f32 bobPhase;   /* 0x00 */
    f32 bobSpeed;   /* 0x04 */
    f32 turretTurnRate; /* 0x08: degrees per 1/30 s */
    f32 pathSpeed;      /* 0x0C: tmpl->pathSpeed */
    f32 recoilTime[3];   /* 0x10: 0 when the gun fires, back to 1 at 4 per second */
    f32 recoilAmount[3]; /* 0x1C: 0 -> 1 -> 0 over recoilTime */
    struct SndEmitter turretAudio; /* 0x28: turret motor audio node */
    struct SndEmitter engineAudio; /* 0x6C: engine audio node */
    u8 turretAudioActive; /* 0xB0 */
    u8 engineAudioActive; /* 0xB1 */
    u8 engineVolume; /* 0xB2: sndUpdateEmitter volume of engineAudio */
    u8 hatchOpen;       /* 0xB3: the engine hatch gate passed and its animation started */
    struct ActorGun guidedGun; /* 0xB4: gun 2 (initGunFireCycle) */
};

#include "npc_common.h"

/* A self-relative list in a dat item: `count` links start at (u8 *)&list + offset. */
struct DatRelList {
    s32 count;
    s32 offset;
};

/* A link to another dat item. */
struct DatLink {
    u32 word;
};

static inline u16 datLinkIndex(struct DatLink *link) {
    return (u16)link->word;
}

/* 0xC8 onwards of the engine (0x2F) and the defense car (0x30). The f32 arrays are read per difficulty, at
   [gMissionDifficulty + k] (index-first), so the entries of neighbouring parameters overlap. */
struct CraftGunData {
    s32 targetMode;                     /* 0xC8: to updateActorTargetSelection */
    s32 targetAltMode;                  /* 0xCC */
    f32 motionParams[5];                /* 0xD0: initActorTargeting, per difficulty */
    f32 gunBurstDuration;               /* 0xE4: to initActorGun */
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
    f32 aimParams[5];                   /* 0xF4: [0] aim weight, [1..4] visibility ranges, per difficulty */
    f32 guidedBurstDuration;            /* 0x108: to initGunFireCycle */
    f32 guidedBurstPause;
    f32 guidedShotsPerBurst;
    f32 guidedJitter;
    s32 unk118;
    union {
        struct {
            s32 objectiveBoolean;       /* 0x11C */
            s32 objectiveCount;         /* 0x120 */
            s32 objectiveCountMin;      /* 0x124 */
            s32 hatchGateBoolean;       /* 0x128: the hatch opens once this objective boolean is set */
            s32 hatchGateCount;         /* 0x12C: and this objective count */
            s32 hatchGateCountMin;      /* 0x130: reaches this */
            struct DatRelList next;     /* 0x134: the car behind */
        } engine;
        struct DatRelList next;         /* 0x11C (defense car): the car behind */
    } u11C;
};

/* The level dat item (types 0x2F-0x31, 0x34, 0x35 for the train cars). */
struct CraftTemplate {
    u16 type;                           /* 0x00 */
    u8 pad02[4];
    u16 npcSlot;                        /* 0x06: npc slot of the spawned item */
    u8 pad08[8];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1C];             /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                         /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70: on destruction */
    s32 destroyWhenOutOfRange;          /* 0x88 */
    s32 nameOffset;                     /* 0x8C */
    f32 pathSpeed;                      /* 0x90: initActorAsType1 speed */
    f32 pathOffsetDist;
    f32 pathOffsetAngle;
    f32 pathStartTime;
    f32 bobAmplitude;                   /* 0xA0 */
    s32 detailLevel;                    /* 0xA4 */
    s32 wantsFourthSlot;                /* 0xA8 */
    struct ObjectiveCallArgs objective2; /* 0xAC: when the hatch hit points run out */
    s32 hatchHitPoints;                 /* 0xC4: per difficulty, lowered by hit kind 0xC */
    union {
        struct CraftGunData gun;        /* 0x2F, 0x30 */
        struct {
            s32 objectiveBoolean;       /* 0xC8 */
            s32 objectiveCount;         /* 0xCC */
            s32 objectiveCountMin;      /* 0xD0 */
            struct DatRelList next;     /* 0xD4: the car behind */
        } rebel;                        /* 0x34 (rebel engine) */
        struct DatRelList next;         /* 0x31, 0x35: the car behind */
    } u;                                /* 0xC8 */
};

/* The train car NPC context (self->ctx). Rows 0..3 of the frame: position, forward, up, velocity. */
struct AttachActor {
    f32 pos[3];                         /* 0x00 */
    AttVec3 forward;                    /* 0x0C */
    AttVec3 up;                         /* 0x18 */
    f32 velocity[3];                    /* 0x24 */
    struct MeshInstance *mesh;  /* 0x30 */
    struct CraftTemplate *tmpl;   /* 0x34 */
    struct ActorObject *object; /* 0x38 */
    struct meshdef0_inner *yawNodes[3];    /* 0x3C: turret parts that yaw (gTrainCarTurretDefs yawNodeNames) */
    struct meshdef0_inner *pitchNodes[3];  /* 0x48: parts that pitch (and recoil when there is no barrel node) */
    struct meshdef0_inner *barrelNodes[3]; /* 0x54: barrels (recoil) */
    struct meshdef0 *yawNodeDefs[3];   /* 0x60 */
    struct meshdef0 *pitchNodeDefs[3]; /* 0x6C */
    struct meshdef0 *barrelNodeDefs[3]; /* 0x78 */
    f32 radius;                         /* 0x84 */
    f32 scale;                          /* 0x88 */
    f32 turretYaw[3];                   /* 0x8C */
    f32 turretPitch[3];                 /* 0x98 */
    struct CraftShadow *shadow;         /* 0xA4 */
    u16 slotA8;                         /* 0xA8: npc slot ids */
    u16 slotAA;
    u16 slotAC;
    u16 slotAE;
    s8 outOfRangeTicks;                 /* 0xB0 */
    u8 hatchDestroyed;                  /* 0xB1 */
    u8 kind;                            /* 0xB2: 0 engine, 1 defense, 2 container, 3 r_engine, 4 r_cargo */
    s8 explosionsLeft;                  /* 0xB3 */
    s16 state;                          /* 0xB4: 0 start, 1 alive, 2 burning, 3 wait, 4 falling */
    s16 guidedGunPoint;                 /* 0xB6: attach point index of gun 2, cycled */
    f32 fallSpeed;                      /* 0xB8: added to velocity[1] every frame while falling */
    f32 fallSpinAngle;                  /* 0xBC */
    f32 explosionTimer;                 /* 0xC0 */
    u8 fallSpinAxis;                    /* 0xC4 */
    u8 burnEffectsSpawned;              /* 0xC5 */
    u8 readyToFall;                     /* 0xC6 */
    u8 hatchAnimStep;                   /* 0xC7 */
    u16 hatchAnim;                      /* 0xC8: animated texture pool entry of the engine hatch */
    u16 carsBehind[16];                 /* 0xCA: npc slots of the cars behind the engine */
    u8 carAlive[16];                   /* 0xEA: 1 until the car is told to fall */
    s16 carCount;
    s8 carListDelay;                    /* 0xFC: frames until the car list is built */
    u8 carListBuilt;                    /* 0xFD */
};

struct AttachCueDef {
    f32 scale[3][3]; /* shot scale per gun (dispatchCueByCategory) */
    f32 val[3];
};

/* Message 0xA to the fired shot: kind 0 homes on targetSlot (GuidedSetMsg in guided_effect_npcs.c). */
struct AttachCueEvent {
    s16 kind;
    s16 targetSlot;
    f32 steerPeriod;
    f32 lifetime;
    f32 maxSpeed;
    f32 turnRate;
    u8 avoidTerrain;
    u8 pad15[0xB];
};

extern s32 gMissionDifficulty;
extern char strTrainAttachPointA[];
extern char strTrainAttachPointB[];
extern char strTrainAttachPointC[];


struct SndFVector;

struct TrainTurretDef {
    char *yawNodeNames[3];
    char *pitchNodeNames[3];
    char *barrelNodeNames[3];
    AttVec3 aimOffset[3];
    f32 angleOffset[3];
    f32 yawMax[3];
    f32 yawMin[3];
    f32 pitchMax[3];
    f32 pitchMin[3];
    f32 recoilDistance[3];
};

struct CraftShadowDef {
    f32 fadeHeight;
    f32 lightShift;
    f32 halfLength;
    f32 halfWidth;
    f32 forwardOffset;
    f32 alphaScale;
    u16 unk18;
    u16 shadowType;
};

f32 gTrainCarLodDistances[] = { 8.0f, 20.0f };
AttVec3 gTrainCarForwardAxis = { { 0.0f, 0.0f, 1.0f } };
struct CraftShadowDef gTrainCarShadowParams[5] = {
    { 7.0f, 1.0f, 8.2f, 2.5f, 0.0f, 0.85f, 0, 11 },
    { 7.0f, 1.0f, 8.2f, 2.5f, 0.0f, 0.85f, 0, 11 },
    { 7.0f, 1.0f, 8.2f, 2.5f, 0.0f, 0.85f, 0, 11 },
    { 7.0f, 1.0f, 8.2f, 2.5f, 0.0f, 0.85f, 0, 11 },
    { 7.0f, 1.0f, 8.2f, 2.5f, 0.0f, 0.85f, 0, 11 },
};
struct AttachCueDef gTrainCarGunParams[5] = {
    { { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }, { 10.0f, 10.0f, 5.0f } },
    { { { 1.5f, 1.5f, 1.5f }, { 1.5f, 1.5f, 1.5f }, { 1.0f, 1.0f, 1.0f } }, { 10.0f, 10.0f, 10.0f } },
};
struct TrainTurretDef gTrainCarTurretDefs[5] = {
    {
        { NULL, NULL, NULL },
        { "tp_trn", "tp_trn_2", NULL },
        { "br_trn", "br_trn_2", NULL },
        { { { 0.0f, 2.2f, -0.985f } }, { { 0.0f, 0.4f, 0.0f } }, { { 0.0f, 0.0f, 0.0f } } },
        { 0.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 0.0f },
        { 180.0f, 20.0f, 0.0f },
        { 0.0f, -10.0f, 0.0f },
        { 1.2f, 0.5f, 0.0f },
    },
    {
        { "tp_trn", "tp_trn_2", "tp_trn_3" },
        { "br_trn", "br_trn_2", "arm_trn" },
        { NULL, NULL, NULL },
        { { { 0.0f, 2.85f, -4.536f } }, { { 0.0f, 2.85f, 4.536f } }, { { 0.0f, 3.8f, 0.0f } } },
        { 0.0f, 180.0f, 180.0f },
        { 120.0f, 120.0f, 181.0f },
        { -120.0f, -120.0f, -181.0f },
        { 45.0f, 45.0f, 45.0f },
        { 0.0f, 0.0f, 0.0f },
        { 0.8f, -0.8f, 0.0f },
    },
};

f32 gRebelTrainLastHitSpeechTime;
f32 gImperialTrainLastHitSpeechTime;

s32 fireTrainEngineGunA(struct NpcContext *self, s32 point);
s32 fireTrainEngineGunB(struct NpcContext *self, s32 point);
s32 fireTrainEngineGuidedShot(struct NpcContext *self);
s32 fireTrainDefenseGuidedShot(struct NpcContext *self);
void fireTrainDefenseFrontGuns(struct NpcContext *self, s32 point);
void fireTrainDefenseRearGuns(struct NpcContext *self, s32 point);

void initTrainCarObject(struct NpcContext *self, struct AttachState *state) {
    struct AttachActor *actor = self->ctx;
    struct CraftTemplate *tmpl = actor->tmpl;
    s32 i;
    s32 j;
    s32 kind;

    actor->state = 0;
    for (j = 0; j < 3; j++) {
        actor->turretYaw[j] = 0;
        actor->turretPitch[j] = 0;
        state->recoilTime[j] = 1.0f;
        state->recoilAmount[j] = 0;
    }
    actor->guidedGunPoint = 0;
    state->hatchOpen = 0;
    state->pathSpeed = actor->tmpl->pathSpeed;
    actor->readyToFall = 0;
    actor->hatchDestroyed = 0;
    setNpcHealth(actor->object, &actor->tmpl->health, actor->tmpl);
    setObjectDetailLevel(actor->object, actor->tmpl->detailLevel);
    kind = actor->kind;
    switch (kind) {
    case 0:
        i = gMissionDifficulty;
        state->turretTurnRate = (i + actor->tmpl->u.gun.motionParams)[2];
        initActorTargeting(actor->object, (i + actor->tmpl->u.gun.motionParams)[0],
                              (i + actor->tmpl->u.gun.motionParams)[1], (i + actor->tmpl->u.gun.motionParams)[3],
                              (i + actor->tmpl->u.gun.motionParams)[4]);
        initActorGun(actor->object, tmpl->u.gun.gunBurstDuration, tmpl->u.gun.gunBurstPause, tmpl->u.gun.gunShotsPerBurst,
                                tmpl->u.gun.gunJitter, fireTrainEngineGunA, 0,
                                gTrainCarGunParams[actor->kind].val[0], 15.0f, 0);
        initActorGun(actor->object, tmpl->u.gun.gunBurstDuration, tmpl->u.gun.gunBurstPause, tmpl->u.gun.gunShotsPerBurst,
                                tmpl->u.gun.gunJitter, fireTrainEngineGunB, 1,
                                gTrainCarGunParams[actor->kind].val[1], 15.0f, 0);
        initGunFireCycle(&state->guidedGun, tmpl->u.gun.guidedBurstDuration, tmpl->u.gun.guidedBurstPause,
                                    tmpl->u.gun.guidedShotsPerBurst, tmpl->u.gun.guidedJitter, fireTrainEngineGuidedShot,
                                    gTrainCarGunParams[actor->kind].val[2], 50.0f, 0);
        actor->carListDelay = 3;
        actor->carListBuilt = 0;
        gImperialTrainLastHitSpeechTime = 0.0f;
        break;
    case 1:
        i = gMissionDifficulty;
        state->turretTurnRate = (i + actor->tmpl->u.gun.motionParams)[2];
        initActorTargeting(actor->object, (i + actor->tmpl->u.gun.motionParams)[0],
                              (i + actor->tmpl->u.gun.motionParams)[1], (i + actor->tmpl->u.gun.motionParams)[3],
                              (i + actor->tmpl->u.gun.motionParams)[4]);
        initActorGun(actor->object, tmpl->u.gun.gunBurstDuration, tmpl->u.gun.gunBurstPause, tmpl->u.gun.gunShotsPerBurst,
                                tmpl->u.gun.gunJitter, fireTrainDefenseFrontGuns, 0,
                                gTrainCarGunParams[actor->kind].val[0], 15.0f, 0);
        initActorGun(actor->object, tmpl->u.gun.gunBurstDuration, tmpl->u.gun.gunBurstPause, tmpl->u.gun.gunShotsPerBurst,
                                tmpl->u.gun.gunJitter, fireTrainDefenseRearGuns, kind,
                                gTrainCarGunParams[actor->kind].val[1], 15.0f, 0);
        initGunFireCycle(&state->guidedGun, tmpl->u.gun.guidedBurstDuration, tmpl->u.gun.guidedBurstPause,
                                    tmpl->u.gun.guidedShotsPerBurst, tmpl->u.gun.guidedJitter, fireTrainDefenseGuidedShot,
                                    gTrainCarGunParams[actor->kind].val[2], 50.0f, 0);
        break;
    case 3:
        actor->carListDelay = kind;
        actor->carListBuilt = 0;
        gRebelTrainLastHitSpeechTime = 0.0f;
        break;
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_train_car", strTrainAttachPointA);

s32 fireTrainEngineGunA(struct NpcContext *self, s32 point) {
    struct AttachActor *actor = self->ctx;
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    Mat4x3 buf;
    f32 progress;
    f32 weight;

    computeAttachPointTransform(actor->mesh, strTrainAttachPointA, point, buf[0], 0, 0);
    if (point != 3) {
        setActorGunBarrelDelay(actor->object, 0.033333335f, 0);
        if (point == 0) {
            state->recoilTime[0] = 0;
        }
    }
    weight = (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[0];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gTrainCarGunParams[actor->kind].val[0], weight);
    }
    if (checkGunLineOfFire(actor->object, buf[0], 0, &progress) == 1) {
        triggerCueWithSlotEffect(actor->object, 2, buf[0], gTrainCarGunParams[actor->kind].scale[0], 0,
                                 gTrainCarGunParams[actor->kind].val[0], progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 15.0f, 0.31f, 0, 0x1D, 0x6E, 0x28);
    }
    return 0;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_train_car", strTrainAttachPointB);

s32 fireTrainEngineGunB(struct NpcContext *self, s32 point) {
    struct AttachActor *actor = self->ctx;
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    Mat4x3 buf;
    f32 progress;
    f32 weight;

    computeAttachPointTransform(actor->mesh, strTrainAttachPointB, point, buf[0], 0, 0);
    if (point == 0) {
        setActorGunBarrelDelay(actor->object, 0.033333335f, 1);
        state->recoilTime[1] = 0;
    }
    weight = (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[0];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gTrainCarGunParams[actor->kind].val[1], weight);
    }
    if (checkGunLineOfFire(actor->object, buf[0], 1, &progress) == 1) {
        triggerCueWithSlotEffect(actor->object, 2, buf[0], gTrainCarGunParams[actor->kind].scale[1], 0,
                                 gTrainCarGunParams[actor->kind].val[1], progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 15.0f, 0.3f, 0, 0xD, 0x6E, 0x28);
    }
    return 0;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_train_car", strTrainAttachPointC);

s32 fireTrainEngineGuidedShot(struct NpcContext *self) {
    struct AttachActor *actor = self->ctx;
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    Mat4x3 buf;
    struct AttachCueEvent event;
    f32 progress;
    s32 hit;
    u16 slot;

    computeAttachPointTransform(actor->mesh, strTrainAttachPointC, actor->guidedGunPoint, buf[0], 0, 0);
    actor->guidedGunPoint = (actor->guidedGunPoint + 1) % 5;
    hit = checkGunLineOfFire(actor->object, buf[0], (s32)(uintptr_t)&state->guidedGun, &progress);
    if (hit == 1) {
        event.kind = 0;
        event.targetSlot = getActorTargetSlot(actor->object);
        event.steerPeriod = 0.033333335f;
        event.lifetime = 5.0f;
        event.maxSpeed = 6.0f;
        event.turnRate = 10.0f;
        event.avoidTerrain = hit;
        slot = triggerCueWithSlotEffect(actor->object, 0xB, buf[0], NULL, 0, gTrainCarGunParams[actor->kind].val[2],
                                        progress);
        if (slot != 0xFFFF) {
            slotDispatcherIter(slot, 0xA, &event);
        }
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 15.0f, 0.3f, 0, 0x30, 0x6E, 0x28);
    }
    return 0;
}

s32 fireTrainDefenseTwinGuns(struct NpcContext *self, s32 point UNUSED, s32 mode) {
    struct AttachActor *actor = self->ctx;
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    Mat4x3 buf0;
    Mat4x3 buf1;
    Mat4x3 extra;
    AttVec3 saved;
    f32 progress0;
    f32 progress1 UB_INIT(0);
    f32 weight;
    u8 ok;

    computeAttachPointTransform(actor->mesh, (mode == 0) ? strTrainAttachPointA : strTrainAttachPointB, 0, buf0[0],
                           extra, 0);
    computeAttachPointTransform(actor->mesh, (mode == 0) ? strTrainAttachPointA : strTrainAttachPointB, 1, buf1[0],
                           extra, 1);
    weight = (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[0];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf0, gTrainCarGunParams[actor->kind].val[mode], weight);
        resolveNpcAttachmentPos(actor->object, buf1, gTrainCarGunParams[actor->kind].val[mode], weight);
    }
    if (mode == 0) {
        ok = checkGunLineOfFire(actor->object, buf0[0], 0, &progress0) == 1 &&
             checkGunLineOfFire(actor->object, buf1[0], 0, &progress1) == 1;
    } else {
        saved = actor->forward;
        actor->forward.v[0] = -actor->forward.v[0];
        actor->forward.v[1] = -actor->forward.v[1];
        actor->forward.v[2] = -actor->forward.v[2];
        ok = checkGunLineOfFire(actor->object, buf0[0], 1, &progress0) == 1 &&
             checkGunLineOfFire(actor->object, buf1[0], 1, &progress1) == 1;
        actor->forward = saved;
    }
    if (ok == 1) {
        state->recoilTime[mode] = 0;
        triggerCueWithSlotEffect(actor->object, 2, buf0[0], gTrainCarGunParams[actor->kind].scale[mode], 0,
                                 gTrainCarGunParams[actor->kind].val[mode], progress0);
        triggerCueWithSlotEffect(actor->object, 2, buf1[0], gTrainCarGunParams[actor->kind].scale[mode], 0,
                                 gTrainCarGunParams[actor->kind].val[mode], progress1);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 15.0f, 0.3f, 0, 0xD, 0x6E, 0x28);
    }
    return 0;
}

s32 fireTrainDefenseGuidedShot(struct NpcContext *self) {
    struct AttachActor *actor = self->ctx;
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    Mat4x3 buf;
    AttVec3 saved;
    f32 progress;
    f32 weight;
    u8 hit;

    saved = actor->forward;
    actor->forward.v[0] = -actor->forward.v[0];
    actor->forward.v[1] = -actor->forward.v[1];
    actor->forward.v[2] = -actor->forward.v[2];
    computeAttachPointTransform(actor->mesh, strTrainAttachPointC, actor->guidedGunPoint, buf[0], 0, 0);
    weight = (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[0];
    if (weight != 0.0f) {
        resolveNpcAttachmentPos(actor->object, buf, gTrainCarGunParams[actor->kind].val[2], weight);
    }
    hit = checkGunLineOfFire(actor->object, buf[0], (s32)(uintptr_t)&state->guidedGun, &progress);
    actor->forward = saved;
    actor->guidedGunPoint ^= 1;
    if (hit == 1) {
        triggerCueWithSlotEffect(actor->object, 0xB, buf[0], NULL, 0, gTrainCarGunParams[actor->kind].val[2],
                                 progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 15.0f, 0.3f, 0, 0x30, 0x6E, 0x28);
    }
    return 0;
}

typedef struct {
    f32 m[4][3];
} AttMat;


void fireTrainCarGunsWhenVisible(struct AttachActor *actor, f32 dt) {
    struct AttachState *state;
    s32 i;
    s32 kind;
    s32 animStep;
    u8 vis;
    AttMat saved;
    AttMat mtx;
    AttVec3 savedFwd;
    struct CraftTemplate *tmpl;

    kind = actor->kind;
    if (kind < 5) {
        if (kind >= 2) {
            return;
        }
    }
    {
        state = ((struct AttachState *)actor->object->payload);
        for (i = 0; (actor->kind == 0) ? i < 2 : i < 3; i++) {

            if (isPendingChildNpcActive(actor->object) != 1) {
                continue;
            }
            vis = 0;
            /* The actor's first 0x30 bytes are its frame (pos, forward, up, velocity rows), copied as one block.
               Kept as a cast: C89 has no anonymous union to give AttachActor a matrix view of those rows. */
            saved = *(AttMat *)actor;
            buildRotationMatrixX(mtx.m, actor->turretPitch[i]);
            rotateMat34Y(mtx.m, actor->turretYaw[i]);
            transformVec3ByMat34(mtx.m, saved.m[1], actor->forward.v);
            transformVec3ByMat34(mtx.m, saved.m[2], actor->up.v);
            switch (actor->kind) {
            case 0:
                if (i == 0) {
                    vis = validateActorTargetLOS(actor->object);
                } else if (i == 1) {
                    vis = evaluateTargetTrackingVisibility(actor->object,
                                                           (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[4],
                                                           (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[3]);
                }
                break;
            case 1:
                if (i == 0) {
                    vis = validateActorTargetLOS(actor->object);
                } else {
                    savedFwd = actor->forward;
                    actor->forward.v[0] = -actor->forward.v[0];
                    actor->forward.v[1] = -actor->forward.v[1];
                    actor->forward.v[2] = -actor->forward.v[2];
                    vis = evaluateTargetTrackingVisibility(actor->object,
                                                           (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[4],
                                                           (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[3]);
                    actor->forward = savedFwd;
                }
                break;
            default:
                continue;
            }
            if (vis == 1) {
                switch (i) {
                case 0:
                    tickActorGun(actor->object, dt, 0, 0);
                    break;
                case 1:
                    tickActorGun(actor->object, dt, 0, 1);
                    break;
                case 2:
                    tickGunFireCycle(actor->object, &state->guidedGun, dt, 0.0f);
                    break;
                }
            }
            *(AttMat *)actor = saved;
        }
        if (actor->kind == 0) {
            tmpl = actor->tmpl;
            if (tmpl->u.gun.u11C.engine.hatchGateBoolean != 0 && gObjectiveBooleans[tmpl->u.gun.u11C.engine.hatchGateBoolean - 1] == 0) {
                return;
            }
            if (tmpl->u.gun.u11C.engine.hatchGateCount != 0 &&
                gObjectiveCounts[tmpl->u.gun.u11C.engine.hatchGateCount - 1] < tmpl->u.gun.u11C.engine.hatchGateCountMin) {
                return;
            }
            if (state->hatchOpen == 0) {
                state->hatchOpen = 1;
                initActorTargeting(actor->object, 180.0f,
                                      (gMissionDifficulty + actor->tmpl->u.gun.motionParams)[1],
                                      (gMissionDifficulty + actor->tmpl->u.gun.motionParams)[3],
                                      (gMissionDifficulty + actor->tmpl->u.gun.motionParams)[4]);
                setPoolEntryPhaseAndMarkActive(actor->hatchAnim, 5000.0f, 0);
                actor->hatchAnimStep = 0;
            }
            animStep = actor->hatchAnimStep;
            if (animStep == 3) {
                setPoolEntryPhase(actor->hatchAnim, 0.0f);
                actor->hatchAnimStep++;
            } else if (animStep != 4) {
                actor->hatchAnimStep = animStep + 1;
            }
            tickGunFireCycle(actor->object, &state->guidedGun, dt, 0.0f);
        }
    }
}


static inline f32 craftSignedYaw(AttVec3 *v) {
    AttVec3 cross;
    AttVec3 ref;
    AttVec3 cur;
    f32 angle;

    angle = acosfApprox(vec3Dot(gTrainCarForwardAxis.v, v->v) /
                                 (vec3Length(gTrainCarForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    ref = gTrainCarForwardAxis;
    ref.v[1] = 0.0f;
    cur = *v;
    cur.v[1] = 0.0f;
    vec3Cross(cross.v, ref.v, cur.v);
    if (0.0f <= cross.v[1]) {
        return angle;
    }
    return -angle;
}

static inline f32 craftSignedPitch(AttVec3 *v) {
    f32 angle;

    angle = acosfApprox(vec3Dot(gTrainCarForwardAxis.v, v->v) /
                                 (vec3Length(gTrainCarForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    if (v->v[1] <= 0.0f) {
        return angle;
    }
    return -angle;
}

void aimTrainEngineGuns(struct AttachActor *actor, f32 dt) {
    AttMat m;
    AttMat inv;
    AttVec3 dir;
    AttVec3 local;
    u8 meshBuf[0x30];
    AttVec3 axis;
    f32 quat[4];
    AttMat m2;
    AttVec3 flat;
    f32 quat2[4];
    struct AttachState *state;
    u8 active;
    u8 startMotorSound;
    s32 i;
    f32 angle;
    f32 result;
    f32 limit;

    state = ((struct AttachState *)actor->object->payload);
    for (i = 0; (actor->kind == 0) ? i < 2 : i < 3; i++) {
        buildMat34FromFrame(m.m, (f32 (*)[3])actor, 1.0f);
        mat3x3InverseInto(inv.m, m.m);
        active = isPendingChildNpcActive(actor->object);
        if (active == 1 && computeActorAnchorDeltaAfterLOS(actor->object) == 1) {
            transformVec3ByMat34(inv.m, getObjectMeshTransformOrLocal(actor->object, meshBuf), local.v);
            local.v[0] = 0.0f;
            local.v[1] += gTrainCarTurretDefs[actor->kind].aimOffset[i].v[1] * actor->scale;
            local.v[2] += gTrainCarTurretDefs[actor->kind].aimOffset[i].v[2] * actor->scale;
            vec3NormalizeInto(dir.v, local.v);
            buildRotationMatrixX(m.m, actor->turretPitch[i]);
            rotateMat34Y(m.m, actor->turretYaw[i]);
            transformVec3ByMat34(m.m, gTrainCarForwardAxis.v, local.v);
            angle = acosfApprox(vec3Dot(local.v, dir.v)) * 57.29578f;
            if (angle > 0.001f) {
                startMotorSound = 0;
                if (angle > 10.0f) {
                    startMotorSound = 1;
                }
                limit = state->turretTurnRate * (dt * 30.0f);
                if (limit < angle) {
                    angle = limit;
                }
                vec3Cross(axis.v, local.v, dir.v);
                normalize_vector(axis.v);
                quatFromAxisAngle(quat, axis.v, angle);
                rotateVec3ByQuat(quat, local.v, dir.v);
                actor->turretYaw[i] = 0.0f;
                result = craftSignedPitch(&dir);
                actor->turretPitch[i] = result;
                if (gTrainCarTurretDefs[actor->kind].pitchMax[i] < result) {
                    actor->turretPitch[i] = gTrainCarTurretDefs[actor->kind].pitchMax[i];
                    startMotorSound = 0;
                } else if (result < gTrainCarTurretDefs[actor->kind].pitchMin[i]) {
                    actor->turretPitch[i] = gTrainCarTurretDefs[actor->kind].pitchMin[i];
                    startMotorSound = 0;
                }
                if (startMotorSound) {
                    struct AttachState *st = ((struct AttachState *)actor->object->payload);
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        sndAddEmitterEx(&st->turretAudio, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 8.0f, 0.1f, 7, 0x27, 1, 0x6E, 0x28);
                    }
                }
            } else {
                struct AttachState *st = ((struct AttachState *)actor->object->payload);
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter(&st->turretAudio);
                }
            }
        } else {
            buildRotationMatrixX(m2.m, actor->turretPitch[i]);
            rotateMat34Y(m2.m, actor->turretYaw[i]);
            transformVec3ByMat34(m2.m, gTrainCarForwardAxis.v, quat);
            angle = acosfApprox(vec3Dot(gTrainCarForwardAxis.v, quat)) * 57.29578f;
            if (angle > 0.001f) {
                if (angle > 10.0f) {
                    struct AttachState *st = ((struct AttachState *)actor->object->payload);
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        sndAddEmitterEx(&st->turretAudio, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 8.0f, 0.1f, 7, 0x27, 1, 0x6E, 0x28);
                    }
                }
                limit = state->turretTurnRate * (dt * 30.0f);
                if (limit < angle) {
                    angle = limit;
                }
                vec3Cross(flat.v, quat, gTrainCarForwardAxis.v);
                normalize_vector(flat.v);
                quatFromAxisAngle(quat2, flat.v, angle);
                rotateVec3ByQuat(quat2, quat, axis.v);
                flat.v[1] = 0.0f;
                flat.v[0] = axis.v[0];
                flat.v[2] = axis.v[2];
                angle = craftSignedYaw(&flat);
                buildRotationMatrixY(m2.m, -angle);
                transformVec3ByMat34(m2.m, axis.v, flat.v);
                flat.v[0] = 0.0f;
                actor->turretYaw[i] = angle;
                actor->turretPitch[i] = craftSignedPitch(&flat);
            } else {
                struct AttachState *st = ((struct AttachState *)actor->object->payload);
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter(&st->turretAudio);
                }
            }
        }
    }
}

void aimTrainCarGuns(struct AttachActor *actor, f32 dt) {
    AttMat m;
    AttMat inv;
    AttVec3 dir;
    AttVec3 local;
    u8 meshBuf[0x30];
    struct AttachState *state;
    s32 kind;
    s32 i;
    s16 ok;
    u8 startMotorSound;
    f32 angle;
    f32 result;
    f32 limit;

    kind = actor->kind;
    state = ((struct AttachState *)actor->object->payload);
    if (kind < 5) {
        if (kind >= 2) {
            return;
        }
    }
    if (kind == 0) {
        aimTrainEngineGuns(actor, dt);
        return;
    }
    for (i = 0; i < 3; i++) {
        buildMat34FromFrame(m.m, (f32 (*)[3])actor, 1.0f);
        mat3x3InverseInto(inv.m, m.m);
        if (actor->kind != 1) {
            return;
        }
        switch (i) {
        case 0:
            ok = isPendingChildNpcActive(actor->object) == 1 && computeActorAnchorDeltaAfterLOS(actor->object) == 1;
            break;
        case 1:
        case 2:
            ok = 0;
            dir = actor->forward;
            actor->forward.v[0] = -actor->forward.v[0];
            actor->forward.v[1] = -actor->forward.v[1];
            actor->forward.v[2] = -actor->forward.v[2];
            if (isPendingChildNpcActive(actor->object) == 1) {
                ok = (u8)evaluateTargetTrackingVisibility(actor->object,
                                                          (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[2],
                                                          (gMissionDifficulty + actor->tmpl->u.gun.aimParams)[1]) == 1;
            }
            actor->forward = dir;
            break;
        default:
            continue;
        }
        if (ok == 1) {
            AttVec3 axis;
            f32 quat[4];

            transformVec3ByMat34(inv.m, getObjectMeshTransformOrLocal(actor->object, meshBuf), local.v);
            local.v[0] += gTrainCarTurretDefs[actor->kind].aimOffset[i].v[0] * actor->scale;
            local.v[1] += gTrainCarTurretDefs[actor->kind].aimOffset[i].v[1] * actor->scale;
            local.v[2] += gTrainCarTurretDefs[actor->kind].aimOffset[i].v[2] * actor->scale;
            vec3NormalizeInto(dir.v, local.v);
            buildRotationMatrixX(m.m, actor->turretPitch[i] + gTrainCarTurretDefs[actor->kind].angleOffset[i]);
            rotateMat34Y(m.m, actor->turretYaw[i]);
            transformVec3ByMat34(m.m, gTrainCarForwardAxis.v, local.v);
            angle = acosfApprox(vec3Dot(local.v, dir.v)) * 57.29578f;
            if (angle > 0.001f) {
                startMotorSound = 0;
                if (angle > 10.0f) {
                    startMotorSound = 1;
                }
                limit = state->turretTurnRate * (dt * 30.0f);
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
                angle = craftSignedYaw(&axis);
                buildRotationMatrixY(m.m, -angle + gTrainCarTurretDefs[actor->kind].angleOffset[i]);
                transformVec3ByMat34(m.m, dir.v, axis.v);
                axis.v[0] = 0.0f;
                actor->turretYaw[i] = angle + gTrainCarTurretDefs[actor->kind].angleOffset[i];
                result = craftSignedPitch(&axis);
                actor->turretPitch[i] = result + gTrainCarTurretDefs[actor->kind].angleOffset[i];
                if (gTrainCarTurretDefs[actor->kind].angleOffset[i] == 0.0f) {
                    if (actor->turretYaw[i] > gTrainCarTurretDefs[actor->kind].yawMax[i]) {
                        actor->turretYaw[i] = gTrainCarTurretDefs[actor->kind].yawMax[i];
                        startMotorSound = 0;
                    } else if (actor->turretYaw[i] < gTrainCarTurretDefs[actor->kind].yawMin[i]) {
                        actor->turretYaw[i] = gTrainCarTurretDefs[actor->kind].yawMin[i];
                        startMotorSound = 0;
                    }
                    if (gTrainCarTurretDefs[actor->kind].pitchMax[i] < actor->turretPitch[i]) {
                        actor->turretPitch[i] = gTrainCarTurretDefs[actor->kind].pitchMax[i];
                        startMotorSound = 0;
                    } else if (actor->turretPitch[i] < gTrainCarTurretDefs[actor->kind].pitchMin[i]) {
                        actor->turretPitch[i] = gTrainCarTurretDefs[actor->kind].pitchMin[i];
                        startMotorSound = 0;
                    }
                } else {
                    if (actor->turretYaw[i] > 180.0f) {
                        if (gTrainCarTurretDefs[actor->kind].yawMax[i] < 360.0f - actor->turretYaw[i]) {
                            actor->turretYaw[i] = 360.0f - gTrainCarTurretDefs[actor->kind].yawMax[i];
                            startMotorSound = 0;
                        }
                    } else if (gTrainCarTurretDefs[actor->kind].yawMax[i] < actor->turretYaw[i]) {
                        actor->turretYaw[i] = gTrainCarTurretDefs[actor->kind].yawMax[i];
                        startMotorSound = 0;
                    }
                    if (actor->turretPitch[i] > 180.0f) {
                        if (gTrainCarTurretDefs[actor->kind].pitchMax[i] < 360.0f - actor->turretPitch[i]) {
                            actor->turretPitch[i] = 360.0f - gTrainCarTurretDefs[actor->kind].pitchMax[i];
                            startMotorSound = 0;
                        }
                    } else if (-actor->turretPitch[i] < gTrainCarTurretDefs[actor->kind].pitchMin[i]) {
                        actor->turretPitch[i] = -gTrainCarTurretDefs[actor->kind].pitchMin[i];
                        startMotorSound = 0;
                    }
                }
                if (startMotorSound) {
                    struct AttachState *st = ((struct AttachState *)actor->object->payload);
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        sndAddEmitterEx(&st->turretAudio, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 8.0f, 0.1f, 7, 0x27, 1, 0x6E, 0x28);
                    }
                }
            } else {
                struct AttachState *st = ((struct AttachState *)actor->object->payload);
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter(&st->turretAudio);
                }
            }
        } else {
            AttMat m2;
            AttVec3 rotated;
            AttVec3 tvec;
            AttVec3 flat;
            f32 quat2[4];

            buildRotationMatrixX(m2.m, actor->turretPitch[i]);
            rotateMat34Y(m2.m, actor->turretYaw[i]);
            transformVec3ByMat34(m2.m, gTrainCarForwardAxis.v, tvec.v);
            angle = acosfApprox(vec3Dot(gTrainCarForwardAxis.v, tvec.v)) * 57.29578f;
            if (angle > 0.001f) {
                if (angle > 10.0f) {
                    struct AttachState *st = ((struct AttachState *)actor->object->payload);
                    if (st->turretAudioActive == 0) {
                        st->turretAudioActive = 1;
                        sndAddEmitterEx(&st->turretAudio, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 8.0f, 0.1f, 7, 0x27, 1, 0x6E, 0x28);
                    }
                }
                limit = state->turretTurnRate * (dt * 30.0f);
                if (limit < angle) {
                    angle = limit;
                }
                vec3Cross(flat.v, tvec.v, gTrainCarForwardAxis.v);
                normalize_vector(flat.v);
                quatFromAxisAngle(quat2, flat.v, angle);
                rotateVec3ByQuat(quat2, tvec.v, rotated.v);
                flat.v[1] = 0.0f;
                flat.v[0] = rotated.v[0];
                flat.v[2] = rotated.v[2];
                angle = craftSignedYaw(&flat);
                buildRotationMatrixY(m2.m, -angle);
                transformVec3ByMat34(m2.m, rotated.v, flat.v);
                flat.v[0] = 0.0f;
                actor->turretYaw[i] = angle;
                actor->turretPitch[i] = craftSignedPitch(&flat);
            } else {
                struct AttachState *st = ((struct AttachState *)actor->object->payload);
                if (st->turretAudioActive == 1) {
                    st->turretAudioActive = 0;
                    sndRemoveEmitter(&st->turretAudio);
                }
            }
        }
    }
}

static inline struct CraftTemplate *trainCarTemplate(struct dat_file_header *dat, u32 idx) {
    return (struct CraftTemplate *)RS64_DAT_ITEM(dat->type0_ptrs, idx);
}

/* The first link of a dat item's self-relative list. */
#define DAT_REL_LINKS(list) ((struct DatLink *)((u8 *)&(list) + (list).offset))

void tickTrainCarStateMachine(struct AttachActor *car) {
    struct CraftTemplate *e;
    struct DatLink *link;
    s32 i;
    s32 more;

    if (car->carListBuilt != 0) {
        return;
    }
    if (--car->carListDelay > 0) {
        return;
    }
    car->carListBuilt = 1;
    if (car->kind == 0) {
        e = car->tmpl;
        if (e->u.gun.u11C.engine.next.count == 0) {
            car->carCount = 0;
            return;
        }
        link = DAT_REL_LINKS(e->u.gun.u11C.engine.next);
    } else {
        e = car->tmpl;
        if (e->u.rebel.next.count == 0) {
            car->carCount = 0;
            return;
        }
        link = DAT_REL_LINKS(e->u.rebel.next);
    }
    i = 0;
    more = 1;
    for (; i < 16; i++) {
        if (more == 0) {
            break;
        }
        e = trainCarTemplate(gLevelDat.file, datLinkIndex(link));
        car->carsBehind[i] = e->npcSlot;
        car->carAlive[i] = 1;
        switch (e->type) {
        case 0x2F:
            more = e->u.gun.u11C.engine.next.count;
            link = DAT_REL_LINKS(e->u.gun.u11C.engine.next);
            break;
        case 0x30:
            more = e->u.gun.u11C.next.count;
            link = DAT_REL_LINKS(e->u.gun.u11C.next);
            break;
        case 0x34:
            more = e->u.rebel.next.count;
            link = DAT_REL_LINKS(e->u.rebel.next);
            break;
        case 0x31:
        case 0x35:
            more = e->u.next.count;
            link = DAT_REL_LINKS(e->u.next);
            break;
        }
    }
    car->carCount = i;
}

/* A turret part's local matrix, built from its mesh node's pivot/scale/rotation flags (as in 56F50). */
static inline void turretNodeBegin(Mat4x3 m, struct meshdef0 *node) {
    setMat34Identity(m);
    if (node->flags & 1) {
        translateMat34(m, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
    }
    if (node->flags & 2) {
        applyScaleToMat3x4(m, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
    }
    if (node->flags & 4) {
        rotateMat34ByQuat(m, node->somequat0);
    }
}

static inline void turretNodeEnd(Mat4x3 m, struct meshdef0 *node) {
    if ((node->flags & 9) == 9) {
        translateMat34(m, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(m, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(m, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

/* dt is unused, but npcTrainCarUpdate passes it (mfc1 a1). */
void updateTrainCarTurretMatrices(struct AttachActor *actor, f32 dt UNUSED) {
    struct AttachState *state = ((struct AttachState *)actor->object->payload);
    f32 (*m)[3];
    struct meshdef0 *node;
    s32 i;

    if (getNpcCurrentHealth(actor->object) > 0) {
        for (i = 0; i < 3; i++) {
            if (actor->yawNodes[i] != NULL) {
                m = actor->yawNodes[i]->mtx;
                node = actor->yawNodeDefs[i];
                turretNodeBegin(m, node);
                rotateMat34Y(m, actor->turretYaw[i]);
                turretNodeEnd(m, node);
            }
            if (actor->pitchNodes[i] != NULL) {
                m = actor->pitchNodes[i]->mtx;
                node = actor->pitchNodeDefs[i];
                turretNodeBegin(m, node);
                if (actor->barrelNodes[i] == NULL) {
                    translateMat34(m, 0.0f, 0.0f,
                                  -state->recoilAmount[i] * gTrainCarTurretDefs[actor->kind].recoilDistance[i]);
                }
                rotateMat34X(m, actor->turretPitch[i]);
                turretNodeEnd(m, node);
            }
            if (actor->barrelNodes[i] != NULL) {
                m = actor->barrelNodes[i]->mtx;
                node = actor->barrelNodeDefs[i];
                turretNodeBegin(m, node);
                translateMat34(m, 0.0f, 0.0f, -state->recoilAmount[i] * gTrainCarTurretDefs[actor->kind].recoilDistance[i]);
                turretNodeEnd(m, node);
            }
        }
    }
    buildMat34FromFrame(actor->mesh->meshdef0[0].mtx, (f32 (*)[3])actor, actor->scale);
}



extern u8 D_main_bss_80138058[];

#include "fp_asm_helpers.h"

s32 tickTrainCarFall(struct AttachActor *frame, f32 dt) {
    AttVec3 target = { { 0.0f, 1.0f, 0.0f } };
    f32 axisQuat[4];
    AttVec3 axis;
    f32 cardQuat[4];
    f32 rot[4];
    f32 angle;

    angle = acosfApprox(vec3Dot(target.v, frame->forward.v));
    angle *= 57.29578f;
    if (fabsfAsm(angle) > 1.0f) {
        vec3Cross(axis.v, frame->forward.v, target.v);
        if (vec3Length(axis.v) > 0.00001f) {
            if (angle < 0.0f) {
                quatFromAxisAngle(axisQuat, axis.v, (angle < -5.0f) ? -5.0f : angle);
            } else if (angle > 0.0f) {
                quatFromAxisAngle(axisQuat, axis.v, (angle > 5.0f) ? 5.0f : angle);
            }
            quatFromCardinalAxis(cardQuat, frame->fallSpinAxis, frame->fallSpinAngle);
            frame->fallSpinAngle += dt * 10.0f;
            quatMultiply(cardQuat, axisQuat, rot);
            rotateVec3ByQuat(rot, frame->forward.v, axis.v);
            frame->forward = axis;
            rotateVec3ByQuat(rot, frame->up.v, axis.v);
            frame->up = axis;
            orthonormalizeFrame((f32 (*)[3])frame);
        }
    }
    frame->fallSpeed += dt * 0.6f;
    frame->velocity[1] += frame->fallSpeed;
    frame->pos[0] += frame->velocity[0] * dt;
    frame->pos[1] += frame->velocity[1] * dt;
    frame->pos[2] += frame->velocity[2] * dt;
    angle = sampleTerrainHeightAtWorldXz(frame->pos[0], frame->pos[2], D_main_bss_80138058, 0);
    if (angle <= frame->pos[1]) {
        frame->pos[1] = angle;
        return 1;
    }
    return 0;
}


/* Swaps a destroyed car's mesh for its wreck. An inline defined here: its strings sit before
   spawnTrainCarBurnEffects's literals in .rodata. */
static inline void trainCarSwapToWreckMesh(struct AttachActor *ctx) {
    releaseMeshInstance(ctx->mesh);
    if (ctx->kind == 3 || ctx->kind == 4) {
        ctx->mesh = instantiateHobObjectByName("r_tr_dst");
    } else {
        ctx->mesh = instantiateHobObjectByName("tr_destro");
    }
    getNpcContextByIndex(ctx->object->npcSlot)->mesh = (u32)ctx->mesh;
    buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, (f32 (*)[3])ctx, ctx->scale);
}

/* A particle emitter template: the layout of NpcCtxInit in npc_spawn_groups.c (initEmitterTemplate). */
struct TrainBurstTemplate {
    f32 cullRadius;
    f32 pos[3];
    f32 velX;
    f32 velY;
    f32 velZ;
    u8 pad1C[0x38 - 0x1C];
    f32 posJitter;
    s16 spreadAngleFwd;
    s16 spreadAngleSide;
    f32 spawnRate;
    u8 pad44[0x48 - 0x44];
    f32 spawnRateDecay;
    u8 pad4C[0x54 - 0x4C];
    f32 drag;
    f32 unk58;
    u8 pad5C[0x64 - 0x5C];
    s32 spriteFrames;
    s32 paletteFrames;
    u8 spriteFrameCount;
    u8 paletteFrameCount;
    u8 pad6E[2];
    s16 scaleStart;
    s16 scaleEnd;
    u8 pad74[4];
    s32 unk78;
    u16 flags;
    u8 pad7E[2];
};


void spawnTrainCarBurnEffects(struct AttachActor *car) {
    struct TrainBurstTemplate tmpl;
    f32 offset[3];
    u16 idx;
    f32 zero = 0.0f;

    initEmitterTemplate((struct NpcCtxInit *)&tmpl, (u8 *)car, 0);
    tmpl.spriteFrameCount = 2;
    tmpl.paletteFrameCount = 0x10;
    tmpl.scaleStart = 0x80;
    tmpl.scaleEnd = 0x400;
    tmpl.spriteFrames = (s32)gParticleSprites + 0x18;
    tmpl.velY = -3.0f;
    tmpl.spreadAngleFwd = 0;
    tmpl.spreadAngleSide = 0;
    tmpl.paletteFrames = (s32)gParticlePalette;
    tmpl.unk58 = 1.0f;
    tmpl.flags |= 2;
    tmpl.velZ = zero;
    tmpl.velX = zero;
    tmpl.spawnRate = 4.0f;
    tmpl.posJitter = 0.1f;
    tmpl.drag = 0.8f;
    tmpl.spawnRateDecay = 1.0f;
    tmpl.unk78 |= 0x09000000;
    idx = spawnParticleEmitter(&tmpl);
    offset[0] = zero;
    offset[2] = zero;
    offset[1] = -0.1f;
    attachEmitterToNpc(idx, car->object->npcSlot, (struct UnkTargetVec3Words *)offset, 0.3f);
    idx = spawnParticleEmitter(&tmpl);
    offset[0] = zero;
    offset[1] = -0.1f;
    offset[2] = -0.6f;
    attachEmitterToNpc(idx, car->object->npcSlot, (struct UnkTargetVec3Words *)offset, 0.3f);
    idx = spawnParticleEmitter(&tmpl);
    offset[0] = zero;
    offset[1] = -0.1f;
    offset[2] = 0.6f;
    attachEmitterToNpc(idx, car->object->npcSlot, (struct UnkTargetVec3Words *)offset, 0.3f);
}

/* Message 4 (draw). */
struct CraftDrawMsg {
    struct UnkRenderCtx *render; /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;    /* 0x08 */
};

/* Message 5 (hit). */
struct CraftHitMsg {
    u16 projectileSlot; /* 0x00 */
    u16 shooter;  /* 0x02 */
    u16 hitKind;  /* 0x04: 0xB own fire, 0xC hatch hit */
    u16 damage;   /* 0x06 */
    f32 *impact;  /* 0x08 */
};

/* Message 9: the layout after the first word depends on the sub-kind at 0x18. */
struct CraftSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;       /* 0x00: waitTime (sub-kind 1) or detail level (8) */
    union {
        s32 asInt;
        f32 asFloat;
    } arg1;        /* 0x04: waitCountMin (1) or ramp speed (2) */
    union {
        struct {
            u8 waitCountIdx;
            u8 waitBooleanIdx;
            u8 waitBooleanValue;
        } b;
        f32 asFloat;
    } arg2;        /* 0x08: setType1ActorParams bytes (1) or ramp min speed (2) */
    f32 rampTime;    /* 0x0C */
    u8 rampRelative;     /* 0x10 */
    u8 pad11[7];
    u8 subKind;   /* 0x18 */
    u8 pad19[3];
};

void setFrameFromEulerAngles(Mat4x3, f32, f32, f32);
void zmemcpy(void *, void *, u32);
f32 sinf(f32);

/* The engine (kind 0) or the rebel engine (kind 3) checks the cars behind it, last first: the dead ones are told
   to fall (message 9, sub-kind 10), up to the first one still alive. */
static inline void trainCarCheckDeadCars(struct AttachActor *ctx) {
    struct CraftSetMsg set;
    s32 i;

    tickTrainCarStateMachine(ctx);
    if ((ctx->kind == 0 || ctx->kind == 3) && ctx->carListBuilt == 1) {
        for (i = ctx->carCount - 1; i >= 0; i--) {
            if (ctx->carAlive[i] == 1) {
                if (getNpcCurrentHealth((struct ActorObject *)getNpcContextByIndex(ctx->carsBehind[i])->object) > 0) {
                    break;
                }
                set.subKind = 10;
                ctx->carAlive[i] = 0;
                slotDispatcherIter(ctx->carsBehind[i], 9, &set);
            }
        }
    }
}

/* Bobs the car up and down. */
static inline void trainCarBob(struct AttachActor *ctx, f32 dt) {
    struct AttachState *st = ctx->object->payload;

    st->bobPhase += dt * st->bobSpeed;
    if (st->bobPhase > 1.0f) {
        st->bobPhase -= 2.0f;
    }
    ctx->pos[1] += sinf(st->bobPhase * 3.1415927f) * ctx->tmpl->bobAmplitude * 0.25f;
}

/* Stops both audio loops. */
static inline void trainCarStopAudio(struct AttachActor *ctx) {
    struct AttachState *st;

    st = ctx->object->payload;
    if (st->turretAudioActive == 1) {
        st->turretAudioActive = 0;
        sndRemoveEmitter(&st->turretAudio);
    }
    st = ctx->object->payload;
    if (st->engineAudioActive == 1) {
        st->engineAudioActive = 0;
        sndRemoveEmitter(&st->engineAudio);
    }
}

s32 npcTrainCarUpdate(struct NpcContext *self, u16 msg, void *data) {
    struct AttachActor *ctx;
    struct CraftTemplate *tmpl;
    struct AttachState *st;
    char *name;
    f32 inv;
    f32 dt;
    f32 step;
    s32 i;
    s32 j;

    ctx = self->ctx;
    switch (msg) {
    case 1:
        ctx->tmpl = data;
        tmpl = data;
        switch (tmpl->type) {
        case 0x2F:
        default:
            ctx->kind = 0;
            name = "tr_engine";
            break;
        case 0x30:
            ctx->kind = 1;
            name = "tr_defense";
            break;
        case 0x31:
            ctx->kind = 2;
            name = "tr_container";
            break;
        case 0x34:
            ctx->kind = 3;
            name = "r_tr_engine";
            break;
        case 0x35:
            ctx->kind = 4;
            name = "r_tr_cargo";
            break;
        }
        ctx->mesh = instantiateHobObjectByName(name);
        ctx->mesh->lodDistances = gTrainCarLodDistances;
        if (ctx->kind == 0) {
            ctx->hatchAnim = loadAnimatedTextureFrames("trn_eng_topmain", "imp_stuff/trainhatch");
        }
        ctx->pos[0] = tmpl->pos[0];
        ctx->pos[1] = tmpl->pos[1];
        ctx->pos[2] = tmpl->pos[2];
        setFrameFromEulerAngles((void *)ctx, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->velocity[0] = ctx->velocity[1] = ctx->velocity[2] = 0.0f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1], inv * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->pos[0], ctx->pos[1], ctx->pos[2]);
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->outOfRangeTicks = 0;
        for (i = 0; i < 3; i++) {
            if (gTrainCarTurretDefs[ctx->kind].yawNodeNames[i] != NULL) {
                ctx->yawNodes[i] = (struct meshdef0_inner *)findMeshInstanceNodeByName(
                    (struct UnkHmtOwner *)ctx->mesh, gTrainCarTurretDefs[ctx->kind].yawNodeNames[i],
                    (ctx->yawNodeDefs[i] = 0, (s32 *)&ctx->yawNodeDefs[i]));
            } else {
                ctx->yawNodes[i] = NULL;
            }
            if (gTrainCarTurretDefs[ctx->kind].pitchNodeNames[i] != NULL) {
                ctx->pitchNodes[i] = (struct meshdef0_inner *)findMeshInstanceNodeByName(
                    (struct UnkHmtOwner *)ctx->mesh, gTrainCarTurretDefs[ctx->kind].pitchNodeNames[i],
                    (ctx->pitchNodeDefs[i] = 0, (s32 *)&ctx->pitchNodeDefs[i]));
            } else {
                ctx->pitchNodes[i] = NULL;
            }
            if (gTrainCarTurretDefs[ctx->kind].barrelNodeNames[i] != NULL) {
                ctx->barrelNodes[i] = (struct meshdef0_inner *)findMeshInstanceNodeByName(
                    (struct UnkHmtOwner *)ctx->mesh, gTrainCarTurretDefs[ctx->kind].barrelNodeNames[i],
                    (ctx->barrelNodeDefs[i] = 0, (s32 *)&ctx->barrelNodeDefs[i]));
            } else {
                ctx->barrelNodes[i] = NULL;
            }
        }
        ctx->slotA8 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slotAA = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
        ctx->slotAC = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slotAE = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slotAE = 0xFFFF;
        }
        createAndInitObject((struct ActorObject **)&ctx->object, sizeof(struct AttachState), self, (void *)initTrainCarObject,
                            NULL);
        st = ctx->object->payload;
        st->bobPhase = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f);
        st->turretAudioActive = 0;
        st->engineAudioActive = 0;
        st->bobSpeed = 1.0f;
        /* Integer add: a char * add puts the operands of the addu the other way round. */
        name = (char *)(tmpl->nameOffset + (s32)tmpl);
        if (*name != '-') {
            initActorAsType1((struct UnkType1Actor *)ctx->object, getLevelDatItemByName(name), st->pathSpeed,
                             ctx->tmpl->pathStartTime, ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle, 0.0f);
            updateActorFlags((struct UnkType1Actor *)ctx->object, 3, 0);
            {
                struct AttachState *s = ctx->object->payload;

                if (ctx->kind == 0 || ctx->kind == 3) {
                    s->engineAudioActive = 1;
                    s->engineVolume = 0x78;
                    sndAddEmitterEx(&s->engineAudio, (struct SndFVector *)ctx, (struct SndFVector *)ctx->velocity, 10.0f, 0.6f, 0xF, 0x45, 1,
                                            0x78, 0);
                }
            }
        }
        ctx->shadow = allocateCraftShadow(gTrainCarShadowParams[ctx->kind].halfWidth * ctx->scale,
                                                    gTrainCarShadowParams[ctx->kind].halfLength * ctx->scale,
                                                    gTrainCarShadowParams[ctx->kind].shadowType);
        ctx->shadow->fadeHeight = gTrainCarShadowParams[ctx->kind].fadeHeight;
        ctx->shadow->forwardOffset = gTrainCarShadowParams[ctx->kind].forwardOffset * ctx->scale;
        ctx->shadow->lightShift = gTrainCarShadowParams[ctx->kind].lightShift;
        ctx->shadow->alphaScale = gTrainCarShadowParams[ctx->kind].alphaScale;
        break;
    case 2:
        trainCarStopAudio(ctx);
        if (ctx->shadow != NULL) {
            rs_free(ctx->shadow);
        }
        initActorRenderDescriptorIfUninit(ctx->object,
                                          getNpcCurrentHealth(ctx->object) < 1,
                                          (struct UnkActorRenderDesc *)ctx->tmpl, 0, &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc((void **)&ctx->object);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        step = dt * 4.0f;
        st = ctx->object->payload;
        for (j = 0; j < 3; j++) {
            if (st->recoilTime[j] < 1.0f) {
                st->recoilTime[j] += step;
                if (st->recoilTime[j] > 1.0f) {
                    st->recoilTime[j] = 1.0f;
                    st->recoilAmount[j] = 0.0f;
                } else if (st->recoilTime[j] < 0.2f) {
                    st->recoilAmount[j] = st->recoilTime[j] * 5.0f;
                } else {
                    st->recoilAmount[j] = 1.0f - (st->recoilTime[j] - 0.2f) * 1.25f;
                }
            }
        }
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            checkDatTriggerZoneCrossings((struct MovingPoint *)ctx, dt, ctx->tmpl->triggerZones);
            dispatchEffectByActorType((struct UnkType1Actor *)ctx->object, dt);
            trainCarBob(ctx, dt);
            updateTrainCarTurretMatrices(ctx, dt);
            switch (ctx->kind) {
            case 3:
                trainCarCheckDeadCars(ctx);
                break;
            case 0:
                trainCarCheckDeadCars(ctx);
            case 1:
                if (ctx->hatchDestroyed == 0) {
                    updateActorTargetSelection(ctx->object, ctx->tmpl->u.gun.targetMode, ctx->tmpl->u.gun.targetAltMode, dt);
                    aimTrainCarGuns(ctx, dt);
                    fireTrainCarGunsWhenVisible(ctx, dt);
                }
                break;
            }
            break;
        case 2:
            dispatchEffectByActorType((struct UnkType1Actor *)ctx->object, dt);
            trainCarBob(ctx, dt);
            updateTrainCarTurretMatrices(ctx, dt);
            if (ctx->burnEffectsSpawned == 0) {
                ctx->burnEffectsSpawned = 1;
                spawnTrainCarBurnEffects(ctx);
            } else {
                ctx->explosionTimer -= dt;
                if (ctx->explosionTimer <= 0.0f) {
                    ctx->explosionTimer = (s16)((s16)rand() % 4) * 0.033333335f;
                    if (--ctx->explosionsLeft > 0) {
                        f32 pos[3];

                        pos[0] = ctx->pos[0] + ((f32)(rand() & 0x7F) - 64.0f) / 640.0f;
                        pos[1] = ctx->pos[1] - 0.6f;
                        pos[2] = ctx->pos[2] + ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                        spawnExplosionSprite(pos, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f) + 1.0f);
                        sndAddEmitter(NULL, (void *)ctx, (void *)ctx->velocity, 24.0f, 0.4f, 0, 0x2A, 0x6E, 0x50);
                    } else {
                        spawnExplosionSprite(ctx, ctx->radius * 3.0f);
                        sndAddEmitter(NULL, (void *)ctx, (void *)ctx->velocity, 24.0f, 0.5f, 0, 0x23, 0x7D, 0x50);
                        if (ctx->kind == 0 || ctx->kind == 3) {
                            ctx->readyToFall = 1;
                        } else {
                            trainCarSwapToWreckMesh(ctx);
                        }
                        /* Two stores (cross-jumped): a ternary keeps the value in v1. */
                        if (ctx->readyToFall == 0) {
                            ctx->state = 3;
                        } else {
                            ctx->state = 4;
                        }
                        ctx->fallSpeed = 0.0f;
                        ctx->fallSpinAngle = 0.0f;
                        ctx->fallSpinAxis = (rand() & 1) ? 2 : 5;
                    }
                }
            }
            break;
        case 4:
            {
                u8 landed;

                landed = tickTrainCarFall(ctx, dt);
                updateTrainCarTurretMatrices(ctx, dt);
                if (landed == 1) {
                    f32 pos[3];
                    f32 dir[3];
                    Mat4x3 frame;
                    s32 k;
                    s32 n;
                    f32 a;
                    f32 b;

                    n = (s16)((s16)rand() % 5) + 5;
                    for (k = 0; k < n; k++) {
                        randomDirectionInCone(pos, dir, ctx->radius * 0.5f, 0x5A, 0, 0);
                        pos[0] += ctx->pos[0];
                        pos[1] += ctx->pos[1];
                        pos[2] += ctx->pos[2];
                        scaleVec3ByRandomRange(dir, 3.0f, 4.0f);
                        a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.03125f * 5.0f);
                        a += 20.0f;
                        b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 25.6f);
                        b += 2.0f;
                        spawnDebris1Npc(pos, dir, a, b,
                                        fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
                    }
                    spawnDestructionEffectBurst((f32 *)ctx, 0xFFFF, 2.0f, 1.5f, 1.2f, 0.8f);
                    zmemcpy(frame, ctx, 0x30);
                    getNpcModelExtentAndCenter(self->slot, frame[3], pos);
                    frame[0][0] += pos[0];
                    frame[0][1] += pos[1];
                    frame[0][2] += pos[2];
                    spawnShockwaveAtFrame(2, frame, 0, ctx->radius * 0.7f, ctx->radius * 1.1f, 0.5f);
                    spawnExplosionSprite(ctx, ctx->radius * 3.5f);
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->velocity, 24.0f, 0.5f, 0, 0x23, 0x7D, 0x50);
                    destroyNpcSlotByIndex(self->slot);
                    return 1;
                }
            }
            break;
        case 3:
            dispatchEffectByActorType((struct UnkType1Actor *)ctx->object, dt);
            trainCarBob(ctx, dt);
            updateTrainCarTurretMatrices(ctx, dt);
            if (ctx->readyToFall != 0) {
                ctx->state = 4;
            }
            break;
        }
        if (ctx->tmpl->destroyWhenOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->pos) != 0) {
            ctx->outOfRangeTicks = 0;
        } else if (++ctx->outOfRangeTicks >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->object);
        return 1;
    case 4:
        {
            struct CraftDrawMsg *draw = data;

            st = ctx->object->payload;
            if (st->turretAudioActive != 0) {
                sndUpdateEmitter(&st->turretAudio, (struct SndFVector *)ctx, (struct SndFVector *)ctx->velocity, 0x6E);
            }
            if (st->engineAudioActive != 0) {
                sndUpdateEmitter(&st->engineAudio, (struct SndFVector *)ctx, (struct SndFVector *)ctx->velocity, st->engineVolume);
            }
            submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->pos, ctx->radius);
            if (ctx->shadow != NULL) {
                updateCraftShadow(draw->nodes, draw->render, (void *)ctx, ctx->shadow);
            }
        }
        return 1;
    case 5:
        {
            struct CraftHitMsg *hit = data;
            s32 *hp;
            s32 kind;

            if (hit->projectileSlot != 0xFFFF) {
                s32 clip;
                f32 *last;

                clip = -1;
                last = NULL;
                kind = ctx->kind;
                if (kind >= 0) {
                    if (kind < 3) {
                        if (hit->hitKind != 0xC && getPlayerNpcSlot(0) == hit->shooter) {
                            clip = 0x15D;
                            last = &gImperialTrainLastHitSpeechTime;
                        }
                    } else if (kind < 5) {
                        if (getPlayerNpcSlot(0) == hit->shooter) {
                            clip = 0xC4;
                            if (rand() & 1) {
                                clip = 0xAA;
                            }
                            last = &gRebelTrainLastHitSpeechTime;
                        }
                    } else {
                        /* Other kinds skip the speech check (one shared check, so clip/last get s3/s0). */
                        goto speechDone;
                    }
                    if (clip != -1 && gMissionElapsedTime - *last >= 10.0f) {
                        *last = gMissionElapsedTime;
                        playSpeechClip(clip, 0x73, 0, 2);
                    }
                }
            }
        speechDone:
            switch (hit->hitKind) {
            case 0xC:
                if (hit->impact != NULL) {
                    f32 pos[3];

                    vec3ExtrapolateFirstOrder(hit->impact, 0, pos, 0.05f);
                    spawnRandomScaleColoredEffectAltVariant(pos, 0.4f);
                }
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->velocity, 18.0f, 0.3f, 0, 0x35, 0x78, 0x50);
                if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                /* The base is computed before the hatchDestroyed test and indexed index-first (addu idx,base). */
                hp = &ctx->tmpl->hatchHitPoints;
                if (ctx->hatchDestroyed == 0) {
                    if ((*(gMissionDifficulty + hp) -= hit->damage) <= 0) {
                        struct CraftTemplate *t;
                        s32 k;

                        ctx->hatchDestroyed = 1;
                        t = ctx->tmpl;
                        datItemSetObjectiveBooleanCount(t->objective2.v[2], t->objective2.v[3], t->objective2.v[0],
                                                        t->objective2.v[1], t->objective2.v[4],
                                                        ctx->tmpl->objective2.v[5]);
                        for (k = 0; k < 6; k++) {
                            spawnRandomParticleWithParent(0, self->slot, 0.4f, 1);
                        }
                    }
                }
                break;
            case 0xB:
                if (hit->shooter == self->slot) {
                    break;
                }
            default:
                if (getNpcCurrentHealth(ctx->object) > 0) {
                    spawnNpcHitImpactEffects(hit);
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->velocity, 24.0f, 0.4f, 0, 0x2A, 0x6E, 0x50);
                    if (ctx->kind == 0) {
                        struct CraftTemplate *t = ctx->tmpl;

                        if (t->u.gun.u11C.engine.objectiveBoolean != 0 && gObjectiveBooleans[t->u.gun.u11C.engine.objectiveBoolean - 1] == 0) {
                            break;
                        }
                        if (t->u.gun.u11C.engine.objectiveCount != 0 &&
                            gObjectiveCounts[t->u.gun.u11C.engine.objectiveCount - 1] < t->u.gun.u11C.engine.objectiveCountMin) {
                            break;
                        }
                    }
                    if (ctx->kind == 3) {
                        struct CraftTemplate *t = ctx->tmpl;

                        if (t->u.rebel.objectiveBoolean != 0 && gObjectiveBooleans[t->u.rebel.objectiveBoolean - 1] == 0) {
                            break;
                        }
                        if (t->u.rebel.objectiveCount != 0 && gObjectiveCounts[t->u.rebel.objectiveCount - 1] < t->u.rebel.objectiveCountMin) {
                            break;
                        }
                    }
                    if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                        func_mission_overlay_800EFD6C(500);
                    }
                    if (dealDamageToNpc(ctx->object, hit->damage) <= 0) {
                        ctx->state = 2;
                        ctx->explosionsLeft = (s16)rand() % 8 + 10;
                        ctx->burnEffectsSpawned = 0;
                        ctx->explosionTimer = 0.0f;
                        unregisterAndFreeNpcSlot(ctx->slotA8, self);
                        if (ctx->slotAE != 0xFFFF) {
                            unregisterAndFreeNpcSlot(ctx->slotAE, self);
                        }
                        {
                            struct CraftTemplate *t = ctx->tmpl;

                            datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                            t->objective.v[1], t->objective.v[4],
                                                            ctx->tmpl->objective.v[5]);
                        }
                        tallyMidDetailObject(self);
                        clearPendingChildNpc(ctx->object);
                        setObjectFlagBit4((struct NpcContext *)self);
                        trainCarStopAudio(ctx);
                    }
                }
                break;
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 9:
        {
            struct CraftSetMsg *set = data;

            switch (set->subKind) {
            case 1:
                setType1ActorParams((struct UnkType1Actor *)ctx->object, set->value.asFloat, set->arg2.b.waitBooleanIdx,
                                    set->arg2.b.waitBooleanValue, set->arg2.b.waitCountIdx, set->arg1.asInt);
                return 1;
            case 10:
                ctx->readyToFall = 1;
                break;
            case 5:
                if ((ctx->kind == 0 || ctx->kind == 3) && ctx->carListBuilt != 0) {
                    s32 k;

                    for (k = 0; k < ctx->carCount; k++) {
                        if (ctx->carAlive[k] == 1) {
                            slotDispatcherIter(ctx->carsBehind[k], 9, set);
                        }
                    }
                }
                updateType1AnimRamp((struct UnkType1Actor *)ctx->object, set->arg1.asFloat, set->arg2.asFloat,
                                    set->rampTime, set->rampRelative);
                return 1;
            case 2: /* no-op: five labels make gcc emit the target's jump table */
                break;
            case 8:
                if (getNpcCurrentHealth(ctx->object) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slotAA, self);
                    ctx->slotAA = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slotAC, self);
                    ctx->slotAC = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                    if (ctx->slotAE != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slotAE, self);
                        if (ctx->tmpl->wantsFourthSlot != 0) {
                            ctx->slotAE = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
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



void fireTrainDefenseFrontGuns(struct NpcContext *self, s32 point) {
    fireTrainDefenseTwinGuns(self, point, 0);
}

void fireTrainDefenseRearGuns(struct NpcContext *self, s32 point) {
    fireTrainDefenseTwinGuns(self, point, 1);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_train_car", fake_func_800E406C);
