// The Y-wing player craft. playerYwingUpdate is its NPC handler (msg 1 spawn, 12 respawn, 2 destroy, 3 tick,
// 4 draw, 5 hit) with YwingState as per-craft state. The tick runs playerYwingUpdateFlight (throttle, physics,
// camera) and playerYwingUpdateWeapons: blasters from the "a" attach points (playerYwingFireBlaster, also
// inlined), two secondary weapon HUD instances (fire_secondary and special), the fire-mode toggle, then
// playerYwingAimTurret, which locks on from the "scnd" mount and turns the "tpgn_trn" top turret.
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
#include "hob.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/npc_cues_emitters.h"
#include "main/craft_npc_spawning.h"
#include "main/streamed_voices_3d_audio.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/player_awing.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/hud_targeting.h"
#include "mission_overlay/craft_animation_slots.h"

typedef struct {
    f32 x, y, z;
} EffectCueVec;

f32 gYwingShotScale[3] = { 1.2f, 1.2f, 1.8f };

struct CraftAnimEntry gYwingCraftAnimEntries[2] = {
    { "glwa", 0, 0x11, { 0, 0 }, 6.0f, 0.6f },
    { "glwa", 1, 0x11, { 0, 0 }, 6.0f, 0.6f },
};

struct CraftAnimList gYwingCraftAnimList = { 2, { 0, 0, 0 }, gYwingCraftAnimEntries };

EffectCueVec gYwingCockpitBlasterOffsets[2] = {
    { -0.1f, 0.0f, -0.3f },
    { 0.1f, 0.0f, -0.3f },
};

f32 gYwingUnitX[3] = { 1.0f, 0.0f, 0.0f };
f32 gYwingCockpitSecondaryMountOffset[3] = { 0.0f, -0.1f, -1.2f };
u32 D_mission_overlay_80109914[3] = { 0xC420CC6C, 0xC7C2007C, 0x4602003C };

typedef struct {
    s32 playerIndex;        /* 0x00 */
    u16 lockTarget;          /* 0x04 */
    u16 pad06;               /* 0x06 */
    f32 targetTurretYaw;      /* 0x08 */
    f32 turretYaw;            /* 0x0C: eased toward targetTurretYaw at 15 deg/s */
    struct meshdef0 *turretNode; /* 0x10: "tpgn_trn" */
    u8 *turret;              /* 0x14 */
} YwingState;



void playerYwingInit(YwingState *state, s32 playerIndex, s32 flags) {
    struct inner_player_struct *p = &gPlayers[playerIndex].inner;
    f32 hp;

    p->stateFlags.flags = flags;
    state->playerIndex = playerIndex;
    p->craftType = 1;
    initPlayerCraftMovementMode(p);
    hp = 350.0f;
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
    p->flightParams[9] = 0.025f;
    p->flightParams[7] = 2.25f;
    p->flightParams[8] = 2.25f;
    p->flightParams[10] = 0.1125000045f;
    p->flightParams[11] = 1.3f;
    p->flightParams[12] = 2.0f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    p->flightParams[17] = -40.0f;
    p->flightParams[18] = -35.0f;
    p->flightParams[19] = 60.0f;
    p->flightParams[21] = 60.0f;
    p->flightParams[22] = 180.0f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 2.0f;
    p->flightParams[27] = 10.0f;
    p->flightParams[29] = 5.0f;
    p->flightParams[30] = 40.0f;
    p->flightParams[31] = 5.0f;
    p->flightParams[33] = 5.0f;
    p->flightParams[34] = 40.0f;
    // matching trick: the two 0.25f stores are kept apart so the constant's longer live range gives it $f12
    p->blasterTimers[1] = 0.25f;
    p->flightParams[23] = 0.1f;
    p->flightParams[24] = 0.15f;
    p->blasterTimers[2] = 0.5f;
    p->unk170[0] = 0.0f;
    p->unk170[1] = 0.25f;
    state->lockTarget = 0xFFFF;
    state->targetTurretYaw = 0.0f;
    state->turretYaw = 0.0f;
    state->turret = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "tpgn_trn", (state->turretNode = 0, (s32 *)&state->turretNode));
}

void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

void playerYwingUpdateFlight(YwingState *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        if ((gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) &&
            !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust)) {
            speed -= 0.1125000045f;
        }
        if (speed < 1.6875f) {
            speed = 1.6875f;
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust) {
            speed += 0.075f;
            if (!getCraftAnimationSlotFlag(0)) {
                setCraftAnimationSlotParams(0, 1, 0.0f);
            }
        } else if (getCraftAnimationSlotFlag(0) == 1) {
            if (getCraftAnimationSlotValue(0) == 0.0f) {
                setCraftAnimationSlotParams(0, 1, 0.5f);
            }
        }
        if (3.375f < speed) {
            speed = 3.375f;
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
    updatePlayerCraftPhysics(p, dt);
    {
        // matching trick: the named local makes the 1.0f literal load come before the playerIdx load
        f32 one = 1.0f;
        setCameraFollowDistances(state->playerIndex, 0.28125f, 0.28125f, &gPlayerCraftMatrices[state->playerIndex], one, dt);
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/player_ywing", strYwingBlasterAttach);


static inline void poseYwingNode(u8 *obj, struct meshdef0 *node, f32 pitch, f32 yaw) {
    f32 (*mtx)[3] = ((struct meshdef0_inner *)obj)->mtx;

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
    rotateMat34X(mtx, pitch);
    rotateMat34Y(mtx, yaw);
    if ((node->flags & 9) == 9) {
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

void playerYwingAimTurret(struct inner_player_struct *p, YwingState *state, f32 dt) {
    f32 craftMtx[4][3];
    f32 invMtx[4][3];
    Vec3f toTarget;
    Vec3f lockPos;
    Vec3f localMount;
    f32 mountMtx[4][3];
    u16 lock;
    f32 targetY;
    f32 horizLen;
    f32 turretPitch;

    lock = findLockOnTarget(&p->frame, lockPos, state->lockTarget, 11.0f, 0.965f, 10.0f);
    if (lock != 0xFFFF) {
        state->lockTarget = lock;
        buildMat34FromFrame(craftMtx, p->frame.m, 1.0f);
        mat3x3InverseInto(invMtx, craftMtx);
        computeAttachPointTransform((struct MeshInstance *)p->object, "scnd", 0, mountMtx[0], 0, 0);
        if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
            accumulateVectorInObjectFrame(mountMtx[0], gYwingCockpitSecondaryMountOffset, p);
        }
        transformVec3ByMat34(invMtx, lockPos, toTarget);
        transformVec3ByMat34(invMtx, mountMtx[0], localMount);
        toTarget[0] -= localMount[0];
        toTarget[1] -= localMount[1];
        toTarget[2] -= localMount[2];
        normalize_vector(toTarget);
        targetY = toTarget[1];
        toTarget[1] = 0.0f;
        horizLen = normalize_vector(toTarget);
        state->targetTurretYaw = asinfApprox(vec3Dot(toTarget, gYwingUnitX)) * 57.29577637f;
        if (targetY < 0.0f) {
            turretPitch = acosfApprox(horizLen) * 57.29577637f;
            if (22.5f < turretPitch) {
                turretPitch = 22.5f;
            }
        } else {
            turretPitch = 0.0f;
        }
    } else {
        state->targetTurretYaw = 0.0f;
        turretPitch = 0.0f;
    }
    if (state->turretYaw < state->targetTurretYaw) {
        state->turretYaw = state->turretYaw + dt * 15.0f;
        if (state->targetTurretYaw < state->turretYaw) {
            state->turretYaw = state->targetTurretYaw;
        }
    } else {
        state->turretYaw = state->turretYaw - dt * 15.0f;
        if (state->turretYaw < state->targetTurretYaw) {
            state->turretYaw = state->targetTurretYaw;
        }
    }
    poseYwingNode(state->turret, state->turretNode, turretPitch, state->turretYaw);
}


extern char strYwingBlasterAttach[];

/* Texture-space scratch for computeAttachPointTransform; only the first vector is used here. */
typedef struct {
    EffectCueVec v;
    u8 pad[0x20];
} EffectCueScratch;

/* Body of playerYwingFireBlaster, inlined three times into playerYwingUpdateWeapons. The scratch struct
   belongs to the caller (in the target it sits between the caller's other locals). The `name` temporary
   (load order) is needed to match. */
static inline void fireYwingBlasterInline(s32 *playerIndex, s32 side, EffectCueVec *muzzleOut, EffectCueScratch *scratch) {
    s32 sideBit;
    struct inner_player_struct *p;
    char *name = strYwingBlasterAttach;

    sideBit = side & 1;
    p = &gPlayers[*playerIndex].inner;
    computeAttachPointTransform((struct MeshInstance *)p->object, (char *)name, sideBit, &scratch->v.x, 0, 0);
    if (gSceneViewSlots[*playerIndex].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(&scratch->v.x, &gYwingCockpitBlasterOffsets[sideBit].x, p);
    }
    dispatchCueByCategory(0, p->npcSlot, (f32 *)&scratch->v, gYwingShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    *muzzleOut = scratch->v;
}

void playerYwingUpdateWeapons(YwingState *state, f32 dt) {
    EffectCueVec muzzlePos;
    EffectCueScratch scratch; // matching trick: caller-owned scratch puts out at sp+0x68, after it
    union {
        u32 word; // matching trick: the u32 member makes the slot SImode (no 8-byte rounding), so the spill lands at sp+0x6C
        u16 half[2];
    } out;
    f32 *ctx;
    struct inner_player_struct *p;

    p = &gPlayers[state->playerIndex].inner;
    ctx = (f32 *)getNpcContextByIndex(gPlayers[p->playerIndex].inner.cockpitNpcSlot)->ctx;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        if (0.0f < p->blasterTimers[0]) {
            p->blasterTimers[0] = p->blasterTimers[0] - dt;
        } else if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_blasters) {
            if (gPlayers[state->playerIndex].inner.fire_mode == 1) {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[2];
                fireYwingBlasterInline(&state->playerIndex, p->blaster_to_fire, &muzzlePos, &scratch);
                fireYwingBlasterInline(&state->playerIndex, p->blaster_to_fire + 1, &muzzlePos, &scratch);
                p->blaster_to_fire ^= 2;
            } else {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
                fireYwingBlasterInline(&state->playerIndex, p->blaster_to_fire, &muzzlePos, &scratch);
                p->blaster_to_fire = (p->blaster_to_fire + 1) & 1;
            }
            sndAddEmitter(0, (struct SndFVector *)&muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[state->playerIndex].button & 0xFF) & (u8)gControllerBindings[state->playerIndex].asStruct.fire_secondary, &out.half[0], p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, (void *)p->object, p->secondaryWeaponHud, p->blaster_to_fire, out.half[0]);
            if (gSceneViewSlots[p->playerIndex].camera->viewMode == 3) {
                setCockpitNpcTimer(ctx, 2.0f);
            }
        }
        if (updateSecondaryWeaponFireState(1, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[state->playerIndex].button & 0xFF) & (u8)gControllerBindings[state->playerIndex].asStruct.special, &out.half[0], p->npcSlot)) {
            fireSecondaryWeapon(1, p->npcSlot, p->frame.f, (void *)p->object, 1, p->blaster_to_fire, out.half[0]);
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_mode) {
            p->blaster_to_fire = 0;
            p->fire_mode ^= 1;
        }
    }
    playerYwingAimTurret(p, state, dt);
    tickCraftAnimationSlot(0, dt);
}


void playerYwingUpdateWeapons(YwingState *, f32);

s32 playerYwingUpdate(struct NpcContext *self, u16 msg, u32 *arg) {
    YwingState *state = (YwingState *)self->ctx;
    struct inner_player_struct *p;
    s32 hasSlot;
    u16 emitterArgs[2];
    f32 *spawnArgs;

    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    switch (msg) {
    case 1:
        spawnArgs = (f32 *)arg;
        state = rs_malloc(sizeof(*state), 0);
        self->ctx = (void *)state;
        p = &gPlayers[(s32)*(f32 *)arg].inner;
        p->object = instantiateHobObjectByName("ywing");
        p->npcSlot = self->slot;
        self->mesh = (u32)p->object;
        self->frame = p->frame.f;
        if (0.0f <= *(f32 *)arg) {
            gPlayers[(s32)*(f32 *)arg].npcSlot = self->slot;
            p->playerIndex = (s32)*(f32 *)arg;
            hasSlot = 1;
        } else {
            hasSlot = 0;
        }
        loadPlayerStartPosition(p, NULL);
        playerYwingInit(state, (s32)*spawnArgs, hasSlot);
        configurePlayerSecondaryWeaponHud(1, 1, 0xFF, 0);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gYwingCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.15f, 0.3f, 3);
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
        playerYwingInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[state->playerIndex].inner;
        stopPlayerRumblePattern(p);
        destroySceneNpcsAndUnlink(p);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        return 1;
    case 3:
        playerYwingUpdateFlight(state, *(f32 *)arg);
        playerYwingUpdateWeapons(state, *(f32 *)arg);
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
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)arg)->ctx, (struct MeshInstance *)p->object, p->frame.v.pos, 1.0f);
                if (!(p->stateFlags.flags & 0x80)) {
                    updateCraftShadow(((struct NpcRenderMsg *)arg)->path, ((struct NpcRenderMsg *)arg)->ctx, (struct BankingBasis *)&p->frame, (struct CraftShadow *)p->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)arg, p->frame.f);
        }
        return 1;
    }
    return 1;
}

/* Out-of-line twin of fireYwingBlasterInline (the target's copy keeps the scratch struct in its own frame).
   The unused pad (stack size) and the `name` temporary (load order) are needed to match. */
void playerYwingFireBlaster(s32 *playerIndex, s32 side, EffectCueVec *muzzleOut) {
    EffectCueScratch scratch;
    s32 sideBit;
    struct inner_player_struct *p;
    char *name = strYwingBlasterAttach;

    sideBit = side & 1;
    p = &gPlayers[*playerIndex].inner;
    computeAttachPointTransform((struct MeshInstance *)p->object, (char *)name, sideBit, &scratch.v.x, 0, 0);
    if (gSceneViewSlots[*playerIndex].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(&scratch.v.x, &gYwingCockpitBlasterOffsets[sideBit].x, p);
    }
    dispatchCueByCategory(0, p->npcSlot, (f32 *)&scratch.v, gYwingShotScale, 1, 12.5f, p->blasterDamageMultiplier);
    *muzzleOut = scratch.v;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_ywing", fake_func_800B89F4);

const u32 rodata_pad_0B81D0[] = { 0, 0x27BDFFC8 };
