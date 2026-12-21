#include <stdint.h>
// The player's snowspeeder ("snowspeeder" model, craft type 4). playerSnowSpeederUpdate is its NPC handler
// (message 1 spawn, 2 destroy, 3 per-frame step, 4 render, 5 hit, 9 cable-cam cue, 12 respawn; while the cable cam
// runs only 2, 3, 4 and 9). The per-frame step is playerSnowSpeederUpdateFlight (speed, airbrake flaps on
// brakes2/brakes3, physics, follow camera) and playerSnowSpeederUpdateWeapons (twin blasters, the tow cable on
// fire_secondary: attach to the nearest AT-AT leg, count laps, event 0xE, cable cam). SnowSpeederState is the state;
// releaseSnowSpeederTowCable (called on a crash) lets go of a hooked cable through gSnowSpeederState.
#include "common.h"
#include "mission_overlay/npc_at_at.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"
#include "main/craft_npc_spawning.h"
#include "player.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/tow_cable.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/streamed_voices_3d_audio.h"
#include "game_settings.h"
#include "controller_settings.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/player_awing.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/mission_flow.h"
#include "mission_overlay/craft_animation_slots.h"
#include "main/effect_objects.h"
#include "main/musyx_synth.h"
#include "main/random_numbers.h"
#include "main/main_heap.h"
#include "common_types.h"
#include "hob.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/hud_targeting.h"

struct UnkVehicleSlotState;

f32 gSnowSpeederShotScale[3] = { 0.9f, 0.9f, 1.8f };
struct CraftAnimList gSnowSpeederCraftAnimList = { 0, { 0, 0, 0 }, NULL };
f32 gSnowSpeederCockpitBlasterOffsets[6] = { -0.19f, 0.0f, -0.3f, 0.19f, 0.0f, -0.3f };
u32 D_mission_overlay_8010966C = 0x244301A4;

struct SnowSpeederState *gSnowSpeederState;

struct SnowSpeederState {
    s32 playerIndex;   /* 0x00 */
    f32 leftBrakeTimer;  /* 0x04: left flap (brakes2) timer, 0 to 0.5 */
    f32 rightBrakeTimer; /* 0x08: right flap (brakes3) timer, 0 to 0.5 */
    u8 *bottomLeftFlap;  /* 0x0C: "botrns_l" material; its 4x3 transform is at +0x1C */
    u8 *bottomRightFlap; /* 0x10: "botrns_r" */
    u8 *topLeftFlap;     /* 0x14: "uptrns_l" */
    u8 *topRightFlap;    /* 0x18: "uptrns_r" */
    struct meshdef0 *bottomLeftFlapNode; /* 0x1C: the node findMeshInstanceNodeByName returns with each material */
    struct meshdef0 *bottomRightFlapNode; /* 0x20 */
    struct meshdef0 *topLeftFlapNode;     /* 0x24 */
    struct meshdef0 *topRightFlapNode;    /* 0x28 */
    u8 towing;         /* 0x2C: tow-cable sequence running (track camera on); fire_secondary again releases */
    u8 cableAttached;  /* 0x2D: cable hooked to an AT-AT; halves the speed limits */
    u8 lapSpeechPlayed; /* 0x2E: the two-laps speech clip was played */
    u8 cableShotsLeft; /* 0x2F: 0xFF for unlimited, else counted down per attach */
    f32 legPoints[4][3]; /* 0x30: the AT-AT's four leg attach points from findNearestNpcWithinRange, 0x30 bytes each */
    u8 pad60[0x90];    /* 0x60: the rest of legPoints */
    u16 targetAtAt;    /* 0xF0: NPC slot of the cabled AT-AT */
    u8 padF2[2];       /* 0xF2 */
    s32 legPointIndex; /* 0xF4: nearest leg point when the cable was fired */
    f32 wrapTimer;     /* 0xF8: time since the third lap; past 0.5 event 0xE goes to the AT-AT and the tow ends */
    f32 attachPos[3];  /* 0xFC: speeder position when the cable attached */
    u8 wrapState[2];   /* 0x108: path state for fireTowCable / countTowCableLaps */
    u8 cableLaps;      /* 0x10A: laps around the legs, counted by countTowCableLaps */
    u8 pad10B;
    u16 lockTarget;    /* 0x10C: NPC slot from findLockOnTarget, 0xFFFF for none */
    u8 pad10E[2];      /* 0x10E */
    f32 lockPos[3];    /* 0x110: the locked target's position */
    u8 secondaryHeld;  /* 0x11C: fire_secondary was down last frame (edge detection) */
};


extern u8 gCableCamActive;

void playerSnowSpeederInit(void *argv, s32 playerIndex, s16 flags) {
    struct SnowSpeederState *st = argv;
    struct inner_player_struct *p = &gPlayers[playerIndex].inner;
    f32 value;
    f32 decel;
    u32 *settingsWords;

    p->stateFlags.flags = flags;
    st->playerIndex = playerIndex;
    p->craftType = 4;
    initPlayerCraftMovementMode(p);
    value = 150.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        value = 40.0f;
    }
    p->currentHealth = value;
    p->maxHealth = value;
    value = 1.3125f;
    if (st->cableAttached == 0) {
        value = 2.625f;
    }
    p->flightParams[7] = value;
    value = 1.3125f;
    if (st->cableAttached == 0) {
        value = 2.625f;
    }
    p->flightParams[8] = value;
    value = 0.059375f;
    if (st->cableAttached == 0) {
        value = 0.11875f;
    }
    p->flightParams[9] = value;
    decel = 0.059375f;
    if (st->cableAttached == 0) {
        decel = 0.11875f;
    }
    p->flightParams[11] = 1.4f;
    p->flightParams[10] = decel;
    p->flightParams[28] = 0.0f;
    p->flightParams[32] = 0.0f;
    p->flightParams[20] = 0.0f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->blasterTimers[0] = 0.0f;
    p->unk170[0] = 0.0f;
    p->blasterTimers[2] = 0.0f;
    p->unk170[1] = 0.0f;
    p->flightParams[12] = 1.8f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    p->flightParams[16] = 1.0f;
    p->flightParams[17] = -40.0f;
    p->flightParams[18] = -40.0f;
    p->flightParams[19] = 35.0f;
    p->flightParams[21] = 35.0f;
    p->flightParams[22] = 35.0f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 3.0f;
    p->flightParams[27] = 20.0f;
    p->flightParams[29] = 10.0f;
    p->flightParams[30] = 60.0f;
    p->flightParams[31] = 10.0f;
    p->flightParams[33] = 5.0f;
    p->flightParams[34] = 40.0f;
    p->flightParams[23] = 0.2f;
    p->flightParams[24] = 0.15f;
    p->blasterTimers[1] = 0.137f;
    settingsWords = playerIndex + (u32 *)&gGameSettings;
    settingsWords[3] &= 0xFEFFFFFF;
    st->leftBrakeTimer = 0.0f;
    st->rightBrakeTimer = 0.0f;
    /* the third argument receives the node pointer (the callee declares it s32 *) */
    st->bottomLeftFlap = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "botrns_l", (st->bottomLeftFlapNode = 0, (s32 *)&st->bottomLeftFlapNode));
    st->bottomRightFlap = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "botrns_r", (st->bottomRightFlapNode = 0, (s32 *)&st->bottomRightFlapNode));
    st->topLeftFlap = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "uptrns_l", (st->topLeftFlapNode = 0, (s32 *)&st->topLeftFlapNode));
    st->topRightFlap = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "uptrns_r", (st->topRightFlapNode = 0, (s32 *)&st->topRightFlapNode));
    p->unk194 = 4;
    resetTowCable();
    st->cableShotsLeft = 0xFF;
    st->towing = 0;
    st->cableAttached = 0;
    st->secondaryHeld = 0;
    gCableCamActive = 0;
    st->lockTarget = 0xFFFF;
}

void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);
f32 cosf(f32);

/* Speed limits; an attached tow cable (cableAttached) halves them. */
#define SPEEDER_MAX(st) ((st)->cableAttached == 0 ? 2.625f : 1.3125f)
#define SPEEDER_MIN(st) ((st)->cableAttached == 0 ? 1.875f : 0.9375f)
#define SPEEDER_BOOST(st) ((st)->cableAttached == 0 ? 3.5625f : 1.78125f)
#define SPEEDER_BTN(st, f) \
    (gPolledControllerPads[(st)->playerIndex].button & gControllerBindings[(st)->playerIndex].asStruct.f)

/* Rebuilds one flap's transform (the material's matrix at +0x1C) from its node and a rotation angle. */
static inline void poseSpeederFlap(u8 *material, struct meshdef0 *node, f32 angle) {
    f32 (*mtx)[3] = ((struct meshdef0_inner *)material)->mtx;

    setMat34Identity(mtx);
    if (node->flags & 1) {
        translateMat34(mtx, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
    }
    if (node->flags & 2) {
        applyScaleToMat3x4(mtx, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
    }
    rotateMat34X(mtx, angle);
    if (node->flags & 4) {
        rotateMat34ByQuat(mtx, node->somequat0);
    }
    if ((node->flags & 9) == 9) {
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

/* gPlayers[i].inner and gPlayers[i].inner.craftMatrix, addressed as the target does: player 0's field plus i player
 * strides in integer arithmetic (indexing gPlayers directly folds the offsets the other way round) */
#define SPEEDER_PLAYER_ADDR(i) ((uintptr_t)&gPlayers[i].inner)
#define SPEEDER_PLAYER_FLAGS(i) (gPlayers[i].inner.stateFlags.flags)
#define SPEEDER_PLAYER_MTX(i) ((struct PlayerMtx *)&gPlayers[i].inner.craftMatrix)

/* Called with a literal followDist: the constant is substituted into the call and loaded with lui into a1. */
static inline void setSpeederFollowCamera(struct SnowSpeederState *st, s32 playerIndex, f32 followDist, f32 scale, f32 dt) {
    setCameraFollowDistances(st->playerIndex, followDist, followDist, &gPlayerCraftMatrices[playerIndex], scale, dt);
}

void playerSnowSpeederUpdateFlight(void *argv, f32 dt) {
    struct SnowSpeederState *st = argv;
    struct inner_player_struct *p = &gPlayers[st->playerIndex].inner;
    u8 xAxisDown = 0;
    Vec3f xAxis;
    Vec3f downDir;
    f32 spd;
    f32 stickTurn;
    /* float temps shared by the speed step and the final clamp (one pseudo each, which sets their registers) */
    f32 t0;
    f32 t1;
    f32 t2;
    s32 i;
    f32 scale;

    if (SPEEDER_PLAYER_FLAGS(p->playerIndex) & 1) {
        spd = p->flightParams[8];
        xAxis[0] = SPEEDER_PLAYER_MTX(p->playerIndex)->m[0][0];
        xAxis[1] = SPEEDER_PLAYER_MTX(p->playerIndex)->m[1][0];
        xAxis[2] = SPEEDER_PLAYER_MTX(p->playerIndex)->m[2][0];
        downDir[0] = 0.0f;
        downDir[1] = -1.0f;
        downDir[2] = 0.0f;
        if (vec3Dot(xAxis, downDir) > 0.0f) {
            xAxisDown = 1;
        }
        p->flightParams[19] = 35.0f;
        if (SPEEDER_BTN(st, brakes2)) {
            spd = SPEEDER_MIN(st) + (SPEEDER_MAX(st) - SPEEDER_MIN(st)) / 3.0f;
            st->leftBrakeTimer += dt;
            if (st->leftBrakeTimer > 0.5f) {
                st->leftBrakeTimer = 0.5f;
            }
            if (xAxisDown && !SPEEDER_BTN(st, brakes3)) {
                p->flightParams[19] = 60.0f;
            }
        } else {
            st->leftBrakeTimer -= dt;
            if (st->leftBrakeTimer < 0.0f) {
                st->leftBrakeTimer = 0.0f;
            }
            p->flightParams[19] = 35.0f;
        }
        if (SPEEDER_BTN(st, brakes3)) {
            spd = SPEEDER_MIN(st) + (SPEEDER_MAX(st) - SPEEDER_MIN(st)) / 3.0f;
            st->rightBrakeTimer += dt;
            if (st->rightBrakeTimer > 0.5f) {
                st->rightBrakeTimer = 0.5f;
            }
            if (!xAxisDown && !SPEEDER_BTN(st, brakes2)) {
                p->flightParams[19] = 60.0f;
            }
        } else {
            st->rightBrakeTimer -= dt;
            if (st->rightBrakeTimer < 0.0f) {
                st->rightBrakeTimer = 0.0f;
            }
        }
        if (SPEEDER_BTN(st, brakes2) && SPEEDER_BTN(st, brakes3)) {
            spd = SPEEDER_MIN(st);
        }
        poseSpeederFlap(st->bottomLeftFlap, st->bottomLeftFlapNode, st->leftBrakeTimer * 2.0f * -90.0f);
        poseSpeederFlap(st->bottomRightFlap, st->bottomRightFlapNode, st->rightBrakeTimer * 2.0f * -90.0f);
        if (!SPEEDER_BTN(st, look_around)) {
            stickTurn = gStickNormalized[st->playerIndex][0];
            if (stickTurn < 0.0f) {
                stickTurn = 1.0f - cosf(-stickTurn * 1.5707964f);
                poseSpeederFlap(st->topLeftFlap, st->topLeftFlapNode, stickTurn * 45.0f);
                poseSpeederFlap(st->topRightFlap, st->topRightFlapNode, 0.0f);
            } else {
                stickTurn = 1.0f - cosf(stickTurn * 1.5707964f);
                poseSpeederFlap(st->topLeftFlap, st->topLeftFlapNode, 0.0f);
                poseSpeederFlap(st->topRightFlap, st->topRightFlapNode, stickTurn * 45.0f);
            }
        } else {
            poseSpeederFlap(st->topLeftFlap, st->topLeftFlapNode, 0.0f);
            poseSpeederFlap(st->topRightFlap, st->topRightFlapNode, 0.0f);
        }
        if (SPEEDER_BTN(st, thrust)) {
            spd = SPEEDER_BOOST(st);
        }
        if (!SPEEDER_BTN(st, brakes3) && !SPEEDER_BTN(st, brakes2) && !SPEEDER_BTN(st, thrust)) {
            if (p->flightParams[7] < SPEEDER_MAX(st)) {
                spd = SPEEDER_MAX(st);
            }
        }
        if (spd < SPEEDER_MIN(st)) {
            spd = SPEEDER_MIN(st);
        }
        if (SPEEDER_BOOST(st) < spd) {
            spd = SPEEDER_BOOST(st);
        }
        p->flightParams[8] = spd;
        t1 = p->flightParams[7];
        t0 = p->flightParams[9];
        if (t0 < spd - t1) {
            p->flightParams[7] = t1 + t0;
        } else {
            p->flightParams[7] = spd;
        }
        t2 = p->flightParams[7];
        t1 = p->flightParams[10];
        if (spd - t2 < -t1) {
            p->flightParams[7] = t2 - t1;
        } else {
            p->flightParams[7] = spd;
        }
    } else {
        poseSpeederFlap(st->bottomLeftFlap, st->bottomLeftFlapNode, 0.0f);
        poseSpeederFlap(st->bottomRightFlap, st->bottomRightFlapNode, 0.0f);
        poseSpeederFlap(st->topLeftFlap, st->topLeftFlapNode, 0.0f);
        poseSpeederFlap(st->topRightFlap, st->topRightFlapNode, 0.0f);
    }
    updatePlayerCraftPhysics(p, dt);
    t0 = SPEEDER_BOOST(st);
    t1 = SPEEDER_MIN(st);
    t2 = p->flightParams[7];
    /* a clamp whose result is never used: flow deletes the moves and jump2 the compares after register
       allocation, which leaves only the three loads, as in the target */
    if (t0 < t2) {
        t2 = t0;
    } else if (t2 < t1) {
        t2 = t1;
    }
    /* one int variable for the tow flag and then the player index: with two sets, sched1 does not treat the
       index load as a register birth, so it stays ahead of the lui a1 of followDist as in the target */
    i = st->cableAttached;
    scale = i ? 0.75f : 1.0f;
    i = st->playerIndex;
    setSpeederFollowCamera(st, i, 0.046875f, scale, dt);
}

typedef struct {
    f32 v[3];
} EffectV3;

typedef struct {
    EffectV3 r0, r1, r2, r3;
} EffectM43;


/* Turns a shot's forward and up vectors toward the lock-on target; inlined twice in the target. */
static inline void turnShotTowardLockTarget(struct SnowSpeederState *st, f32 *pos) {
    EffectV3 dir;
    EffectV3 axis;
    f32 quat[4];
    f32 ang;

    dir.v[0] = st->lockPos[0] - pos[0];
    dir.v[1] = st->lockPos[1] - pos[1];
    dir.v[2] = st->lockPos[2] - pos[2];
    normalize_vector(dir.v);
    ang = acosfApprox(vec3Dot(pos + 3, dir.v)) * 57.295776f;
    vec3Cross(axis.v, pos + 3, dir.v);
    quatFromAxisAngleSafe(quat, axis.v, ang * 0.6f);
    dir = *(EffectV3 *)(pos + 3);
    rotateVec3ByQuat(quat, dir.v, pos + 3);
    dir = *(EffectV3 *)(pos + 6);
    rotateVec3ByQuat(quat, dir.v, pos + 6);
}

void playerSnowSpeederFireBlasters(void *argv, struct inner_player_struct *p, f32 unused UNUSED) {
    struct SnowSpeederState *state = argv;
    EffectM43 muzzle;
    EffectM43 attachScratch;
    EffectV3 soundPos;
    f32 *muzzlePos;

    if (gSceneViewSlots[p->playerIndex].camera->viewMode == 3) {
        computeAttachPointTransform((void *)p->object, "ab", 0, muzzle.r0.v, (void *)&attachScratch, 0);
        accumulateVectorInObjectFrame(muzzle.r0.v, gSnowSpeederCockpitBlasterOffsets, p);
        muzzlePos = muzzle.r0.v;
        if (state->lockTarget != 0xFFFF) {
            turnShotTowardLockTarget(state, muzzlePos);
        }
        dispatchCueByCategory(0, p->npcSlot, muzzlePos, gSnowSpeederShotScale, 1, 12.5f, p->blasterDamageMultiplier);
        soundPos = muzzle.r0;
        computeAttachPointTransform((void *)p->object, "ab", 1, muzzlePos, (void *)&attachScratch, 1);
        accumulateVectorInObjectFrame(muzzlePos, gSnowSpeederCockpitBlasterOffsets + 3, p);
        if (state->lockTarget != 0xFFFF) {
            turnShotTowardLockTarget(state, muzzlePos);
        }
        dispatchCueByCategory(0, p->npcSlot, muzzlePos, gSnowSpeederShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    } else {
        computeAttachPointTransform((void *)p->object, "ab", 0, muzzle.r0.v, (void *)&attachScratch, 0);
        dispatchCueByCategory(0, p->npcSlot, muzzle.r0.v, gSnowSpeederShotScale, 1, 12.5f, p->blasterDamageMultiplier);
        soundPos = muzzle.r0;
        computeAttachPointTransform((void *)p->object, "ab", 1, muzzle.r0.v, (void *)&attachScratch, 1);
        dispatchCueByCategory(0, p->npcSlot, muzzle.r0.v, gSnowSpeederShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    }
    soundPos.v[0] = (muzzle.r0.v[0] + soundPos.v[0]) * 0.5f;
    soundPos.v[1] = (muzzle.r0.v[1] + soundPos.v[1]) * 0.5f;
    soundPos.v[2] = (muzzle.r0.v[2] + soundPos.v[2]) * 0.5f;
    sndAddEmitter(0, (void *)&soundPos, (void *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/player_snow_speeder", strSnowSpeederCableAttach);

struct EffectSlotEvent {
    u16 owner;      /* the speeder's NPC slot (event 0xE) */
    u8 pad02[2];
    s32 effectPool; /* getTowCableAttachId (event 0xE) */
    u8 pad08[0x10];
    u8 type;        /* 0xC cable attached, 0xD released, 0xE tow finished */
    u8 pad19[7];
};

extern f32 gSpeechCooldownTimer;
extern char strSnowSpeederCableAttach[];
void startPlayerRumblePattern(struct inner_player_struct *, s32);
s32 countTowCableLaps(f32 *, u8 *, f32 *, f32, u8 *);
s32 getTowCableAttachId(void);

#include "fp_asm_helpers.h"

void playerSnowSpeederUpdateWeapons(void *argv, f32 dt) {
    struct SnowSpeederState *st = argv;
    struct inner_player_struct *p = &gPlayers[st->playerIndex].inner;
    f32 cableOrigin[12];
    struct EffectSlotEvent event;
    f32 legDist;
    u16 secondaryTarget;
    u32 lockWide;
    u16 lock;

    if (!(gPlayers[p->playerIndex].inner.stateFlags.flags & 1)) {
        goto L_CFC;
    }
    if (p->blasterTimers[0] > 0.0f) {
        p->blasterTimers[0] = p->blasterTimers[0] - dt;
    } else if (gPolledControllerPads[st->playerIndex].button & gControllerBindings[st->playerIndex].asStruct.fire_blasters) {
        p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
        playerSnowSpeederFireBlasters(st, p, p->blasterTimers[1]);
    }
    computeAttachPointTransform((void *)p->object, strSnowSpeederCableAttach, 0, cableOrigin, 0, 0);
    if (st->towing == 0) {
        if (gSpeechCooldownTimer <= 0.0f) {
            if ((st->targetAtAt = findNearestNpcWithinRange(2.5f, &legDist, (struct UnkHmtTex30 *)st->legPoints, &st->legPointIndex)) != 0xFFFF) {
                playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x125 : 0x209, 9);
            } else {
                resetSpeechOncePerLevelFlag(gGameSettings.currentLevel != 0xF ? 0x125 : 0x209);
            }
        }
    }
    if (gPolledControllerPads[st->playerIndex].button & gControllerBindings[st->playerIndex].asStruct.fire_secondary) {
        if (st->secondaryHeld == 0) {
            st->secondaryHeld = 1;
            if (st->towing != 0) {
                goto L_B10;
            }
            if (!isTowCableDetached()) {
                goto L_B04;
            }
            if (st->cableShotsLeft != 0) {
                if ((st->targetAtAt = findNearestNpcWithinRange(2.5f, &legDist, (struct UnkHmtTex30 *)st->legPoints, &st->legPointIndex)) == 0xFFFF) {
                    st->cableAttached = 0;
                } else if (fabsfAsm(st->legPoints[0][1] - p->frame.v.pos[1]) <= 1.5f) {
                    fireTowCable((struct TowCableXform12 *)cableOrigin, 0, st->wrapState);
                    st->towing = 1;
                    st->cableAttached = 1;
                    st->lapSpeechPlayed = 0;
                    st->wrapTimer = 0.0f;
                    st->cableLaps = 0;
                    *(EffectV3 *)st->attachPos = *(EffectV3 *)p->frame.v.pos;
                    sndAddEmitter(0, (void *)st->legPoints, (void *)st->legPoints[3], 20.0f, 0.2f, 0, 0x6A, 0x78, 0x3C);
                    startPlayerRumblePattern(p, 9);
                    startNpcTrackCamera(p->playerIndex, st->targetAtAt);
                    event.type = 0xC;
                    slotDispatcherIter(st->targetAtAt, 9, (void *)&event);
                    if (st->cableShotsLeft != 0xFF) {
                        st->cableShotsLeft = st->cableShotsLeft - 1;
                    }
                } else {
                    st->cableAttached = 0;
                }
            }
            sndFXStart(0x67, 0x5A, 0xFF);
            goto L_B70;
L_B04:
            if (st->towing == 0) {
                goto L_B90;
            }
L_B10:
            if (st->cableAttached != 0) {
                event.type = 0xD;
                slotDispatcherIter(st->targetAtAt, 9, (void *)&event);
                startPlayerRumblePattern(p, 0xA);
            }
            releaseTowCable();
            st->towing = 0;
            st->cableAttached = 0;
            switchToPlayerViewCamera(p->playerIndex, p->viewIndex, 1);
            gMissionFlags &= ~0x100;
        }
    } else {
        st->secondaryHeld = 0;
    }
L_B70:
    if (st->towing != 0) {
        updateNpcTrackCameraEye(p->playerIndex, dt);
    }
L_B90:
    updateTowCable(cableOrigin, (Mat4x3 *)st->legPoints, dt);
    if (st->cableAttached == 0) {
        goto L_CF8;
    }
    if (!(countTowCableLaps(p->frame.v.pos, st->wrapState, (f32 *)st->legPoints, 3.2f, &st->cableLaps) & 0xFF)) {
        goto L_B10;
    }
    if (fabsfAsm(st->attachPos[1] - p->frame.v.pos[1]) > 2.6f) {
        goto L_B10;
    }
    if (st->cableLaps >= 3) {
        st->wrapTimer = st->wrapTimer + dt;
    }
    if (st->cableLaps == 2 && st->lapSpeechPlayed == 0) {
        st->lapSpeechPlayed = 1;
        playSpeechClipOncePerChange(gGameSettings.currentLevel != 0xF ? 0x12A : 0x20E, 9);
    }
    if (st->wrapTimer > 0.5f) {
        event.type = 0xE;
        event.owner = p->npcSlot;
        event.effectPool = getTowCableAttachId();
        slotDispatcherIter(st->targetAtAt, 9, (void *)&event);
        tightenTowCable();
        st->towing = 0;
        st->cableAttached = 0;
        rand();
        playSpeechClipOncePerChange(gGameSettings.currentLevel != 0xF ? 0x128 : 0x20C, 9);
        startPlayerRumblePattern(p, 0xA);
        requestCableCam(p->playerIndex);
        gMissionFlags &= ~0x100;
    }
L_CF8:
L_CFC:
    updateSecondaryWeaponFireState(0, dt, p->frame.f, p->object, 0, &secondaryTarget, p->npcSlot);
    lock = findLockOnTarget(&p->frame, st->lockPos, st->lockTarget, 10.0f, 0.987f, 12.5f);
    lockWide = lock;
    secondaryTarget = lock;
    if (lockWide != 0xFFFF) {
        st->lockTarget = lock;
    } else {
        st->lockTarget = lockWide;
    }
    tickCraftAnimationSlot(0, dt);
}

struct UnkVehicleSlotState;
void dropTowCableOnAtAtFall(s32);
void playerSnowSpeederUpdateFlight(void *, f32);


s32 playerSnowSpeederUpdate(struct NpcContext *self, u16 msg, f32 *msgData) {
    struct SnowSpeederState *state = (struct SnowSpeederState *)self->ctx;
    struct inner_player_struct *p;
    s32 hasSlot;
    union {
        f32 xf[12];
        u16 args[2];
    } buf;
    f32 *spawnArgs;
    f32 *renderMsg;

    if (gCableCamActive != 0) {
        switch (msg) {
        case 2:
            p = &gPlayers[state->playerIndex].inner;
            goto L_destroy;
        case 3:
            p = &gPlayers[state->playerIndex].inner;
            computeAttachPointTransform((void *)p->object, strSnowSpeederCableAttach, 0, buf.xf, 0, 0);
            updateTowCable(buf.xf, (Mat4x3 *)state->legPoints, msgData[0]);
            tickCraftAnimationSlot(0, msgData[0]);
            return 1;
        case 4:
            p = &gPlayers[state->playerIndex].inner;
            releaseMeshInstanceId((void *)p->object);
            renderTowCable((s32 *)msgData);
            return 1;
        case 9:
            if (((u8 *)msgData)[0x18] == 0xE) {
                dropTowCableOnAtAtFall(((s32 *)msgData)[1]);
            }
            return 1;
        default:
            return 1;
        }
    }
    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    switch (msg) {
    case 1:
        spawnArgs = msgData;
        state = rs_malloc(sizeof(*state), 0);
        self->ctx = (void *)state;
        p = &gPlayers[(s32)msgData[0]].inner;
        gSnowSpeederState = (struct SnowSpeederState *)state;
        p->object = instantiateHobObjectByName("snowspeeder");
        p->npcSlot = self->slot;
        self->mesh = (u32)p->object;
        self->frame = p->frame.f;
        if (msgData[0] >= 0.0f) {
            gPlayers[(s32)msgData[0]].npcSlot = self->slot;
            p->playerIndex = (s32)msgData[0];
            hasSlot = 1;
        } else {
            hasSlot = 0;
        }
        loadPlayerStartPosition(p, NULL);
        playerSnowSpeederInit(state, (s32)spawnArgs[0], hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        loadTowCableSegments();
        allocateCraftAnimationStateForSlot(p, 0, &gSnowSpeederCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.125f, 0.125f, 4);
        buf.args[0] = self->slot;
        buf.args[1] = p->craftType;
        spawnNpcOfType(attached3DSoundEmitterNpcHandler, buf.args, 1, 0x64);
        spawnNpcOfType(attachedMeshOverlayNpcHandler, &self->slot, 1, 0x64);
        return 1;
    case 12:
        p = &gPlayers[state->playerIndex].inner;
        p->stateTimer = 2.0f;
        p->stateFlags.flags = (p->stateFlags.flags & 0xFFDF) | 0x40;
        loadPlayerStartPosition(p, p->frame.v.pos);
        playerSnowSpeederInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[state->playerIndex].inner;
        stopPlayerRumblePattern(p);
    L_destroy:
        destroySceneNpcsAndUnlink(p);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        freeTowCableSegments();
        return 1;
    case 3:
        playerSnowSpeederUpdateFlight(state, msgData[0]);
        playerSnowSpeederUpdateWeapons(state, msgData[0]);
        return 1;
    case 9:
        if (((u8 *)msgData)[0x18] == 0xE) {
            dropTowCableOnAtAtFall(((s32 *)msgData)[1]);
        }
        return 1;
    case 5:
        handlePlayerCraftHit(&gPlayers[state->playerIndex].inner, msgData);
        if (*(u16 *)msgData != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)msgData);
        }
        return 1;
    case 4:
        p = &gPlayers[state->playerIndex].inner;
        renderMsg = msgData;
        releaseMeshInstanceId((void *)p->object);
        if (!(p->stateFlags.flags & 0x100)) {
            if (gSceneViewSlots[p->playerIndex].camera->viewMode != 3) {
                submitMeshInstanceIfVisible(*(void **)renderMsg, (void *)p->object, p->frame.v.pos, 1.0f);
                if (!(p->stateFlags.flags & 0x80)) {
                    updateCraftShadow((struct CraftNode **)((void ***)renderMsg)[2], *(void **)renderMsg, (struct BankingBasis *)&p->frame, p->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)renderMsg, p->frame.f);
            renderTowCable((s32 *)renderMsg);
        }
        return 1;
    }
    return 1;
}

struct UnkVehicleSlotEvent {
    u8 pad00[0x18];
    u8 type;
    u8 pad19[7];
};


void releaseSnowSpeederTowCable(void) {
    struct UnkVehicleSlotEvent event;
    struct SnowSpeederState *state;

    if (getPlayerVehicleId(0) == 4) {
        state = gSnowSpeederState;
        if (state->towing != 0 && state->cableAttached != 0) {
            event.type = 0xD;
            slotDispatcherIter(state->targetAtAt, 9, (UNIDENTIFIED_TYPE *)&event);
        }
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_snow_speeder", fake_func_800AD378);

/* Alignment words that follow 2.0f (the last literal) in the original .rodata. */
const u32 rodata_pad_0AB6E0[] = { 0x03C0E821, 0x8FBF001C };
