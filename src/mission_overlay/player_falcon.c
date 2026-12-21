// The Millennium Falcon player craft. playerFalconUpdate is its NPC handler (msg 1 spawn, 2 teardown, 3 per-frame,
// 4 render, 5 hit, 12 respawn); msg 3 runs playerFalconUpdateFlight (throttle with the analog thrust, physics,
// camera) and playerFalconUpdateWeapons (alternating blaster pairs "a_b"/"c_d", secondary weapon, fire mode), which
// also calls playerFalconAimTurrets: the two gun turrets (yaw node + pitch node each) track their own lock targets.
// FalconState (0xC4 bytes) holds the turret nodes, their base matrices, pivots and aim angles.
#include "common.h"
#include "mission_overlay/player_awing.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"
#include "main/streamed_voices_3d_audio.h"

#include "mission_overlay/player_falcon.h"

#include "controller_settings.h"
#include "game_settings.h"
#include "player.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hob.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/hud_targeting.h"
#include "mission_overlay/craft_animation_slots.h"
#include "main/npc_cues_emitters.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "fp_asm_helpers.h"


typedef struct {
    s32 player;             /* 0x00 */
    f32 speedScale;                /* 0x04 */
    struct meshdef0 *node[4]; /* 0x08 */
    struct meshdef0 *mat[4]; /* 0x18 */
    u16 lockTarget[2];           /* 0x28 */
    Mat4x3 turretBase[2];            /* 0x2C */
    Vec3f pivot[2];             /* 0x8C */
    f32 aimYaw[2];          /* 0xA4 */
    f32 yaw[2];             /* 0xAC */
    f32 aimPitch[2];        /* 0xB4 */
    f32 pitch[2];           /* 0xBC */
} FalconState;

typedef struct {
    Mat4x3 m;
} FalconMat;

typedef struct {
    Vec3f v;
} FalconVec;

void playerFalconInitTurrets(struct inner_player_struct *, FalconState *);


void playerFalconInit(FalconState *state, s32 player, s32 flags) {
    struct inner_player_struct *p = &gPlayers[player].inner;
    f32 hp;

    p->stateFlags.flags = flags;
    state->player = player;
    p->craftType = 5;
    initPlayerCraftMovementMode(p);
    hp = 400.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        hp = 40.0f;
    }
    p->currentHealth = hp;
    p->maxHealth = hp;
    p->flightParams[7] = 3.0f;
    p->flightParams[8] = 3.0f;
    state->speedScale = 1.0f;
    p->flightParams[9] = 0.0625f;
    p->flightParams[10] = 0.03125f;
    p->flightParams[11] = 1.3f;
    p->flightParams[12] = 2.0f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    *(u32 *)&p->flightParams[28] = 0;
    *(u32 *)&p->flightParams[32] = 0;
    p->flightParams[17] = -30.0f;
    p->flightParams[18] = -45.0f;
    p->flightParams[19] = 40.0f;
    p->flightParams[21] = 60.0f;
    p->flightParams[22] = 180.0f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 2.0f;
    p->flightParams[29] = 10.0f;
    p->flightParams[30] = 60.0f;
    p->flightParams[31] = 10.0f;
    /* needed to match: the store order sets each constant's live length, which decides the float registers
       and which four (1.0, 20, 5, 0.5) lose theirs and get reloaded into $f8 next to their stores */
    p->flightParams[27] = 20.0f;
    p->flightParams[34] = 40.0f;
    *(u32 *)&p->flightParams[20] = 0;
    p->flightParams[23] = 0.1f;
    p->flightParams[24] = 0.1f;
    *(u32 *)&p->flightParams[3] = 0;
    *(u32 *)&p->flightParams[4] = 0;
    *(u32 *)&p->flightParams[5] = 0;
    p->blaster_to_fire = 0;
    p->flightParams[33] = 5.0f;
    *(u32 *)&p->blasterTimers[0] = 0;
    p->blasterTimers[1] = 0.1f;
    *(u32 *)&p->unk170[0] = 0;
    p->unk170[1] = 0.1f;
    p->blasterTimers[2] = 0.5f;
    gButtonHoldTime[state->player][countTrailingZeros16(gControllerBindings[state->player].asStruct.thrust)] = 0;
    playerFalconInitTurrets(p, state);
}

void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

void playerFalconUpdateFlight(FalconState *, f32);

void playerFalconUpdateFlight(FalconState *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;
    f32 tmp;
    f32 k;
    f32 thr;

    p = &gPlayers[state->player].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        k = 0.65625f;
        if ((gPolledControllerPads[state->player].button & gControllerBindings[state->player].asStruct.brakes1) && !(gPolledControllerPads[state->player].button & gControllerBindings[state->player].asStruct.thrust)) {
            k = 0.0f;
            speed -= 0.09375f;
        }
        tmp = state->speedScale * 2.25f;
        if (speed < tmp) {
            speed = tmp;
        }
        speed = speed + gButtonHoldTime[state->player][countTrailingZeros16(gControllerBindings[state->player].asStruct.thrust)] * 0.1875f;
        thr = gButtonHoldTime[state->player][countTrailingZeros16(gControllerBindings[state->player].asStruct.thrust)];
        if (k < thr) {
            k = thr;
        }
        if (gPolledControllerPads[state->player].button & gControllerBindings[state->player].asStruct.thrust) {
            if (getCraftAnimationSlotFlag(0) == 0) {
                setCraftAnimationSlotParams(0, 1, 0.0f);
            }
        } else if (getCraftAnimationSlotFlag(0) == 1) {
            if (getCraftAnimationSlotValue(0) == 0.0f) {
                setCraftAnimationSlotParams(0, 1, 0.5f);
            }
        }
        if (!(gPolledControllerPads[state->player].button & gControllerBindings[state->player].asStruct.brakes1) && !(gPolledControllerPads[state->player].button & gControllerBindings[state->player].asStruct.thrust) && p->flightParams[7] < 3.0f) {
            tmp = state->speedScale * 3.0f;
            speed += 0.09375f;
            if (tmp < speed) {
                speed = tmp;
            }
        }
        /* needed to match: both temporaries are set more than once, so sched1 keeps the loads in source
           order (speedScale, then 5.625), and the product shares the constant's register */
        thr = state->speedScale;
        tmp = 5.625f;
        tmp *= thr;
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
    k = 0.65625f;
    setCameraFollowDistances(state->player, k, k, &gPlayerCraftMatrices[state->player], (p->flightParams[7] - state->speedScale * 2.25f) / (state->speedScale * 3.375f) + 1.0f, dt);
}



struct CraftAnimList gFalconCraftAnimList = { 0, { 0, 0, 0 }, NULL };
char *gFalconBlasterAttachNames[] = { "a_b", "c_d" };
f32 gFalconShotScale[3] = { 2.0f, 2.0f, 4.0f };
u32 D_mission_overlay_801099AC = 0xC7C2007C;

void playerFalconFireBlasters(s32 *state, s32 pair) {
    f32 pos[12];
    Mat4x3 dir;
    char **table = gFalconBlasterAttachNames; /* separate local: sets the address load order */
    char **name = table + (u8)pair;
    struct inner_player_struct *p = &gPlayers[*state].inner;
    s32 clip;

    computeAttachPointTransform(p->object, *name, 0, pos, dir, 0);
    dispatchCueByCategory(0, p->npcSlot, pos, gFalconShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    computeAttachPointTransform(p->object, *name, 1, pos, dir, 1);
    dispatchCueByCategory(0, p->npcSlot, pos, gFalconShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    sndAddEmitter(0, (struct SndFVector *)pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 0x2F, 0x6E, 0x3C);
    clip = 0x28C;
    if (gGameSettings.currentLevel != 0xF) {
        clip = 0x133;
    }
    playSpeechClipOncePerLevel(clip, 9);
}


static inline void foldParentNodeMatrices(struct inner_player_struct *p, struct meshdef0 *node, f32 (*m)[3]) {
    struct meshdef0 *end = (struct meshdef0 *)p->object->meshdef0;
    struct meshdef0 *parent = node;
    FalconMat tmp;

    setMat34Identity(m);
    for (parent = parent->inner.parent; parent != NULL && parent != end; parent = parent->inner.parent) {
        tmp = *(FalconMat *)m;
        mat3x4Multiply(parent->inner.mtx, tmp.m, m);
    }
}

void playerFalconInitTurrets(struct inner_player_struct *p, FalconState *s) {
    f32 zero;

    s->mat[0] = (struct meshdef0 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "top_trns", (s->node[0] = 0, (s32 *)&s->node[0]));
    s->mat[1] = (struct meshdef0 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "rohr_t_1", (s->node[1] = 0, (s32 *)&s->node[1]));
    s->mat[2] = (struct meshdef0 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "top_tr_2", (s->node[2] = 0, (s32 *)&s->node[2]));
    s->mat[3] = (struct meshdef0 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "rohr_t_2", (s->node[3] = 0, (s32 *)&s->node[3]));

    foldParentNodeMatrices(p, s->mat[0], s->turretBase[0]);
    foldParentNodeMatrices(p, s->mat[2], s->turretBase[1]);

    if (s->node[0]->flags & 1) {
        *(FalconVec *)s->pivot[0] = *(FalconVec *)s->node[0]->somevector0;
    } else {
        zero = 0.0f;
        s->pivot[0][2] = zero;
        s->pivot[0][1] = zero;
        s->pivot[0][0] = zero;
    }
    if (s->node[2]->flags & 1) {
        *(FalconVec *)s->pivot[1] = *(FalconVec *)s->node[2]->somevector0;
    } else {
        zero = 0.0f;
        s->pivot[1][2] = zero;
        s->pivot[1][1] = zero;
        s->pivot[1][0] = zero;
    }
    zero = 0.0f;
    s->lockTarget[1] = 0xFFFF;
    s->lockTarget[0] = 0xFFFF;
    s->yaw[1] = zero;
    s->yaw[0] = zero;
    s->aimYaw[1] = zero;
    s->aimYaw[0] = zero;
    s->pitch[1] = zero;
    s->pitch[0] = zero;
    s->aimPitch[1] = zero;
    s->aimPitch[0] = zero;
}

void mat3x3InverseInto(Mat4x3, Mat4x3);
f32 acosfApprox(f32);
void rotateMat34Y(Mat4x3, f32);

/* inlined copy of playerFalconStepTurretAngle (defined at the end of the file). The step goes through `step`
   with one shared `angle += step` after the arms: the arms then end in different multiplies, jump2 cannot cross-jump
   them with the fall-through arm and merges them in +70/-70 pairs, as in the target (build-check fork form) */
static inline f32 stepFalconAngle(f32 angle, f32 target, f32 dt) {
    f32 d = target - angle;
    f32 step;

    if (fabsfAsm(d) > 0.35f) {
        if (angle < target) {
            if (d > 180.0f) {
                step = dt * -70.0f;
            } else {
                step = dt * 70.0f;
            }
        } else {
            if (angle - target > 180.0f) {
                step = dt * 70.0f;
            } else {
                step = dt * -70.0f;
            }
        }
        angle += step;
        if (angle < 0.0f) {
            angle += 360.0f;
        } else if (360.0f < angle) {
            angle -= 360.0f;
        }
    } else {
        angle = target;
    }
    return angle;
}

static inline void buildFalconSubmodelMatrix(struct meshdef0 *mat, struct meshdef0 *node, f32 angle, s32 axis) {
    f32 (*mtx)[3] = mat->inner.mtx;

    setMat34Identity(mtx);
    if (node->flags & 1) {
        translateMat34(mtx, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
    }
    if (node->flags & 2) {
        applyScaleToMat3x4(mtx, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
    }
    if (node->flags & 4) {
        rotateMat34ByQuat(mtx, node->somequat0);
    }
    if (axis) {
        rotateMat34Y(mtx, angle);
    } else {
        rotateMat34X(mtx, angle);
    }
    if ((node->flags & 9) == 9) {
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1], node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

void playerFalconAimTurrets(struct inner_player_struct *, FalconState *, f32);

void playerFalconAimTurrets(struct inner_player_struct *p, FalconState *s, f32 dt) {
    f32 targetPos[3];
    f32 localPos[3];
    f32 dir[3];
    Mat4x3 turretMtx;
    Mat4x3 invMtx;
    u32 i;
    u16 lockId;
    f32 dirY;
    f32 horizLen;

    for (i = 0; i < 2; i++) {
        lockId = acquireLockOnTarget((struct LockFrame *)&p->frame, (struct LockV3 *)targetPos, s->lockTarget[i], 18.0f, 0.89f, 12.5f, i + 1);
        if (lockId != 0xFFFF) {
            s->lockTarget[i] = lockId;
            mat3x4Multiply(p->object->meshdef0[0].mtx, s->turretBase[i], turretMtx);
            mat3x3InverseInto(invMtx, turretMtx);
            transformVec3ByMat34(invMtx, targetPos, localPos);
            dir[0] = localPos[0] - s->pivot[i][0];
            dir[1] = localPos[1] - s->pivot[i][1];
            dir[2] = localPos[2] - s->pivot[i][2];
            normalize_vector(dir);
            dirY = dir[1];
            dir[1] = 0.0f;
            horizLen = normalize_vector(dir);
            s->aimYaw[i] = acosfApprox(dir[2]) * 57.29577637f;
            if (dir[0] < 0.0f) {
                s->aimYaw[i] = 360.0f - s->aimYaw[i];
            }
            if ((dirY < 0.0f && i == 0) || (0.0f < dirY && i == 1)) {
                s->aimPitch[i] = acosfApprox(horizLen) * 57.29577637f;
            } else {
                s->aimPitch[i] = 0.0f;
            }
        } else {
            s->aimYaw[i] = 0.0f;
            s->aimPitch[i] = 0.0f;
        }
        s->yaw[i] = stepFalconAngle(s->yaw[i], s->aimYaw[i], dt);
        s->pitch[i] = stepFalconAngle(s->pitch[i], s->aimPitch[i], dt);
    }
    buildFalconSubmodelMatrix(s->mat[0], s->node[0], s->yaw[0], 1);
    buildFalconSubmodelMatrix(s->mat[1], s->node[1], s->pitch[0], 0);
    buildFalconSubmodelMatrix(s->mat[2], s->node[2], s->yaw[1], 1);
    buildFalconSubmodelMatrix(s->mat[3], s->node[3], -s->pitch[1], 0);
}


void playerFalconUpdateWeapons(s32 *state, f32 dt) {
    u16 hudTarget[2];
    struct inner_player_struct *p;

    p = &gPlayers[*state].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        if (0.0f < p->blasterTimers[0]) {
            p->blasterTimers[0] = p->blasterTimers[0] - dt;
        } else if (gPolledControllerPads[*state].button & gControllerBindings[*state].asStruct.fire_blasters) {
            p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
            playerFalconFireBlasters(state, (u8)p->blaster_to_fire);
            p->blaster_to_fire ^= 1;
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[*state].button & 0xFF) & (u8)gControllerBindings[*state].asStruct.fire_secondary, hudTarget, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, (void *)p->object, p->secondaryWeaponHud, p->blaster_to_fire, hudTarget[0]);
        }
        if (gPolledControllerPads[*state].button & gControllerBindings[*state].asStruct.fire_mode) {
            p->blaster_to_fire = 0;
            p->fire_mode = (p->fire_mode + 1) & 3;
        }
    }
    playerFalconAimTurrets(p, (FalconState *)state, dt);
    tickCraftAnimationSlot(0, dt);
}


void playerFalconInit(FalconState *, s32, s32);

s32 playerFalconUpdate(struct NpcContext *self, u16 msg, u32 *msgData) {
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
        spawnArgs = (f32 *)msgData; /* the target keeps a second copy of msgData for the playerFalconInit call */
        state = rs_malloc(sizeof(FalconState), 0);
        self->ctx = state;
        p = &gPlayers[(s32)*(f32 *)msgData].inner;
        p->object = instantiateHobObjectByName("falcon");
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
        playerFalconInit((FalconState *)state, (s32)*spawnArgs, hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gFalconCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.6125f, 0.6125f, 5);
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
        playerFalconInit((FalconState *)state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[*state].inner;
        destroySceneNpcsAndUnlink(p);
        stopPlayerRumblePattern(p);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        return 1;
    case 3:
        playerFalconUpdateFlight((FalconState *)state, *(f32 *)msgData);
        playerFalconUpdateWeapons(state, *(f32 *)msgData);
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

f32 playerFalconStepTurretAngle(f32 angle, f32 target, f32 dt) {
    f32 d = target - angle;

    if (fabsfAsm(d) > 0.35f) {
        angle += dt * (angle < target ? (d > 180.0f ? -70.0f : 70.0f) : (angle - target > 180.0f ? 70.0f : -70.0f));
        if (angle < 0.0f) {
            angle += 360.0f;
        } else if (360.0f < angle) {
            angle -= 360.0f;
        }
    } else {
        angle = target;
    }
    return angle;
}

// Garbage words in the rodata alignment padding after the last literal of this file.
const u32 rodata_pad_0BAFF0[2] = {
    0x03A0F021,
    0x24040014,
};
