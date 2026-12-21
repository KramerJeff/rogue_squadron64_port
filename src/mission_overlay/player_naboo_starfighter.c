// The player's Naboo starfighter ("koelsch" model, craft type 8). playerNabooStarfighterUpdate is its NPC
// handler (message 1 spawn, 2 destroy, 3 per-frame step, 4 render, 5 hit, 12 respawn); the per-frame step is
// playerNabooStarfighterUpdateFlight (thrust and brakes to target speed, physics, follow camera, the f_trns_l/r
// flaps posed from stick X) and playerNabooStarfighterUpdateWeapons (single/linked blasters from "a_b", secondary
// weapon, lock-on). The 0x24-byte state is NabooState, then the two flap nodes and materials at words 5-8.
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
#include "main/craft_npc_spawning.h"
#include "common_types.h"
#include "hob.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/hud_targeting.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/streamed_voices_3d_audio.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/player_awing.h"
#include "mission_overlay/craft_animation_slots.h"
#include "mission_overlay/player_xwing.h"

typedef struct {
    f32 x, y, z;
} NabooVec;

f32 gNabooStarfighterShotScale[3] = { 2.0f, 2.0f, 4.0f };

struct CraftAnimEntry gNabooStarfighterCraftAnimEntries[4] = {
    { "trl", 0, 2, { 0, 0 }, 0.5f, 0.75f },
    { "trl", 1, 2, { 0, 0 }, 0.5f, 0.75f },
    { "glwa", 0, 0x11, { 0, 0 }, 4.0f, 0.8f },
    { "glwa", 1, 0x11, { 0, 0 }, 4.0f, 0.8f },
};

struct CraftAnimList gNabooStarfighterCraftAnimList = { 4, { 0, 0, 0 }, gNabooStarfighterCraftAnimEntries };

NabooVec gNabooStarfighterCockpitBlasterOffsets[2] = {
    { -0.35f, -0.07f, -1.0f },
    { 0.35f, -0.07f, -1.0f },
};

u32 D_mission_overlay_80109ACC = 0xC420CC70;
extern union ControllerSettings gControllerBindings[4];
extern f32 gButtonHoldTime[4][0x10];
s32 countTrailingZeros16(u16);

void playerNabooStarfighterInit(void *argv, s32 playerIndex, s32 flags) {
    s32 *state = argv;
    struct inner_player_struct *p = &gPlayers[playerIndex].inner;
    f32 hp;

    p->stateFlags.flags = flags;
    state[0] = playerIndex;
    p->craftType = 8;
    initPlayerCraftMovementMode(p);
    hp = 150.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        hp = 40.0f;
    }
    p->currentHealth = hp;
    p->maxHealth = hp;
    p->flightParams[28] = 0.0f;
    p->flightParams[32] = 0.0f;
    p->flightParams[20] = 0.0f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->blasterTimers[0] = 0.0f;
    p->flightParams[7] = 3.0f;
    p->flightParams[8] = 3.0f;
    p->flightParams[9] = 0.1f;
    p->flightParams[10] = 0.1f;
    p->flightParams[12] = 3.0f;
    p->flightParams[11] = 1.6f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    p->flightParams[17] = -40.0f;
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
    p->flightParams[33] = 5.0f;
    p->flightParams[34] = 40.0f;
    p->flightParams[23] = 0.1f;
    p->blasterTimers[2] = 0.32f;
    p->flightParams[24] = 0.1f;
    p->blasterTimers[1] = 0.08f;
    p->unk170[0] = 0.0f;
    p->unk170[1] = 0.08f;
    gButtonHoldTime[state[0]][countTrailingZeros16(gControllerBindings[state[0]].asStruct.thrust)] = 0.0f;
    ((u8 *)state)[4] = 0;
    *(u16 *)((u8 *)state + 6) = 0xFFFF;
    state[7] = (s32)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_l", state + 5);
    state[8] = (s32)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_r", state + 6);
}

extern f32 gStickNormalized[4][2];
void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

static inline void buildNabooSubmodelMatrix(struct meshdef0 *mat, struct meshdef0 *node, f32 angle) {
    f32 (*mtx)[3] = mat->inner.mtx;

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
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1], node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

void playerNabooStarfighterUpdateFlight(s32 *, f32);

void playerNabooStarfighterUpdateFlight(s32 *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;
    f32 followDist;
    f32 tmp;
    f32 cruiseSpeed;

    p = &gPlayers[state[0]].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        followDist = 0.375f;
        if ((gPolledControllerPads[state[0]].button & gControllerBindings[state[0]].asStruct.brakes1) && !(gPolledControllerPads[state[0]].button & gControllerBindings[state[0]].asStruct.thrust)) {
            followDist = 0.0f;
            speed -= 0.3f;
        }
        p->flightParams[21] = 60.0f;
        if (speed < 1.6875f) {
            speed = 1.6875f;
        }
        speed = speed + gButtonHoldTime[state[0]][countTrailingZeros16(gControllerBindings[state[0]].asStruct.thrust)] * 0.3f;
        tmp = gButtonHoldTime[state[0]][countTrailingZeros16(gControllerBindings[state[0]].asStruct.thrust)];
        if (followDist < tmp) {
            followDist = tmp;
        }
        /* needed to match (permuter find): 3.0 and 6.0 share tmp, which gives the 6.0 clamp $f2; cruiseSpeed is
           set once, so local-alloc moves its load next to the use and sched1 keeps it after the flightParams[7] load */
        cruiseSpeed = 3.0f;
        if (!(gPolledControllerPads[state[0]].button & gControllerBindings[state[0]].asStruct.brakes1) && !(gPolledControllerPads[state[0]].button & gControllerBindings[state[0]].asStruct.thrust) && p->flightParams[7] < (tmp = cruiseSpeed)) {
            speed += 0.3f;
            if (tmp < speed) {
                speed = tmp;
            }
        }
        tmp = 6.0f;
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
    }
    followDist = 0.375f;
    updatePlayerCraftPhysics(p, dt);
    setCameraFollowDistances(state[0], followDist, followDist, &gPlayerCraftMatrices[state[0]], (p->flightParams[7] - 1.6875f) / 4.3125f + 1.0f, dt);
    buildNabooSubmodelMatrix((struct meshdef0 *)state[7], (struct meshdef0 *)state[5], gStickNormalized[p->playerIndex][0] * 45.0f);
    buildNabooSubmodelMatrix((struct meshdef0 *)state[8], (struct meshdef0 *)state[6], gStickNormalized[p->playerIndex][0] * -45.0f);
}
typedef struct {
    s32 playerIndex;     /* 0x00 */
    u8 secondaryGun;     /* 0x04: side of the next secondary shot, flipped after each */
    u8 pad5;
    u16 lockTarget;      /* 0x06: NPC slot from findLockOnTarget, 0xFFFF for none */
    NabooVec lockPos;    /* 0x08 */
} NabooState;



void playerNabooStarfighterFireBlaster(NabooState *state, s32 side, NabooVec *muzzlePos) {
    char *attachName = "a_b"; /* matching trick: the string address goes through a local (lui into v0, not a1) */
    s32 gun = side & 1;
    struct inner_player_struct *p = &gPlayers[state->playerIndex].inner;
    Mat4x3 m; /* position, forward, up, filled by computeAttachPointTransform */
    f32 dir[3];
    f32 axis[3];
    f32 quat[4];
    f32 angle;

    computeAttachPointTransform((struct MeshInstance *)p->object, attachName, gun, m[0], 0, 0);
    if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(m[0], (f32 *)&gNabooStarfighterCockpitBlasterOffsets[gun], p);
    }
    if (state->lockTarget != 0xFFFF) {
        dir[0] = state->lockPos.x - m[0][0];
        dir[1] = state->lockPos.y - m[0][1];
        dir[2] = state->lockPos.z - m[0][2];
        normalize_vector(dir);
        angle = acosfApprox(vec3Dot(m[1], dir)) * 57.29577637f;
        vec3Cross(axis, m[1], dir);
        /* matching trick: one call per arm (merged by cross-jumping) so CSE does not carry the dir/m[1]
           addresses across the branch, while the axis address computed before it is reused */
        if (gSceneViewSlots[state->playerIndex].camera->viewMode != 3) {
            quatFromAxisAngleSafe(quat, axis, angle * 0.4f);
        } else {
            quatFromAxisAngleSafe(quat, axis, angle * 0.8f);
        }
        *(NabooVec *)dir = *(NabooVec *)m[1];
        rotateVec3ByQuat(quat, dir, m[1]);
        *(NabooVec *)dir = *(NabooVec *)m[2];
        rotateVec3ByQuat(quat, dir, m[2]);
    }
    dispatchCueByCategory(2, p->npcSlot, m[0], gNabooStarfighterShotScale, 1, 15.0f, p->blasterDamageMultiplier);
    if (muzzlePos != NULL) {
        *muzzlePos = *(NabooVec *)m[0];
    }
}

void playerNabooStarfighterUpdateWeapons(NabooState *state, f32 dt) {
    f32 muzzlePos[3];
    u16 secondaryTarget[2];
    struct inner_player_struct *p;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        if (0.0f < p->blasterTimers[0]) {
            p->blasterTimers[0] = p->blasterTimers[0] - dt;
        } else if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_blasters) {
            if (gPlayers[state->playerIndex].inner.fire_mode == 1) {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[2];
                playerNabooStarfighterFireBlaster(state, p->blaster_to_fire, NULL);
                playerNabooStarfighterFireBlaster(state, p->blaster_to_fire + 1, NULL);
                sndAddEmitter(0, (struct SndFVector *)p->frame.v.pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 0x71, 0x5A, 0x28);
            } else {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
                playerNabooStarfighterFireBlaster(state, p->blaster_to_fire, (NabooVec *)muzzlePos);
                p->blaster_to_fire ^= 1;
                sndAddEmitter(0, (struct SndFVector *)muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 0x71, 0x5A, 0x28);
            }
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[state->playerIndex].button & 0xFF) & (u8)gControllerBindings[state->playerIndex].asStruct.fire_secondary, secondaryTarget, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, (void *)p->object, p->secondaryWeaponHud, state->secondaryGun, secondaryTarget[0]);
            state->secondaryGun ^= 1;
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_mode) {
            p->blaster_to_fire = 0;
            p->fire_mode ^= 1;
        }
    }
    {
        u16 found = findLockOnTarget(&p->frame, &state->lockPos, state->lockTarget, 8.0f, 0.992f, 15.0f);
        secondaryTarget[0] = found;
        if (found != 0xFFFF) {
            state->lockTarget = found;
        } else {
            state->lockTarget = 0xFFFF;
        }
    }
    tickCraftAnimationSlot(0, dt);
}





s32 playerNabooStarfighterUpdate(struct NpcContext *self, u16 msg, u32 *msgData) {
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
        spawnArgs = (f32 *)msgData;
        state = rs_malloc(0x24, 0);
        self->ctx = state;
        p = &gPlayers[(s32)*(f32 *)msgData].inner;
        p->object = instantiateHobObjectByName("koelsch");
        p->npcSlot = self->slot;
        self->mesh = (u32)p->object;
        self->frame = p->frame.f;
        if (0.0f <= *(f32 *)msgData) {
            gPlayers[(s32)*(f32 *)msgData].npcSlot = self->slot;
            p->playerIndex = (s32)*(f32 *)msgData;
            hasSlot = 1;
        } else {
            hasSlot = 0;
        }
        loadPlayerStartPosition(p, NULL);
        playerNabooStarfighterInit(state, (s32)*spawnArgs, hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gNabooStarfighterCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.15f, 0.25f, 8);
        emitterArgs[0] = self->slot;
        emitterArgs[1] = p->craftType;
        spawnNpcOfType(attached3DSoundEmitterNpcHandler, emitterArgs, 1, 0x64);
        spawnNpcOfType(attachedMeshOverlayNpcHandler, &self->slot, 1, 0x64);
        return 1;
    case 12:
        p = &gPlayers[*state].inner;
        p->stateTimer = 2.0f;
        p->stateFlags.flags = (p->stateFlags.flags & 0xFFDF) | 0x40;
        loadPlayerStartPosition(p, p->frame.v.pos);
        playerNabooStarfighterInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[*state].inner;
        destroySceneNpcsAndUnlink(p);
        stopPlayerRumblePattern(p);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        return 1;
    case 3:
        playerNabooStarfighterUpdateFlight(state, *(f32 *)msgData);
        playerNabooStarfighterUpdateWeapons((NabooState *)state, *(f32 *)msgData);
        return 1;
    case 5:
        handlePlayerCraftHit(&gPlayers[*state].inner, msgData);
        if (*(u16 *)msgData != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)msgData);
        }
        return 1;
    case 4:
        p = &gPlayers[*state].inner;
        releaseMeshInstanceId(p->object);
        if (!(p->stateFlags.flags & 0x100)) {
            if (gSceneViewSlots[p->playerIndex].camera->viewMode != 3) {
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)msgData)->ctx, (struct MeshInstance *)p->object, p->frame.v.pos, 1.0f);
                if (!(p->stateFlags.flags & 0x80)) {
                    updateCraftShadow(((struct NpcRenderMsg *)msgData)->path, ((struct NpcRenderMsg *)msgData)->ctx, (struct BankingBasis *)&p->frame, (struct CraftShadow *)p->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)msgData, p->frame.f);
        }
        return 1;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_naboo_starfighter", fake_func_800BEBFC);

/* Garbage word in the alignment padding after the last rodata literal. */
const u32 rodata_pad_0BE650[] = { 0x93C20012 };

