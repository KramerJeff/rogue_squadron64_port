// The player's TIE interceptor ("tie_inter" model, craft type 6). playerTieInterceptorUpdate is its NPC
// handler (message 1 spawn, 2 destroy, 3 per-frame step, 4 render, 5 hit, 12 respawn); the per-frame step is
// playerTieInterceptorUpdateFlight (thrust and brakes to target speed, physics, follow camera) and
// playerTieInterceptorUpdateWeapons (single, linked and quad blaster modes over four guns "a_b"/"c_d", secondary
// weapon, lock-on). The 0x18-byte state is seen as TieState (flight) and TieFire (weapons).
#include "common.h"
#include "game_settings.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"

#include "PR/ultratypes.h"

#include "controller_settings.h"
#include "player.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/player_awing.h"
#include "common_types.h"
#include "hob.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/hud_targeting.h"
#include "mission_overlay/craft_animation_slots.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "main/craft_npc_spawning.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/npc_cues_emitters.h"
#include "main/streamed_voices_3d_audio.h"

f32 gTieInterceptorShotScale[3] = { 2.0f, 2.0f, 4.0f };
struct CraftAnimList gTieInterceptorCraftAnimList = { 0, { 0, 0, 0 }, NULL };

f32 gTieInterceptorCockpitBlasterOffsets[12] = {
    0.4f, -0.3f, 0.0f,
    -0.4f, 0.3f, 0.0f,
    0.4f, 0.3f, 0.0f,
    -0.4f, -0.3f, 0.0f,
};

u32 D_mission_overlay_801099F4[3] = { 0x46020002, 0xC7C20090, 0x3C01801A };


s32 countTrailingZeros16(u16);

void playerTieInterceptorInit(void *argv, s32 playerIndex, s32 flags) {
    s32 *state = argv;
    struct inner_player_struct *p = &gPlayers[playerIndex].inner;
    f32 hp;

    p->stateFlags.flags = flags;
    state[0] = playerIndex;
    p->craftType = 6;
    initPlayerCraftMovementMode(p);
    hp = 50.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        hp = 40.0f;
    }
    p->currentHealth = hp;
    p->maxHealth = hp;
    p->flightParams[7] = 3.375f;
    p->flightParams[8] = 3.375f;
    ((f32 *)state)[1] = 1.0f;
    p->flightParams[9] = 0.14999999f;
    p->flightParams[10] = 0.074999995f;
    p->flightParams[11] = 1.6f;
    p->flightParams[12] = 2.0f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    p->flightParams[28] = 0.0f;
    p->flightParams[32] = 0.0f;
    p->flightParams[17] = -35.0f;
    p->flightParams[18] = -45.0f;
    p->flightParams[19] = 40.0f;
    p->flightParams[21] = 60.0f;
    p->flightParams[22] = 180.0f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 2.0f;
    p->flightParams[27] = 20.0f;
    p->flightParams[29] = 10.0f;
    p->flightParams[30] = 60.0f;
    p->flightParams[31] = 10.0f;
    p->flightParams[34] = 40.0f;
    p->flightParams[20] = 0.0f;
    p->flightParams[23] = 0.1f;
    p->flightParams[24] = 0.1f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->flightParams[33] = 5.0f;
    p->blasterTimers[0] = 0.0f;
    p->blasterTimers[1] = 0.08f;
    p->blasterTimers[2] = 0.32f;
    p->unk170[0] = 0.0f;
    p->unk170[1] = 0.08f;
    gButtonHoldTime[state[0]][countTrailingZeros16(gControllerBindings[state[0]].asStruct.thrust)] = 0.0f;
    *(u16 *)(state + 2) = 0xFFFF;
}

/* The 0x18-byte state, as the flight step sees it. */
typedef struct {
    s32 playerIndex;
    f32 speedScale; /* scales the minimum, cruise and maximum speeds; reset to 1.0 */
} TieState;

void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

void playerTieInterceptorUpdateFlight(TieState *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;
    f32 tmp;
    f32 followDist;
    f32 thrustHold;
    f32 scale;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        followDist = 0.375f;
        if ((gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) && !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust)) {
            followDist = 0.0f;
            speed -= 0.225f;
        }
        tmp = state->speedScale * 2.25f;
        if (speed < tmp) {
            speed = tmp;
        }
        speed = speed + gButtonHoldTime[state->playerIndex][countTrailingZeros16(gControllerBindings[state->playerIndex].asStruct.thrust)] * 0.45f;
        /* a max that flow/jump2 later delete (followDist is reassigned before use); it leaves the second
           countTrailingZeros16 call and the dead followDist loads, and sets the saved-register numbering */
        thrustHold = gButtonHoldTime[state->playerIndex][countTrailingZeros16(gControllerBindings[state->playerIndex].asStruct.thrust)];
        if (followDist < thrustHold) {
            followDist = thrustHold;
        }
        if (!(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) && !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust) && p->flightParams[7] < 3.375f) {
            scale = state->speedScale;
            tmp = scale * 3.375f;
            speed += 0.225f;
            if (tmp < speed) {
                speed = tmp;
            }
        }
        /* needed to match: scale is set in two blocks and tmp holds the 4.5 itself, so sched1 keeps the
           state->speedScale load first while 4.5 lives longer */
        scale = state->speedScale;
        tmp = 4.5f;
        tmp *= scale;
        if (tmp < speed) {
            speed = tmp;
        }
        p->flightParams[8] = speed;
        if (p->flightParams[9] < speed - p->flightParams[7]) {
            p->flightParams[7] = p->flightParams[7] + p->flightParams[9];
        } else {
            p->flightParams[7] = speed;
        }
        if (speed - p->flightParams[7] < -p->flightParams[10]) {
            p->flightParams[7] = p->flightParams[7] - p->flightParams[10];
        } else {
            p->flightParams[7] = speed;
        }
        state->speedScale = 1.0f;
    }
    updatePlayerCraftPhysics(p, dt);
    followDist = 0.375f;
    setCameraFollowDistances(state->playerIndex, followDist, followDist, &gPlayerCraftMatrices[state->playerIndex], (p->flightParams[7] - state->speedScale * 2.25f) / (state->speedScale * 2.25f) + 1.0f, dt);
}

/* The same state, as the weapon step sees it. */
typedef struct {
    s32 playerIndex;
    u8 pad4[4];
    u16 lockTarget; /* NPC slot from findLockOnTarget, 0xFFFF for none */
    u8 padA[2];
    f32 lockPos[3]; /* the locked target's position */
} TieFire;

typedef struct {
    f32 x, y, z;
} TieVec3;


void playerTieInterceptorFireBlaster(TieFire *, u32);

void playerTieInterceptorFireBlaster(TieFire *state, u32 side) {
    u32 gun = side; /* matching trick: a copy of the argument swaps the saved registers of state and side */
    struct inner_player_struct *p;
    Mat4x3 m; /* position, forward, up, filled by computeAttachPointTransform */
    f32 dir[3];
    f32 axis[3];
    f32 quat[4];
    f32 angle;

    p = &gPlayers[state->playerIndex].inner;
    /* matching trick: the call is written out in both arms so the string address goes straight into a1 */
    if (gun & 2) {
        computeAttachPointTransform((void *)p->object, "c_d", gun & 1, m[0], NULL, 0);
    } else {
        computeAttachPointTransform((void *)p->object, "a_b", gun & 1, m[0], NULL, 0);
    }
    if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(m[0], &gTieInterceptorCockpitBlasterOffsets[(gun & 3) * 3], p);
        if (state->lockTarget != 0xFFFF) {
            dir[0] = state->lockPos[0] - m[0][0];
            dir[1] = state->lockPos[1] - m[0][1];
            dir[2] = state->lockPos[2] - m[0][2];
            normalize_vector(dir);
            angle = acosfApprox(vec3Dot(m[1], dir)) * 57.295776f;
            vec3Cross(axis, m[1], dir);
            quatFromAxisAngleSafe(quat, axis, angle * 0.8f);
            *(TieVec3 *)dir = *(TieVec3 *)m[1];
            rotateVec3ByQuat(quat, dir, m[1]);
            *(TieVec3 *)dir = *(TieVec3 *)m[2];
            rotateVec3ByQuat(quat, dir, m[2]);
        }
    }
    dispatchCueByCategory(2, p->npcSlot, m[0], gTieInterceptorShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    sndAddEmitter(0, (struct SndFVector *)m[0], (struct SndFVector *)p->frame.v.vel, 15.0f, 0.2f, 0, 0xB, 0x6E, 0x3C);
}

extern union ControllerSettings gControllerBindings[4];

void playerTieInterceptorUpdateWeapons(TieFire *state, f32 dt) {
    struct inner_player_struct *p;
    struct player_struct *players;
    f32 cooldown;
    u16 secondaryTarget[2];
    s32 fireMode;
    u16 found;
    s32 foundWide;

    p = &gPlayers[state->playerIndex].inner;
    players = gPlayers;
    if (players[p->playerIndex].inner.stateFlags.flags & 1) {
        cooldown = p->blasterTimers[0];
        if (0.0f < cooldown) {
            p->blasterTimers[0] = cooldown - dt;
        } else if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_blasters) {
            fireMode = players[state->playerIndex].inner.fire_mode;
            if (fireMode == 1) {
                p->blasterTimers[0] = cooldown + p->blasterTimers[2];
                playerTieInterceptorFireBlaster(state, p->blaster_to_fire);
                playerTieInterceptorFireBlaster(state, p->blaster_to_fire + 1);
                p->blaster_to_fire ^= 2;
            } else if (fireMode == 2) {
                p->blasterTimers[0] = (f32)((f64)cooldown + (f64)p->blasterTimers[2] * 1.5);
                playerTieInterceptorFireBlaster(state, 0);
                playerTieInterceptorFireBlaster(state, 1);
                playerTieInterceptorFireBlaster(state, 2);
                playerTieInterceptorFireBlaster(state, 3);
            } else {
                p->blasterTimers[0] = cooldown + p->blasterTimers[1];
                playerTieInterceptorFireBlaster(state, p->blaster_to_fire);
                p->blaster_to_fire = (p->blaster_to_fire + 1) & 3;
            }
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, p->object, gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asArray[14], secondaryTarget, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, p->object, p->secondaryWeaponHud, p->blaster_to_fire, secondaryTarget[0]);
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_mode) {
            p->fire_mode++;
            if ((s32)p->fire_mode >= 3) {
                p->fire_mode = 0;
            }
            p->blaster_to_fire = 0;
        }
    }
    found = findLockOnTarget(&p->frame, &state->lockPos, state->lockTarget, 8.0f, 0.992f, 12.5f);
    foundWide = found;
    secondaryTarget[0] = found;
    /* Redundant branch: both arms store the same halfword, and the target keeps it. */
    if (foundWide != 0xFFFF) {
        state->lockTarget = found;
    } else {
        state->lockTarget = foundWide;
    }
    tickCraftAnimationSlot(0, dt);
}

void playerTieInterceptorUpdateFlight(TieState *, f32);




s32 playerTieInterceptorUpdate(struct NpcContext *self, u16 msg, f32 *msgData) {
    s32 *state = (s32 *)self->ctx;
    struct inner_player_struct *p;
    s32 hasSlot;
    u16 emitterArgs[2];
    f32 *spawnArgs;

    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    switch (msg) {
    case 1:
        spawnArgs = msgData; /* the target keeps a second copy of msgData for the playerTieInterceptorInit call */
        state = rs_malloc(sizeof(TieFire) > sizeof(TieState) ? sizeof(TieFire) : sizeof(TieState), 0);
        self->ctx = state;
        p = &gPlayers[(s32)msgData[0]].inner;
        p->object = instantiateHobObjectByName("tie_inter");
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
        playerTieInterceptorInit(state, (s32)spawnArgs[0], hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gTieInterceptorCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.125f, 0.125f, 7);
        emitterArgs[0] = self->slot;
        emitterArgs[1] = p->craftType;
        spawnNpcOfType(attached3DSoundEmitterNpcHandler, emitterArgs, 1, 0x64);
        spawnNpcOfType(attachedMeshOverlayNpcHandler, &self->slot, 1, 0x64);
        return 1;
    case 12:
        p = &gPlayers[state[0]].inner;
        p->stateTimer = 2.0f;
        p->stateFlags.flags = (p->stateFlags.flags & 0xFFDF) | 0x40;
        loadPlayerStartPosition(p, p->frame.v.pos);
        playerTieInterceptorInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[state[0]].inner;
        destroySceneNpcsAndUnlink(p);
        stopPlayerRumblePattern(p);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        return 1;
    case 3:
        playerTieInterceptorUpdateFlight((TieState *)state, *(f32 *)msgData);
        playerTieInterceptorUpdateWeapons((TieFire *)state, *msgData);
        return 1;
    case 5:
        handlePlayerCraftHit(&gPlayers[state[0]].inner, msgData);
        if (*(u16 *)msgData != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)msgData);
        }
        return 1;
    case 4:
        p = &gPlayers[state[0]].inner;
        releaseMeshInstanceId(p->object);
        if (!(p->stateFlags.flags & 0x100)) {
            if (gSceneViewSlots[p->playerIndex].camera->viewMode != 3) {
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)msgData)->ctx, p->object, p->frame.v.pos, 1.0f);
                if (!(p->stateFlags.flags & 0x80)) {
                    updateCraftShadow(((struct NpcRenderMsg *)msgData)->path, ((struct NpcRenderMsg *)msgData)->ctx, (struct BankingBasis *)&p->frame, p->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)msgData, p->frame.f);
        }
        return 1;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_tie_interceptor", fake_func_800BCC38);

const u32 rodata_pad_0BC930[2] = { 0x27BDFFC8, 0xAFBF0034 };
