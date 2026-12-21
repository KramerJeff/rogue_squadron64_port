// The A-wing player craft, and the lock-on search every craft uses. playerAwingUpdate is its NPC handler (msg 1
// spawn, 12 respawn, 2 destroy, 3 tick, 4 draw, 5 hit) with AwingState as per-craft state. The tick runs
// playerAwingUpdateFlight (throttle, physics, camera, the f_trns/rot nodes yawed by the stick) and
// playerAwingUpdateWeapons (blasters via playerAwingFireBlaster, secondary weapon, lock-on, the l_gn_trn/r_gn_trn
// gun aim). acquireLockOnTarget scores the NPCs of gLockOnTargetCategories ahead of a frame, leading by the shot
// speed; findLockOnTarget is its no-hemisphere wrapper, called by every craft.
#include "common.h"
#include "game_settings.h"
#include "mission_overlay/cockpit_model.h"
#include "mission_overlay/attached_sound_emitter.h"
#include "main/resource_tracking.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"

#include "mission_overlay/player_awing.h"
#include "PR/ultratypes.h"
#include "player.h"
#include "main/npc_cues_emitters.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "common_types.h"
#include "hob.h"
#include "main/random_effect_npcs.h"
#include "main/main_heap.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/hud_targeting.h"
#include "mission_overlay/craft_animation_slots.h"
#include "main/craft_npc_spawning.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/192E0.h"
#include "main/matrix_frame_math.h"
#include "mission_overlay/player_xwing.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "controller_settings.h"
#include "hob.h"
#include "main/object_collision.h"

f32 gAwingShotScale[3] = { 1.0f, 1.0f, 2.0f };

struct CraftAnimEntry gAwingCraftAnimEntries[6] = {
    { "trl2", 0, 1, { 0, 0 }, 0.5f, 0.4f },
    { "trl2", 1, 1, { 0, 0 }, 0.5f, 0.4f },
    { "trl2", 0, 2, { 0, 0 }, 0.4f, 0.25f },
    { "trl2", 1, 2, { 0, 0 }, 0.4f, 0.25f },
    { "glwa", 0, 0x31, { 0, 0 }, 4.0f, 0.2f },
    { "glwb", 0, 0x31, { 0, 0 }, 4.0f, 0.2f },
};

struct CraftAnimList gAwingCraftAnimList = { 6, { 0, 0, 0 }, gAwingCraftAnimEntries };

u16 gLockOnTargetCategories[6] = { 0x1F, 5, 6, 7, 0xFFFF, 0 };

f32 gAwingCockpitBlasterOffsets[2][3] = {
    { -0.35f, -0.1f, -0.75f },
    { 0.35f, -0.1f, -0.75f },
};

f32 gAwingUnitNegY[3] = { 0.0f, -1.0f, 0.0f };
f32 gAwingUnitX[3] = { 1.0f, 0.0f, 0.0f };


typedef struct {
    s32 playerIndex;          /* 0x00 */
    struct meshdef0 *fTrnsNodeL; /* 0x04 */
    struct meshdef0 *fTrnsNodeR; /* 0x08 */
    u8 *fTrnsL;              /* 0x0C */
    u8 *fTrnsR;              /* 0x10 */
    struct meshdef0 *rotNodeB; /* 0x14 */
    struct meshdef0 *rotNodeA; /* 0x18 */
    u8 *rotB;              /* 0x1C */
    u8 *rotA;              /* 0x20 */
    struct meshdef0 *gunNodeL;   /* 0x24 */
    struct meshdef0 *gunNodeR;   /* 0x28 */
    u8 *gunL;                 /* 0x2C */
    u8 *gunR;                 /* 0x30 */
    u16 lockTarget;           /* 0x34 */
    u8 pad36[2];              /* 0x36 */
    f32 gunPitch;                /* 0x38 */
    f32 targetGunPitch;          /* 0x3C */
    f32 gunYawL;                 /* 0x40 */
    f32 gunYawR;                 /* 0x44 */
    u8 missileSide;           /* 0x48 */
} AwingState;

void playerAwingInit(s32 *state, s32 playerIndex, s32 flags) {
    AwingState *st = (AwingState *)state;
    struct inner_player_struct *p = &gPlayers[playerIndex].inner;
    f32 hp;
    f32 a, b, c, d, e, f, g, h, i, j, k, l, m, n, o;

    p->stateFlags.flags = flags;
    state[0] = playerIndex;
    p->craftType = 2;
    initPlayerCraftMovementMode(p);
    hp = 75.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x40) {
        hp = 40.0f;
    }
    a = 0.046875f;
    b = 3.0f;
    c = 0.03125f;
    d = 1.6f;
    e = 1.8f;
    f = 15.0f;
    g = 10.0f;
    h = -40.0f;
    i = -38.23f;
    j = 40.0f;
    k = 65.0f;
    l = 180.0f;
    m = 0.75f;
    n = 2.0f;
    o = 0.1f;
    p->currentHealth = hp;
    p->maxHealth = hp;
    p->flightParams[28] = 0.0f;
    p->flightParams[32] = 0.0f;
    p->flightParams[20] = 0.0f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->flightParams[7] = b;
    p->flightParams[8] = b;
    p->flightParams[9] = a;
    p->flightParams[10] = c;
    p->flightParams[11] = d;
    p->flightParams[12] = e;
    p->flightParams[14] = f;
    p->flightParams[15] = g;
    p->flightParams[17] = h;
    p->flightParams[18] = i;
    p->flightParams[19] = j;
    p->flightParams[21] = k;
    p->flightParams[22] = l;
    p->flightParams[25] = m;
    p->flightParams[26] = n;
    p->flightParams[27] = 20.0f;
    p->flightParams[29] = g;
    p->flightParams[30] = 60.0f;
    p->flightParams[31] = g;
    p->flightParams[33] = 5.0f;
    p->flightParams[34] = 50.0f;
    p->flightParams[23] = o;
    p->flightParams[24] = o;
    st->missileSide = 0;
    p->blasterTimers[0] = 0.0f;
    p->blasterTimers[1] = o;
    p->blasterTimers[2] = 0.4f;
    p->unk170[0] = 0.0f;
    p->unk170[1] = o;
    st->fTrnsL = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_l", (st->fTrnsNodeL = 0, (s32 *)&st->fTrnsNodeL));
    st->fTrnsR = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "f_trns_r", (st->fTrnsNodeR = 0, (s32 *)&st->fTrnsNodeR));
    st->rotB = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "rot_b", (st->rotNodeB = 0, (s32 *)&st->rotNodeB));
    st->rotA = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "rot_a", (st->rotNodeA = 0, (s32 *)&st->rotNodeA));
    st->gunL = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "l_gn_trn", (st->gunNodeL = 0, (s32 *)&st->gunNodeL));
    st->gunR = findMeshInstanceNodeByName((struct UnkHmtOwner *)p->object, "r_gn_trn", (st->gunNodeR = 0, (s32 *)&st->gunNodeR));
    st->lockTarget = 0xFFFF;
    st->gunPitch = 0.0f;
    st->targetGunPitch = 0.0f;
}


typedef struct {
    f32 m[4][3];
} AwingMtx;


static inline void poseAwingPitchNode(u8 *obj, struct meshdef0 *node, f32 angle) {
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

static inline void poseAwingYawNode(u8 *obj, struct meshdef0 *node, f32 angle) {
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
    rotateMat34Y(mtx, angle);
    if ((node->flags & 9) == 9) {
        translateMat34(mtx, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(mtx, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(mtx, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

void updatePlayerCraftPhysics(struct inner_player_struct *, f32);
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);

void playerAwingUpdateFlight(AwingState *state, f32 dt) {
    struct inner_player_struct *p;
    f32 speed;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        speed = p->flightParams[8];
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) {
            speed -= 0.09375f;
        }
        if (speed < 2.25f) {
            speed = 2.25f;
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust) {
            speed += 0.09375f;
            if (!getCraftAnimationSlotFlag(0)) {
                setCraftAnimationSlotParams(0, 1, 0.0f);
            }
        } else if (getCraftAnimationSlotFlag(0) == 1) {
            if (getCraftAnimationSlotValue(0) == 0.0f) {
                setCraftAnimationSlotParams(0, 1, 0.5f);
            }
        }
        if (!(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.brakes1) &&
            !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.thrust)) {
            if (p->flightParams[7] < 3.0f) {
                speed += 0.09375f;
                if (3.0f < speed) {
                    speed = 3.0f;
                }
            }
        }
        if (5.625f < speed) {
            speed = 5.625f;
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
    setCameraFollowDistances(state->playerIndex, 0.28125f, 0.28125f, &gPlayerCraftMatrices[state->playerIndex],
                                (p->flightParams[7] - 2.25f) / 3.375f + 1.5f, dt);
    if (!(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.look_around) &&
        !(gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.roll)) {
        poseAwingYawNode(state->fTrnsL, state->fTrnsNodeL, gStickNormalized[p->playerIndex][0] * -20.25f * 0.5f);
        poseAwingYawNode(state->rotB, state->rotNodeB, gStickNormalized[p->playerIndex][0] * -31.5f * 0.5f);
        poseAwingYawNode(state->fTrnsR, state->fTrnsNodeR, gStickNormalized[p->playerIndex][0] * -20.25f * 0.5f);
        poseAwingYawNode(state->rotA, state->rotNodeA, gStickNormalized[p->playerIndex][0] * -31.5f * 0.5f);
    }
}

typedef struct LockV3 {
    f32 x, y, z;
} LockV3;
typedef struct LockFrame {
    LockV3 pos; /* 0x00 */
    LockV3 dir; /* 0x0C */
    LockV3 up;  /* 0x18 */
} LockFrame;

u16 acquireLockOnTarget(LockFrame *frame, LockV3 *outPos, u16 prevTarget, f32 range, f32 minDot, f32 shotSpeed, u8 hemisphere) {
    LockV3 toTarget;
    LockV3 aimPos;
    LockV3 targetPos;
    LockV3 origin;
    struct findActiveNpcInSlotChain_arg1 iter;
    struct NpcContext *ctx;
    s32 i;
    u16 idx;
    u16 best;
    f32 bestScore UB_INIT(0);
    f32 minDist;
    f32 dist;
    f32 dot;
    f32 leadTime;

    minDist = range * 0.1f;
    origin.x = frame->pos.x - frame->dir.x * minDist;
    origin.y = frame->pos.y - frame->dir.y * minDist;
    origin.z = frame->pos.z - frame->dir.z * minDist;
    best = 0xFFFF;
    range *= 1.1f;
    for (i = 0; gLockOnTargetCategories[i] != 0xFFFF; i++) {
        idx = findActiveNpcInSlotChain(gNpcCategoryHeads[gLockOnTargetCategories[i]], &iter);
        while (idx != 0xFFFF) {
            ctx = getNpcContextByIndex(idx);
            if (!(ctx->flags & 0x100)) {
                if (ctx->mesh != 0) {
                    transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, (f32 *)&targetPos);
                } else {
                    targetPos = *(LockV3 *)ctx->frame;
                }
                toTarget.x = targetPos.x - origin.x;
                toTarget.y = targetPos.y - origin.y;
                toTarget.z = targetPos.z - origin.z;
                dist = vec3Length((f32 *)&toTarget);
                if (dist < range && minDist < dist) {
                    toTarget.x /= dist;
                    toTarget.y /= dist;
                    toTarget.z /= dist;
                    if (shotSpeed != 0.0f) {
                        leadTime = dist / shotSpeed;
                        aimPos.x = targetPos.x + ((f32 *)ctx->frame)[9] * leadTime;
                        aimPos.y = targetPos.y + ((f32 *)ctx->frame)[10] * leadTime;
                        aimPos.z = targetPos.z + ((f32 *)ctx->frame)[11] * leadTime;
                        toTarget.x = aimPos.x - origin.x;
                        toTarget.y = aimPos.y - origin.y;
                        toTarget.z = aimPos.z - origin.z;
                        normalize_vector((f32 *)&toTarget);
                    } else {
                        aimPos = targetPos;
                    }
                    dot = vec3Dot((f32 *)&toTarget, (f32 *)&frame->dir);
                    if (minDot < dot) {
                        switch (hemisphere) {
                        case 1:
                            if (vec3Dot((f32 *)&frame->up, (f32 *)&toTarget) > 0.0f) {
                                goto next;
                            }
                            break;
                        case 2:
                            if (vec3Dot((f32 *)&frame->up, (f32 *)&toTarget) < 0.0f) {
                                goto next;
                            }
                            break;
                        }
                        if (idx == prevTarget) {
                            *outPos = aimPos;
                            return idx;
                        }
                        dist *= (1.0f - dot) * 180.0f + 1.0f;
                        if (best == 0xFFFF || !(bestScore < dist)) {
                            best = idx;
                            bestScore = dist;
                            *outPos = aimPos;
                        }
                    }
                }
            }
        next:
            idx = revalidateNpcSlotIterator(&iter);
        }
    }
    return best;
}


typedef struct {
    f32 x;
    f32 y;
    f32 z;
} ImpV3;

static inline f32 awingGunYaw(AwingState *state, s32 side) {
    return side != 0 ? state->gunYawR : state->gunYawL;
}

void playerAwingFireBlaster(u8 *state, s32 side, ImpV3 *muzzleOut) {
    f32 m[4][3];
    ImpV3 fwd;
    f32 quat[4];
    struct inner_player_struct *p;
    s32 sideBit;
    f32 gunYaw;

    p = &gPlayers[((AwingState *)state)->playerIndex].inner;
    if (side & 1) {
        computeAttachPointTransform(p->object, "b", 0, m[0], 0, 0);
    } else {
        computeAttachPointTransform(p->object, "a", 0, m[0], 0, 0);
    }
    if (gSceneViewSlots[((AwingState *)state)->playerIndex].camera->viewMode == 3) {
        sideBit = side & 1;
        accumulateVectorInObjectFrame(m[0], gAwingCockpitBlasterOffsets[sideBit], p);
        if (sideBit != 0) {
            gunYaw = awingGunYaw((AwingState *)state, 1);
            if (gunYaw > 0.0f) {
                if (gunYaw < 18.0f) {
                    quatFromAxisAngle(quat, m[2], -gunYaw * 0.8f);
                    fwd = *(ImpV3 *)m[1];
                    rotateVec3ByQuat(quat, (f32 *)&fwd, m[1]);
                }
            }
        } else {
            gunYaw = awingGunYaw((AwingState *)state, 0);
            if (gunYaw < 0.0f) {
                if (gunYaw > -18.0f) {
                    quatFromAxisAngle(quat, m[2], -gunYaw * 0.8f);
                    fwd = *(ImpV3 *)m[1];
                    rotateVec3ByQuat(quat, (f32 *)&fwd, m[1]);
                }
            }
        }
    }
    dispatchCueByCategory(0, p->npcSlot, m[0], gAwingShotScale, 1, 15.0f, p->blasterDamageMultiplier);
    *muzzleOut = *(ImpV3 *)m[0];
}

void playerAwingUpdateWeapons(AwingState *state, f32 dt) {
    AwingMtx craftMtx;
    AwingMtx invMtx;
    LockV3 localTarget;
    LockV3 lockPos;
    ImpV3 muzzlePos;
    LockV3 dirR;
    LockV3 dirL;
    u16 out[2];
    struct inner_player_struct *p;
    u16 lock;

    p = &gPlayers[state->playerIndex].inner;
    if (gPlayers[p->playerIndex].inner.stateFlags.flags & 1) {
        if (p->blasterTimers[0] > 0.0f) {
            p->blasterTimers[0] = p->blasterTimers[0] - dt;
        } else if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_blasters) {
            if (gPlayers[state->playerIndex].inner.fire_mode == 1) {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[2];
                playerAwingFireBlaster((u8 *)state, p->blaster_to_fire, &muzzlePos);
                sndAddEmitter(0, (struct SndFVector *)&muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
                playerAwingFireBlaster((u8 *)state, p->blaster_to_fire + 1, &muzzlePos);
                sndAddEmitter(0, (struct SndFVector *)&muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
                p->blaster_to_fire ^= 2;
            } else {
                p->blasterTimers[0] = p->blasterTimers[0] + p->blasterTimers[1];
                playerAwingFireBlaster((u8 *)state, p->blaster_to_fire, &muzzlePos);
                p->blaster_to_fire = (p->blaster_to_fire + 1) & 1;
                sndAddEmitter(0, (struct SndFVector *)&muzzlePos, (struct SndFVector *)p->frame.v.vel, 20.0f, 0.2f, 0, 2, 0x5A, 0x28);
            }
        }
        if (updateSecondaryWeaponFireState(0, dt, p->frame.f, (void *)p->object, (gPolledControllerPads[state->playerIndex].button & 0xFF) & (u8)gControllerBindings[state->playerIndex].asStruct.fire_secondary, out, p->npcSlot)) {
            fireSecondaryWeapon(0, p->npcSlot, p->frame.f, (void *)p->object, p->secondaryWeaponHud, state->missileSide, out[0]);
            state->missileSide ^= 1;
        }
        if (gPolledControllerPads[state->playerIndex].button & gControllerBindings[state->playerIndex].asStruct.fire_mode) {
            p->blaster_to_fire = 0;
            p->fire_mode ^= 1;
        }
    }
    lock = acquireLockOnTarget((LockFrame *)&p->frame, &lockPos, state->lockTarget, 10.0f, 0.9659258f, 15.0f, 0);
    out[0] = lock;
    if (lock == 0xFFFF) {
        goto zero;
    }
    {
        state->lockTarget = lock;
        buildMat34FromFrame(craftMtx.m, p->frame.m, 1.0f);
        if (gSceneViewSlots[state->playerIndex].camera->viewMode == 3) {
            // needed to match: with one plain block, cse skips around it and then reuses &lockPos from the
            // acquireLockOnTarget call (a saved register up to transformVec3ByMat34). Two identical arms give the
            // block a label, which stops the skip; the jump pass merges the arms again, so no code is added.
            if (state != NULL) {
                craftMtx.m[3][0] += p->frame.v.fwd[0] * gAwingCockpitBlasterOffsets[0][2];
                craftMtx.m[3][1] += p->frame.v.fwd[1] * gAwingCockpitBlasterOffsets[0][2];
                craftMtx.m[3][2] += p->frame.v.fwd[2] * gAwingCockpitBlasterOffsets[0][2];
            } else {
                craftMtx.m[3][0] += p->frame.v.fwd[0] * gAwingCockpitBlasterOffsets[0][2];
                craftMtx.m[3][1] += p->frame.v.fwd[1] * gAwingCockpitBlasterOffsets[0][2];
                craftMtx.m[3][2] += p->frame.v.fwd[2] * gAwingCockpitBlasterOffsets[0][2];
            }
        }
        mat3x3InverseInto(invMtx.m, craftMtx.m);
        transformVec3ByMat34(invMtx.m, (f32 *)&lockPos, (f32 *)&localTarget);
        if (!(vec3Length((f32 *)&localTarget) <= 0.0f)) {
            dirL.x = localTarget.x + -0.4f;
            dirL.y = 0.0f;
            dirL.z = localTarget.z;
            normalize_vector((f32 *)&dirL);
            state->gunYawL = asinfApprox(vec3Dot((f32 *)&dirL, gAwingUnitX)) * 57.295776f;
            dirR.x = localTarget.x + 0.4f;
            dirR.y = 0.0f;
            dirR.z = localTarget.z;
            normalize_vector((f32 *)&dirR);
            state->gunYawR = asinfApprox(vec3Dot((f32 *)&dirR, gAwingUnitX)) * 57.295776f;
            localTarget.x = 0.0f;
            normalize_vector((f32 *)&localTarget);
            state->targetGunPitch = asinfApprox(vec3Dot((f32 *)&localTarget, gAwingUnitNegY)) * 57.295776f;
            goto smooth;
        }
    }
zero:
    state->targetGunPitch = state->gunYawL = state->gunYawR = 0.0f;
smooth:
    if (state->gunPitch < state->targetGunPitch) {
        state->gunPitch = state->gunPitch + dt * 21.0f;
        if (state->targetGunPitch < state->gunPitch) {
            state->gunPitch = state->targetGunPitch;
        }
    } else {
        state->gunPitch = state->gunPitch - dt * 21.0f;
        if (state->gunPitch < state->targetGunPitch) {
            state->gunPitch = state->targetGunPitch;
        }
    }
    poseAwingPitchNode(state->gunL, state->gunNodeL, state->gunPitch);
    poseAwingPitchNode(state->gunR, state->gunNodeR, state->gunPitch);
    tickCraftAnimationSlot(0, dt);
}


void playerAwingInit(s32 *, s32, s32);

s32 playerAwingUpdate(struct NpcContext *self, u16 msg, u32 *arg) {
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
        spawnArgs = (f32 *)arg;
        state = rs_malloc(sizeof(AwingState), 0);
        self->ctx = state;
        p = &gPlayers[(s32)*(f32 *)arg].inner;
        p->object = instantiateHobObjectByName("awing");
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
        playerAwingInit(state, (s32)*spawnArgs, hasSlot);
        p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
        allocateCraftAnimationStateForSlot(p, 0, &gAwingCraftAnimList);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        p->craftShadow = allocateCraftShadow(0.125f, 0.125f, 0);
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
        playerAwingInit(state, p->playerIndex, 0x40);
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
        playerAwingUpdateFlight((AwingState *)state, *(f32 *)arg);
        playerAwingUpdateWeapons((AwingState *)state, *(f32 *)arg);
        return 1;
    case 5:
        handlePlayerCraftHit(&gPlayers[*state].inner, arg);
        if (*(u16 *)arg != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)arg);
        }
        return 1;
    case 4:
        p = &gPlayers[*state].inner;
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

u16 findLockOnTarget(void *frame, void *outPos, u16 prevTarget, f32 range, f32 minDot, f32 shotSpeed) {
    return acquireLockOnTarget(frame, outPos, prevTarget, range, minDot, shotSpeed, 0);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/player_awing", fake_func_800B75C4);

// Alignment padding after the last literal (2.0f) of playerAwingUpdate.
const u32 rodata_pad_0B64C0[] = { 0x93C20000, 0x24430001 };
