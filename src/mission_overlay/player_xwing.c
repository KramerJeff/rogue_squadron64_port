// The X-wing player craft. playerXwingUpdate is its NPC handler (msg 1 spawn, 12 respawn, 2 destroy, 3 tick,
// 4 draw, 5 hit); its per-craft state is XwState. The tick runs playerXwingUpdateFlight (throttle, S-foil fold
// on the special button, wing rotation, physics, camera) and playerXwingUpdateWeapons (blasters in three fire
// modes through playerXwingFireBlaster, the secondary weapon, lock-on). gXwingSFoilsClosed / gXwingSFoilProgress
// publish the S-foil state; areXwingSFoilsOpen is how the HUD and the craft animation slots read it.
#include "common.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"

#include "PR/ultratypes.h"
#include "PR/os.h"

#include "controller_settings.h"
#include "game_settings.h"
#include "player.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/npc_cues_emitters.h"
#include "main/musyx_synth.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hob.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/hud_targeting.h"
#include "mission_overlay/craft_animation_slots.h"
#include "mission_overlay/player_awing.h"
#include "mission_overlay/vector_angle_helpers.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "main/craft_npc_spawning.h"

u32 gXwingSFoilsClosed[4];
f32 gXwingSFoilProgress[4];

f32 gXwingShotScale[3] = { 2.0f, 2.0f, 4.0f };

struct CraftAnimEntry gXwingCraftAnimEntries[8] = {
    { "trl1", 0, 2, { 0, 0 }, 0.5f, 0.75f },
    { "trl2", 0, 2, { 0, 0 }, 0.5f, 0.75f },
    { "trl3", 0, 2, { 0, 0 }, 0.5f, 0.75f },
    { "trl4", 0, 2, { 0, 0 }, 0.5f, 0.75f },
    { "glwa", 0, 0x11, { 0, 0 }, 4.0f, 0.4f },
    { "glwa", 1, 0x11, { 0, 0 }, 4.0f, 0.4f },
    { "glwb", 0, 0x11, { 0, 0 }, 4.0f, 0.4f },
    { "glwb", 1, 0x11, { 0, 0 }, 4.0f, 0.4f },
};

struct CraftAnimList gXwingCraftAnimList = { 8, { 0, 0, 0 }, gXwingCraftAnimEntries };

f32 gXwingCockpitBlasterOffsets[12] = {
    -0.5f, -0.4f, -0.8f,
    0.5f, -0.1f, -0.8f,
    -0.5f, -0.1f, -0.8f,
    0.5f, -0.4f, -0.8f,
};

u32 D_mission_overlay_801097F4[3] = { 0x0C009F60, 0x00000000, 0x46000087 };

// Per-craft state of the X-wing player NPC (self->ctx).
typedef struct {
    s32 playerIndex;      /* 0x00 */
    f32 sFoilProgress;    /* 0x04: 0 open (attack position) .. 1 closed */
    s32 sFoilsClosed;     /* 0x08: set when the fold reaches 1, cleared when it is back at 0 */
    u8 *wingNodeA;       /* 0x0C: "wngrot_a" */
    u8 *wingNodeB;       /* 0x10: "wngrot_b" */
    f32 speedScale;       /* 0x14: 1 + sFoilProgress / 2 */
    u8 foilWarningGiven;  /* 0x18: the S-foil speech played for this press of fire */
    u8 missileSide;       /* 0x19: alternates after each secondary weapon shot */
    u16 lockTarget;      /* 0x1A: NPC index of the lock-on target, 0xFFFF none */
    f32 lockPos[3];       /* 0x1C: lock-on target position (findLockOnTarget) */
} XwState;

void playerXwingInit(XwState *state, s32 playerIndex, s32 flags) {
    struct inner_player_struct *p;
    f32 health;

    p = &gPlayers[playerIndex].inner;
    p->stateFlags.flags = flags;
    state->playerIndex = playerIndex;
    p->craftType = 0;
    initPlayerCraftMovementMode(p);
    health = 150.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        health = 40.0f;
    }
    p->currentHealth = health;
    p->maxHealth = health;
    p->flightParams[0x1C] = 0.0f;
    p->flightParams[0x20] = 0.0f;
    p->flightParams[0x14] = 0.0f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->blasterTimers[0] = 0.0f;
    p->flightParams[7] = 2.625f;
    p->flightParams[8] = 2.625f;
    p->flightParams[9] = 0.0625f;
    p->flightParams[0xA] = 0.0625f;
    p->flightParams[0xB] = 1.6f;
    p->flightParams[0xC] = 1.75f;
    p->flightParams[0xE] = 15.0f;
    p->flightParams[0xF] = 10.0f;
    p->flightParams[0x11] = -30.0f;
    p->flightParams[0x12] = -30.0f;
    p->flightParams[0x13] = 40.0f;
    p->flightParams[0x15] = 60.0f;
    p->flightParams[0x16] = 180.0f;
    p->flightParams[0x19] = 0.75f;
    p->flightParams[0x1A] = 2.0f;
    p->flightParams[0x1B] = 20.0f;
    p->flightParams[0x1D] = 10.0f;
    p->flightParams[0x1E] = 60.0f;
    p->flightParams[0x1F] = 10.0f;
    p->flightParams[0x21] = 5.0f;
    p->flightParams[0x22] = 40.0f;
    p->flightParams[0x17] = 0.1f;
    p->blasterTimers[2] = 0.5f;
    p->flightParams[0x18] = 0.1f;
    p->blasterTimers[1] = 0.1f;
    p->unk170[0] = 0.0f;
    p->unk170[1] = 0.1f;
    gButtonHoldTime[state->playerIndex][countTrailingZeros16(gControllerBindings[state->playerIndex].asStruct.thrust)] = 0;
    state->sFoilProgress = 0.0f;
    state->sFoilsClosed = 0;
    gXwingSFoilsClosed[state->playerIndex] = 0;
    gXwingSFoilProgress[state->playerIndex] = state->sFoilProgress;
    state->speedScale = 1.0f;
    state->wingNodeA = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "wngrot_a", 0);
    state->wingNodeB = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "wngrot_b", 0);
    buildRotationMatrixFromEulerAngles((void *)((struct meshdef0_inner *)state->wingNodeA)->mtx, 0.0f, 0.0f, -10.0f);
    buildRotationMatrixFromEulerAngles((void *)((struct meshdef0_inner *)state->wingNodeB)->mtx, 0.0f, 0.0f, 10.0f);
    state->missileSide = 0;
    state->lockTarget = 0xFFFF;
    state->foilWarningGiven = 0;
}


void startPlayerRumblePattern(struct inner_player_struct *, s32);
void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

/* the body of areXwingSFoilsOpen (defined later in this file), inlined here */
static inline u8 areXwingSFoilsOpenInline(u8 i) {
    s32 ret;
    ret = 0;
    if ((gXwingSFoilsClosed[i] != 1) || !(0.95f < gXwingSFoilProgress[i])) {
        ret = 1;
    }
    return ret;
}

void playerXwingUpdateFlight(XwState *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;
    f32 speedLimit;
    f32 k;
    f32 thr;
    f32 one;
    f32 scale;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        k = 0.28125f;
        if ((gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) && !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust)) {
            speed -= 0.1875f;
            k = -0.09375f;
        }
        p->flightParams[0x15] = 60.0f;
        speedLimit = state->speedScale * 2.25f;
        if (speed < speedLimit) {
            speed = speedLimit;
        }
        speed = speed + gButtonHoldTime[state->playerIndex][countTrailingZeros16(gControllerBindings[state->playerIndex].asStruct.thrust)] * 0.1875f;
        /* a max that flow/jump2 later delete (k is reassigned before use); it leaves the second
           countTrailingZeros16 call and the dead k loads, and sets the saved-register numbering */
        thr = gButtonHoldTime[state->playerIndex][countTrailingZeros16(gControllerBindings[state->playerIndex].asStruct.thrust)];
        if (k < thr) {
            k = thr;
        }
        if ((gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust) && areXwingSFoilsOpenInline(state->playerIndex)) {
            if (getCraftAnimationSlotFlag(0) == 0) {
                setCraftAnimationSlotParams(0, 1, 0.0f);
            }
        } else if (getCraftAnimationSlotFlag(0) == 1) {
            if (getCraftAnimationSlotValue(0) == 0.0f) {
                setCraftAnimationSlotParams(0, 1, 0.5f);
            }
        }
        if (!(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) && !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust) && p->flightParams[7] < 2.625f) {
            speedLimit = state->speedScale * 2.625f;
            speed += 0.1875f;
            if (speedLimit < speed) {
                speed = speedLimit;
            }
        }
        if (state->sFoilProgress != 0.0f) {
            speed = state->speedScale * 3.75f;
        }
        speedLimit = state->speedScale * 3.75f;
        if (speedLimit < speed) {
            speed = speedLimit;
        }
        /* dead clamp that jump2 deletes after allocation: CSE reuses the zero of the state->sFoilProgress != 0 test here, so
           that zero lives across the 3.75 blocks and gets $f4 as in the target */
        if (speedLimit < 0.0f) {
            speedLimit = 0.0f;
        }
        p->flightParams[8] = speed;
        if (p->flightParams[9] < speed - p->flightParams[7]) {
            p->flightParams[7] = p->flightParams[7] + p->flightParams[9];
        } else {
            p->flightParams[7] = speed;
        }
        if (speed - p->flightParams[7] < -p->flightParams[0xA]) {
            p->flightParams[7] = p->flightParams[7] - p->flightParams[0xA];
        } else {
            p->flightParams[7] = speed;
        }
        if (state->sFoilsClosed == 0) {
            if (state->sFoilProgress == 0.0f) {
                if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.special) {
                    if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
                        sndFXStart(0x4D, 0x78, 0x40);
                    } else {
                        sndAddEmitter(NULL, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.0f, 0, 0x20, 0x5A, 0);
                    }
                    state->sFoilProgress = state->sFoilProgress + dt;
                    sndAddEmitter(NULL, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.4f, 0, 0x25, 0x7A, 0);
                    startPlayerRumblePattern(p, 8);
                    setCraftAnimationSlotParams(0, 2, 1.5f);
                }
            } else {
                state->sFoilProgress = state->sFoilProgress + dt;
                if (state->sFoilProgress > 1.0f) {
                    state->sFoilProgress = 1.0f;
                    state->sFoilsClosed = 1;
                    p->flightParams[0xB] = 1.2800001f;
                }
            }
        } else {
            if (state->sFoilProgress == 1.0f) {
                if ((gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.special) || (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1)) {
                    if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
                        sndFXStart(0x37, 0x78, 0x40);
                    } else {
                        sndAddEmitter(NULL, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.0f, 0, 0x1F, 0x5A, 0);
                    }
                    state->sFoilProgress = state->sFoilProgress - dt;
                }
            } else {
                state->sFoilProgress = state->sFoilProgress - dt;
                if (state->sFoilProgress < 0.0f) {
                    state->sFoilProgress = 0.0f;
                    state->sFoilsClosed = 0;
                    p->flightParams[0xB] = 1.6f;
                }
            }
        }
        /* needed to match: 1.0 in the multi-set thr, the speedScale product in the multi-set one and the angle computed
           in k itself keep sched1's "birth" priority boost off these insns, which gives the target's order and
           the all-$f22 angle chain */
        thr = 1.0f;
        one = state->sFoilProgress;
        one *= 0.5f;
        state->speedScale = one + 1.0f;
        k = state->sFoilProgress;
        k = thr - k;
        k *= 10.0f;
        buildRotationMatrixFromEulerAngles((void *)((struct meshdef0_inner *)state->wingNodeA)->mtx, 0.0f, 0.0f, -k);
        buildRotationMatrixFromEulerAngles((void *)((struct meshdef0_inner *)state->wingNodeB)->mtx, 0.0f, 0.0f, k);
    }
    k = 0.28125f;
    updatePlayerCraftPhysics(p, dt);
    scale = state->speedScale; /* needed to match: loads speedScale before the &gPlayerCraftMatrices[state->playerIndex] argument */
    setCameraFollowDistances(state->playerIndex, k, k, &gPlayerCraftMatrices[state->playerIndex], scale, dt);
}



typedef struct {
    f32 x, y, z;
} XwVec3;


void playerXwingFireBlaster(XwState *state, u32 side, f32 *muzzleOut) {
    struct inner_player_struct *p;
    Mat4x3 m; /* position, forward, up, filled by computeAttachPointTransform */
    f32 dir[3];
    f32 axis[3];
    f32 quat[4];
    f32 angle;

    p = &gPlayers[state->playerIndex].inner;
    computeAttachPointTransform((void *)p->object, (side & 2) ? "b" : "a", side & 1, m[0], NULL, 0);
    if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(m[0], &gXwingCockpitBlasterOffsets[side * 3], p);
    }
    if (state->lockTarget != 0xFFFF) {
        dir[0] = state->lockPos[0] - m[0][0];
        dir[1] = state->lockPos[1] - m[0][1];
        dir[2] = state->lockPos[2] - m[0][2];
        normalize_vector(dir);
        angle = acosfApprox(vec3Dot(m[1], dir)) * 57.295776f;
        vec3Cross(axis, m[1], dir);
        /* matching trick: one call per arm (merged by cross-jumping) so CSE does not carry the dir/m[1]
           addresses across the branch; the != 3 arm first gives the rodata order 0.8, 0.4 */
        if (gSceneViewSlots[state->playerIndex].camera->viewMode != 3) {
            quatFromAxisAngleSafe(quat, axis, angle * 0.4f);
        } else {
            quatFromAxisAngleSafe(quat, axis, angle * 0.8f);
        }
        *(XwVec3 *)dir = *(XwVec3 *)m[1];
        rotateVec3ByQuat(quat, dir, m[1]);
        *(XwVec3 *)dir = *(XwVec3 *)m[2];
        rotateVec3ByQuat(quat, dir, m[2]);
    }
    dispatchCueByCategory(0, p->npcSlot, m[0], gXwingShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    if (muzzleOut != NULL) {
        *(XwVec3 *)muzzleOut = *(XwVec3 *)m[0];
    }
}

extern union ControllerSettings gControllerBindings[4];


void playerXwingFireBlaster(XwState *, u32, f32 *);

void playerXwingUpdateWeapons(XwState *state, f32 dt) {
    struct inner_player_struct *p;
    struct player_struct *players;
    f32 cooldown;
    f32 muzzlePos[4]; // the blaster muzzle position (playerXwingFireBlaster fills [0..2])
    u16 out[2];
    s32 mode;
    u32 foilsClosed;

    p = &gPlayers[state->playerIndex].inner;
    /* Assigned after p: the target derives the gPlayers address from &gPlayers[0].inner.
     */
    players = gPlayers;
    if (players[p->playerIndex].inner.stateFlags.flags & 1) {
        gXwingSFoilsClosed[state->playerIndex] = state->sFoilsClosed;
        gXwingSFoilProgress[state->playerIndex] = state->sFoilProgress;
        cooldown = p->blasterTimers[0];
        if (0.0f < cooldown) {
            p->blasterTimers[0] = cooldown - dt;
        } else if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_blasters) {
            foilsClosed = state->sFoilsClosed;
            if (foilsClosed != 1) {
                mode = players[state->playerIndex].inner.fire_mode;
                if (mode == 1) {
                    p->blasterTimers[0] = cooldown + p->blasterTimers[2];
                    playerXwingFireBlaster(state, p->blaster_to_fire, 0);
                    playerXwingFireBlaster(state, p->blaster_to_fire + 1, 0);
                    p->blaster_to_fire ^= 2;
                    sndAddEmitter(0, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 3, 0x5A, 0x28);
                } else if (mode == 2) {
                    p->blasterTimers[0] = (f32)((f64)cooldown + (f64)p->blasterTimers[2] * 1.5);
                    playerXwingFireBlaster(state, 0, 0);
                    playerXwingFireBlaster(state, 1, 0);
                    playerXwingFireBlaster(state, 2, 0);
                    playerXwingFireBlaster(state, 3, 0);
                    sndAddEmitter(0, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 4, 0x5A, 0x28);
                } else {
                    p->blasterTimers[0] = cooldown + p->blasterTimers[1];
                    playerXwingFireBlaster(state, p->blaster_to_fire, muzzlePos);
                    p->blaster_to_fire = (p->blaster_to_fire + 1) & 3;
                    sndAddEmitter(0, (struct SndFVector *)muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
                }
            } else if (state->foilWarningGiven == 0) {
                state->foilWarningGiven = foilsClosed;
                if (state->sFoilProgress > 0.95f) {
                    playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x134 : 0x28C, 9);
                }
            }
        } else {
            state->foilWarningGiven = 0;
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, p->object, gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asArray[14], out, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, p->object, p->secondaryWeaponHud, state->missileSide, out[0]);
            state->missileSide ^= 1;
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_mode) {
            p->fire_mode++;
            if ((s32)p->fire_mode >= 3) {
                p->fire_mode = 0;
            }
            p->blaster_to_fire = 0;
        }
    }
    {
        void *craftFrame = &p->frame;
        f32 range = 9.0f;
        f32 *lockPos = state->lockPos;
        s32 prevTarget = state->lockTarget;
        u16 found;
        s32 target;
        if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
            range = 16.0f;
        }
        found = findLockOnTarget(craftFrame, lockPos, prevTarget, range, 0.992f, 12.5f);
        target = found;
        out[0] = found;
        /* Redundant branch: both arms store the same halfword, and the target keeps it. */
        if (target != 0xFFFF) {
            state->lockTarget = found;
        } else {
            state->lockTarget = target;
        }
    }
    tickCraftAnimationSlot(0, dt);
}


void playerXwingUpdateFlight(XwState *, f32);

s32 playerXwingUpdate(struct NpcContext *self, u16 msg, f32 *arg) {
    XwState *state = (XwState *)self->ctx;
    struct inner_player_struct *p;
    s32 hasSlot;
    u16 emitterArgs[2];
    f32 *spawnArgs;

    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    switch (msg) {
    case 1:
        spawnArgs = arg; /* the target keeps a second copy of arg for the playerXwingInit call */
        state = rs_malloc(sizeof(*state), 0);
        self->ctx = (void *)state;
        p = &gPlayers[(s32)arg[0]].inner;
        p->object = instantiateHobObjectByName("xwing");
        p->npcSlot = self->slot;
        self->mesh = (u32)p->object;
        self->frame = p->frame.f;
        if (arg[0] >= 0.0f) {
            gPlayers[(s32)arg[0]].npcSlot = self->slot;
            p->playerIndex = (s32)arg[0];
            hasSlot = 1;
        } else {
            hasSlot = 0;
        }
        loadPlayerStartPosition(p, NULL);
        playerXwingInit(state, (s32)spawnArgs[0], hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gXwingCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.25f, 0.25f, 2);
        emitterArgs[0] = self->slot;
        emitterArgs[1] = p->craftType;
        spawnNpcOfType(attached3DSoundEmitterNpcHandler, emitterArgs, 1, 0x64);
        spawnNpcOfType(attachedMeshOverlayNpcHandler, &self->slot, 1, 0x64);
        return 1;
    case 12:
        p = &gPlayers[state->playerIndex].inner;
        p->stateTimer = 2.0f;
        p->stateFlags.flags = (p->stateFlags.flags & 0xFFDF) | 0x40;
        loadPlayerStartPosition(p, p->frame.v.pos);
        playerXwingInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[state->playerIndex].inner;
        stopPlayerRumblePattern(p);
        destroySceneNpcsAndUnlink(p);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        return 1;
    case 3:
        playerXwingUpdateFlight((XwState *)state, *(f32 *)arg);
        playerXwingUpdateWeapons(state, *arg);
        return 1;
    case 5:
        handlePlayerCraftHit(&gPlayers[state->playerIndex].inner, arg);
        if (*(u16 *)arg != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)arg);
        }
        return 1;
    case 4:
        p = &gPlayers[state->playerIndex].inner;
        releaseMeshInstanceId(p->object);
        if (!(p->stateFlags.flags & 0x100)) {
            if (gSceneViewSlots[p->playerIndex].camera->viewMode != 3) {
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)arg)->ctx, p->object, p->frame.v.pos, 1.0f);
                if (!(p->stateFlags.flags & 0x80)) {
                    updateCraftShadow(((struct NpcRenderMsg *)arg)->path, ((struct NpcRenderMsg *)arg)->ctx, (struct BankingBasis *)&p->frame, p->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)arg, p->frame.f);
        }
        return 1;
    }
    return 1;
}

u8 areXwingSFoilsOpen(u8 playerIndex) {
    u8 ret;
    ret = 0;
    if ((gXwingSFoilsClosed[playerIndex] != 1) || !(0.95f < gXwingSFoilProgress[playerIndex])) {
        ret = 1;
    }
    return ret;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_xwing", fake_func_800B58B4);

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
const u32 rodata_pad_0B4EC0 = 0x24640001;
