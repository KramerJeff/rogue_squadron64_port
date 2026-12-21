// The V-wing player craft. playerVwingUpdate is its NPC handler (msg 1 spawn, 2 teardown, 3 per-frame, 4 render,
// 5 hit, 12 respawn); msg 3 runs playerVwingUpdateFlight (throttle, 12 s boost on the special button, physics,
// camera, wing nodes posed from the stick) and playerVwingUpdateWeapons (blasters with a rapid-fire spiral mode
// and heat/overheat, secondary weapon, lock-on). VwingState is the craft's per-player state (0x30 bytes).
#include "common.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"
#include "main/streamed_voices_3d_audio.h"

#include "PR/ultratypes.h"

#include "controller_settings.h"
#include "game_settings.h"
#include "player.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "PR/os.h"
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

void playerVwingInit(s32 *, s32, s32);

typedef struct {
    f32 x, y, z;
} VwingVec;

f32 gVwingShotScale[3] = { 1.0f, 1.0f, 2.0f };

struct CraftAnimEntry gVwingCraftAnimEntries[4] = {
    { "trl", 0, 3, { 0, 0 }, 0.8f, 0.5f },
    { "trl", 1, 3, { 0, 0 }, 0.8f, 0.5f },
    { "glwa", 0, 0x11, { 0, 0 }, 4.0f, 0.8f },
    { "glwa", 1, 0x11, { 0, 0 }, 4.0f, 0.8f },
};

struct CraftAnimList gVwingCraftAnimList = { 4, { 0, 0, 0 }, gVwingCraftAnimEntries };

VwingVec gVwingCockpitBlasterOffsets[2] = {
    { -0.55f, -0.07f, -1.0f },
    { 0.55f, -0.07f, -1.0f },
};

u32 D_mission_overlay_8010998C = 0x46020002;

struct VwingState {
    s32 slot;
    struct meshdef0 *node[2]; /* 0x04 */
    u8 *obj[2];               /* 0x0C */
    f32 spiralAngle; /* 0x14 */
    f32 heat;  /* 0x18 */
    u8 overheated;
    u8 triggerLocked;
    u8 shotCount; /* 0x1E */
    u8 pad1F;
    u16 lockTarget;
    u16 pad22;
    VwingVec lockPos;
};

void playerVwingInit(s32 *state, s32 player, s32 flags) {
    struct VwingState *st = (struct VwingState *)state;
    struct inner_player_struct *p = &gPlayers[player].inner;
    f32 hp;

    p->stateFlags.flags = flags;
    state[0] = player;
    p->craftType = 3;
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
    p->flightParams[9] = 0.14999999f;
    p->flightParams[7] = 3.0f;
    p->flightParams[8] = 3.0f;
    p->flightParams[10] = 0.33333334f;
    p->flightParams[11] = 1.6f;
    p->flightParams[12] = 1.5f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 20.0f;
    p->flightParams[17] = -40.0f;
    p->flightParams[18] = -45.0f;
    p->flightParams[19] = 50.0f;
    p->flightParams[21] = 45.0f;
    p->flightParams[22] = 75.0f;
    p->flightParams[27] = 20.0f;
    p->flightParams[29] = 10.0f;
    p->flightParams[31] = 10.0f;
    p->flightParams[34] = 50.0f;
    p->flightParams[23] = 0.25f;
    p->flightParams[24] = 0.25f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 1.75f;
    // matching trick: the two 0.2f stores are placed apart (here and after unk170[0]) so the constant's live
    // range gives it $f10 and the last store is not hoisted
    p->blasterTimers[1] = 0.2f;
    p->flightParams[30] = 60.0f;
    p->flightParams[33] = 5.0f;
    p->blasterTimers[2] = 0.05f;
    st->heat = 0.0f;
    st->overheated = 0;
    st->triggerLocked = 0;
    p->unk170[0] = 0.0f;
    p->unk170[1] = 0.2f;
    p->unk190 = 0;
    st->obj[0] = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_l", (st->node[0] = 0, (s32 *)&st->node[0]));
    st->obj[1] = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_r", (st->node[1] = 0, (s32 *)&st->node[1]));
    st->lockTarget = 0xFFFF;
}


f32 acosfApprox(f32);
s32 dispatchCueByCategory(s32, u16, f32 *, f32 *, s32, f32, f32);

extern f32 gStickNormalized[4][2];
extern union ControllerSettings gControllerBindings[4];
void startPlayerRumblePattern(struct inner_player_struct *, s32);
void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

static inline void poseVwingNode(u8 *obj, struct meshdef0 *node, f32 angle) {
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
    rotateMat34X(mtx, angle);
    if ((node->flags & 9) == 9) {
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

#define VW_BUTTON(st) (gPolledControllerPads[(st)->slot].button)
#define VW_CTRL(st) (gControllerBindings[(st)->slot].asStruct)
#define VW_BOOST(p) (*(f32 *)&(p)->unk190)

void playerVwingUpdateFlight(struct VwingState *st, f32 dt) {
    VwingVec soundPos;
    VwingVec soundDir;
    VwingVec craftAxis;
    VwingVec down;
    struct inner_player_struct *p;
    f32 targetSpeed;
    f32 *m;
    f32 one;

    p = &gPlayers[st->slot].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        targetSpeed = p->flightParams[8]; // before the reads: the target loads it between the first read and its store
        // through the matrix address: the target folds gPlayers+0x250 into one base for the three reads
        craftAxis.x = (&gPlayers[p->playerIndex].inner.craftMatrix)->m[0][0];
        craftAxis.y = (&gPlayers[p->playerIndex].inner.craftMatrix)->m[1][0];
        craftAxis.z = (&gPlayers[p->playerIndex].inner.craftMatrix)->m[2][0];
        down.x = 0.0f;
        down.y = -1.0f;
        down.z = 0.0f;
        vec3Dot(&craftAxis.x, &down.x);
        if ((VW_BUTTON(st) & VW_CTRL(st).brakes1) && !(VW_BUTTON(st) & VW_CTRL(st).thrust) && VW_BOOST(p) == 0.0f) {
            targetSpeed -= 1.0f;
            p->flightParams[19] = 90.0f;
        } else {
            p->flightParams[19] = 50.0f;
        }
        if (0.0f < VW_BOOST(p)) {
            p->flightParams[19] = 30.0f;
        }
        if (targetSpeed < 2.25f) {
            targetSpeed = 2.25f;
        }
        if (VW_BUTTON(st) & VW_CTRL(st).thrust) {
            if (!(VW_BUTTON(st) & VW_CTRL(st).brakes1) && VW_BOOST(p) == 0.0f) {
                targetSpeed += 0.45f;
            }
        }
        if ((VW_BUTTON(st) & VW_CTRL(st).thrust) && VW_BOOST(p) == 0.0f) {
            if (!getCraftAnimationSlotFlag(0)) {
                setCraftAnimationSlotParams(0, 1, 0.0f);
            }
        } else if (getCraftAnimationSlotFlag(0) == 1) {
            if (getCraftAnimationSlotValue(0) == 0.0f) {
                setCraftAnimationSlotParams(0, 1, 0.5f);
            }
        }
        if (!(VW_BUTTON(st) & VW_CTRL(st).brakes1) && !(VW_BUTTON(st) & VW_CTRL(st).thrust) && p->flightParams[7] < 3.0f &&
            VW_BOOST(p) == 0.0f) {
            targetSpeed += 1.0f;
            if (3.0f < targetSpeed) {
                targetSpeed = 3.0f;
            }
        }
        if (4.5f < targetSpeed) {
            targetSpeed = 4.5f;
        }
        if (0.0f < VW_BOOST(p)) {
            if (6.0f < VW_BOOST(p)) {
                targetSpeed = 6.0f;
            } else if (3.0f < targetSpeed) {
                targetSpeed = 3.0f;
            }
            VW_BOOST(p) = VW_BOOST(p) - dt;
            if (VW_BOOST(p) < 0.0f) {
                VW_BOOST(p) = 0.0f;
            }
            if (VW_BUTTON(st) & VW_CTRL(st).special) {
                playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x130 : 0x214, 9);
            }
        } else if (VW_BUTTON(st) & VW_CTRL(st).special) {
            VW_BOOST(p) = 12.0f;
            m = (f32 *)gPlayerCraftMatrices[st->slot].mtx.m; // loaded before the soundDir stores (load order)
            soundDir.x = 0.0f;
            soundDir.y = 0.0f;
            soundDir.z = -1.0f;
            transformVec3ByMat34((f32 (*)[3])m, &soundDir.x, &soundPos.x);
            soundDir.x = m[2];
            soundDir.y = m[5];
            soundDir.z = m[8];
            sndAddEmitter(0, (struct SndFVector *)&soundPos, (struct SndFVector *)&soundDir, 20.0f, 0.0f, 0, 0x25, 0x78, 0);
            m = (f32 *)gPlayerCraftMatrices[st->slot].mtx.m;
            soundDir.x = 0.0f;
            soundDir.y = 0.0f;
            soundDir.z = -1.0f;
            transformVec3ByMat34((f32 (*)[3])m, &soundDir.x, &soundPos.x);
            soundDir.x = m[2];
            soundDir.y = m[5];
            soundDir.z = m[8];
            sndAddEmitter(0, (struct SndFVector *)&soundPos, (struct SndFVector *)&soundDir, 20.0f, 0.0f, 0, 0x25, 0x78, 0);
            playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x12B : 0x20F, 9);
            startPlayerRumblePattern(p, 8);
            setCraftAnimationSlotParams(0, 2, 10.799999f);
        }
        p->flightParams[8] = targetSpeed;
        if (p->flightParams[9] < targetSpeed - p->flightParams[7]) {
            p->flightParams[7] = p->flightParams[7] + p->flightParams[9];
        } else {
            p->flightParams[7] = targetSpeed;
        }
        if (targetSpeed - p->flightParams[7] < -p->flightParams[10]) {
            p->flightParams[7] = p->flightParams[7] - p->flightParams[10];
        } else {
            p->flightParams[7] = targetSpeed;
        }
    }
    // set before the call: reload rematerialises the 1.0 after sched1, so it is loaded before st->slot as in the target
    one = 1.0f;
    updatePlayerCraftPhysics(p, dt);
    {
        union { f32 f; u32 i; } s; // matching trick: the union makes gcc build 0.375f with lui in a GPR, not a rodata load
        s.f = 0.375f;
        setCameraFollowDistances(st->slot, s.f, s.f, &gPlayerCraftMatrices[st->slot], one, dt);
    }
    poseVwingNode(st->obj[0], st->node[0], gStickNormalized[p->playerIndex][0] * 45.0f);
    poseVwingNode(st->obj[1], st->node[1], gStickNormalized[p->playerIndex][0] * -45.0f);
}

void playerVwingFireBlaster(struct VwingState *st, s32 side, f32 spiralAngle, u8 cueFlagArg, VwingVec *outPos) {
    struct { VwingVec v[4]; } muzzle;
    VwingVec spiralOffset;
    f32 quat[4];
    struct { VwingVec v; f32 w; } toTarget;
    struct { VwingVec v; f32 w; } turnAxis;
    u8 cueFlag;
    f32 turnAngle;
    f32 scale;
    s32 muzzleIndex;
    struct inner_player_struct *p;
    char *name = "a_b"; // matching trick: the named temporary sets the string address load order

    muzzleIndex = side & 1;
    cueFlag = cueFlagArg;
    p = &gPlayers[st->slot].inner;
    computeAttachPointTransform((struct MeshInstance *)p->object, (char *)name, muzzleIndex, &muzzle.v[0].x, 0, 0);
    if (gSceneViewSlots[st->slot].camera->viewMode == 3) {
        accumulateVectorInObjectFrame(&muzzle.v[0].x, &gVwingCockpitBlasterOffsets[muzzleIndex].x, p);
    }
    if (gPlayers[st->slot].inner.fire_mode == 1) {
        quatFromAxisAngle(quat, &muzzle.v[1].x, spiralAngle);
        rotateVec3ByQuat(quat, &muzzle.v[2].x, &spiralOffset.x);
        muzzle.v[0].x += spiralOffset.x * 0.015f;
        muzzle.v[0].y += spiralOffset.y * 0.015f;
        muzzle.v[0].z += spiralOffset.z * 0.015f;
        if (gSceneViewSlots[st->slot].camera->viewMode != 3) {
            goto done;
        }
    }
    if (st->lockTarget != 0xFFFF) {
        f32 *axis; // matching trick: keeps &turnAxis in a saved register across the scale branches
        toTarget.v.x = st->lockPos.x - muzzle.v[0].x;
        toTarget.v.y = st->lockPos.y - muzzle.v[0].y;
        toTarget.v.z = st->lockPos.z - muzzle.v[0].z;
        normalize_vector(&toTarget.v.x);
        turnAngle = acosfApprox(vec3Dot(&muzzle.v[1].x, &toTarget.v.x)) * 57.295776f;
        axis = &turnAxis.v.x;
        vec3Cross(axis, &muzzle.v[1].x, &toTarget.v.x);
        if (gSceneViewSlots[st->slot].camera->viewMode != 3) {
            turnAngle *= 0.4f;
        } else {
            scale = 0.6f;
            if (gPlayers[st->slot].inner.fire_mode != 1) {
                scale = 0.8f;
            }
            turnAngle *= scale;
        }
        // matching trick: duplicated branch code; the join label stops CSE from reusing &quat for the rotations below
        if (st) {
            quatFromAxisAngleSafe(quat, axis, turnAngle);
        } else {
            quatFromAxisAngleSafe(quat, axis, turnAngle);
        }
        toTarget.v = muzzle.v[1];
        rotateVec3ByQuat(quat, &toTarget.v.x, &muzzle.v[1].x);
        toTarget.v = muzzle.v[2];
        rotateVec3ByQuat(quat, &toTarget.v.x, &muzzle.v[2].x);
    }
done:
    dispatchCueByCategory(0, p->npcSlot, &muzzle.v[0].x, gVwingShotScale, cueFlag, 12.5f, p->blasterDamageMultiplier);
    *outPos = muzzle.v[0];
}

extern union ControllerSettings gControllerBindings[4];
u16 findLockOnTarget(void *, void *, u16, f32, f32, f32);

void playerVwingUpdateWeapons(struct VwingState *st, f32 dt) {
    VwingVec pos;
    u16 hudTarget[2];
    struct inner_player_struct *p;
    s32 mode;
    u16 foundId;
    s32 lockId;

    p = &gPlayers[st->slot].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        if (0.0f < p->blasterTimers[0]) {
            p->blasterTimers[0] = p->blasterTimers[0] - dt;
            goto lock;
        }
        if (gPolledControllerPads[st->slot].button & gControllerBindings[st->slot].asStruct.fire_blasters) {
            mode = gPlayers[st->slot].inner.fire_mode;
            if (mode == 1) {
                if (st->heat < 30.0f || st->overheated == 0) {
                    st->overheated = 0;
                    if (st->triggerLocked == 0) {
                        p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[2];
                        playerVwingFireBlaster(st, 0, st->spiralAngle, (u8)(st->shotCount % 6) == 0, &pos);
                        st->shotCount++;
                        playerVwingFireBlaster(st, 1, -st->spiralAngle, (u8)(st->shotCount % 6) == 0, &pos);
                        st->shotCount++;
                        st->spiralAngle += dt * 800.0f;
                        if (360.0f < st->spiralAngle) {
                            st->spiralAngle = st->spiralAngle - 360.0f;
                        }
                        st->heat = st->heat + dt * 100.0f;
                        if (100.0f < st->heat) {
                            st->overheated = mode;
                            playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x12E : 0x212, 1);
                            playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x12F : 0x213, 1);
                        }
                        sndAddEmitter(0, (struct SndFVector *)&pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
                    }
                } else {
                    if (0.0f < st->heat) {
                        st->heat = st->heat - dt * 20.0f;
                        if (st->heat < 0.0f) {
                            st->heat = 0.0f;
                        }
                    }
                    st->triggerLocked = 1;
                    playSpeechClipOncePerLevel(gGameSettings.currentLevel != 0xF ? 0x12D : 0x211, 1);
                }
            } else {
                if (st->heat < 30.0f || st->overheated == 0) {
                    st->overheated = 0;
                    if (st->triggerLocked == 0) {
                        p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
                        playerVwingFireBlaster(st, p->blaster_to_fire, 0.0f, 1, &pos);
                        p->blaster_to_fire ^= 1;
                        sndAddEmitter(0, (struct SndFVector *)&pos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
                    }
                } else {
                    if (0.0f < st->heat) {
                        st->heat = st->heat - dt * 20.0f;
                        if (st->heat < 0.0f) {
                            st->heat = 0.0f;
                        }
                    }
                    st->triggerLocked = 1;
                }
            }
        } else {
            if (0.0f < st->heat) {
                st->heat = st->heat - dt * 20.0f;
                if (st->heat < 0.0f) {
                    st->heat = 0.0f;
                }
            }
            st->triggerLocked = 0;
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[st->slot].button & 0xFF) & (u8)gControllerBindings[st->slot].asStruct.fire_secondary, hudTarget, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, (void *)p->object, p->secondaryWeaponHud, p->blaster_to_fire, hudTarget[0]);
        }
        if (gPolledControllerPads[st->slot].button & gControllerBindings[st->slot].asStruct.fire_mode) {
            p->blaster_to_fire = 0;
            p->fire_mode ^= 1;
            st->spiralAngle = 0.0f;
            st->shotCount = 0;
            if (gPlayers[st->slot].inner.fire_mode == 1) {
                playSpeechClipOncePerChange(gGameSettings.currentLevel != 0xF ? 0x12C : 0x210, 9);
            }
        }
    }
lock:
    foundId = findLockOnTarget(&p->frame, &st->lockPos, st->lockTarget, 10.0f, 0.987f, 12.5f);
    lockId = foundId;
    hudTarget[0] = foundId;
    if (lockId != 0xFFFF) {
        st->lockTarget = foundId;
    } else {
        st->lockTarget = lockId;
    }
    tickCraftAnimationSlot(0, dt);
}


void playerVwingInit(s32 *, s32, s32);
void playerVwingUpdateFlight(struct VwingState *, f32);
void playerVwingUpdateWeapons(struct VwingState *, f32);

s32 playerVwingUpdate(struct NpcContext *self, u16 msg, u32 *msgData) {
    s32 *state = (s32 *)self->ctx;
    struct inner_player_struct *p;
    s32 hasSlot;
    u16 emitterArgs[2];
    f32 *spawnArgs;
    struct CraftShadow *ctx;

    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    switch (msg) {
    case 1:
        spawnArgs = (f32 *)msgData;
        state = rs_malloc(sizeof(struct VwingState), 0);
        self->ctx = state;
        p = &gPlayers[(s32)*(f32 *)msgData].inner;
        p->object = instantiateHobObjectByName("vwing");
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
        playerVwingInit(state, (s32)*spawnArgs, hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gVwingCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        if (gGameSettings.cheatCodeFlags[0] & 2) {
            ctx = allocateCraftShadow(0.13f, 0.26f, 0xB);
        } else {
            ctx = allocateCraftShadow(0.2f, 0.15f, 1);
        }
        p->craftShadow = ctx;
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
        playerVwingInit(state, p->playerIndex, 0x40);
        resetTargetingHudStates();
        resetCraftAnimationStateForSlot(0);
        return 1;
    case 2:
        p = &gPlayers[*state].inner;
        stopPlayerRumblePattern(p);
        destroySceneNpcsAndUnlink(p);
        rs_free(p->craftShadow);
        releaseMeshInstance((struct MeshInstance *)p->object);
        teardownHudInstancesAndUnbindNpcs();
        freeCraftAnimationSlot(0);
        return 1;
    case 3:
        playerVwingUpdateFlight((struct VwingState *)state, *(f32 *)msgData);
        playerVwingUpdateWeapons((struct VwingState *)state, *(f32 *)msgData);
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
                if (gGameSettings.cheatCodeFlags[0] & 2) {
                    f32 sp18[0x30 / 4];
                    buildScaleMat34((void *)sp18, 1.4f, 1.4f, 1.4f);
                    mat3x4Multiply((void *)p->object->meshdef0[0].mtx, (void *)sp18, (void *)p->object->meshdef0[0].mtx);
                }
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
