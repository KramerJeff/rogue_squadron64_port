// Player craft collision response: deflectCraftFromCollisions (called by the craft physics in
// player_craft_physics.c) probes the craft frame and its five "zt/zb/zl/zr/zf" attach points along velocity*dt
// against the NPCs on the collision list and the terrain, turns the craft away from the nearest hit or lands it on
// the surface, clamps it above the terrain and the flight floor, and sends the hit NPC a damage message (5).
// Local structs: ProbeFrame (one probe point), ProbeHit (one recorded hit) and the three message shapes.
#include "common.h"
#include "main/scene_slots.h"
#include "main/terrain_sampling.h"

#include "PR/ultratypes.h"
#include "common_types.h"
#include "player.h"

#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/object_collision.h"
#include "main/craft_npc_spawning.h"
#include "hob.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/player_craft_physics.h"

f32 D_mission_overlay_8010B4E0[3] = { 0.0f, 1.0f, 0.0f };
u16 craftCollisionNpcCategories[2] = { 0x000E, 0xFFFF };
char *craftCollisionProbePointNames[5] = { "zt", "zb", "zl", "zr", "zf" };
u32 D_mission_overlay_8010B504[3] = { 0x00000000, 0x8FC30050, 0x8C6200B8 };


// One probe point: a position followed by three more vectors, the same 0x30-byte layout as
// inner_player_struct.frame (pos, fwd, up, vel; computeAttachPointTransform fills the same shape).
struct ProbeFrame {
    f32 pos[3]; /* 0x00 */
    f32 fwd[3]; /* 0x0C */
    f32 up[3];  /* 0x18 */
    f32 vel[3]; /* 0x24 */
};

// One recorded hit: type 0 = NPC segment object, 1 = terrain; idx = probe index.
struct ProbeHit {
    u8 type;                    /* 0x00 */
    u8 idx;                     /* 0x01 */
    u16 npc;                    /* 0x02 */
    struct SegmentSphereHit hit; /* 0x04 */
}; // size 0x2C

struct ProbeQueryMsg {
    u16 unk0;
    s16 type;
    s32 health;
};

struct ProbeOwnerMsg {
    u16 owner;
    u8 flag;
};

struct ProbeDamageMsg {
    u16 source;
    u16 owner;
    u16 kind;
    u16 damage;
    void *hit;
};

extern u8 D_main_bss_80138058[];

#include "fp_asm_helpers.h"

static inline u16 findProbeNpcHit(u16 chain, u16 self, struct Struct3f *start, f32 *dir, struct SegmentSphereHit *hit) {
    struct findActiveNpcInSlotChain_arg1 it;
    // original game bug, kept to match: a type-20 building answers this 4-byte query with an s32 health at +4,
    // past q, into a stack word nothing reads
    struct ProbeQueryMsg q;
    struct NpcContext *ctx;
    u16 idx;

    for (idx = findActiveNpcInSlotChain(chain, &it); idx != 0xFFFF; idx = revalidateNpcSlotIterator(&it)) {
        if (self != idx) {
            ctx = getNpcContextByIndex(idx);
            if (ctx->mesh != 0) {
                q.type = -1;
                slotDispatcherIter(idx, 0xB, (UNIDENTIFIED_TYPE *)&q);
                if (q.type < 0x1000 &&
                    findSegmentObjectSphereHit((struct MeshInstance *)ctx->mesh, start, dir, hit)) {
                    return idx;
                }
            }
        }
    }
    return 0xFFFF;
}

u8 deflectCraftFromCollisions(struct inner_player_struct *self, f32 dt, f32 *pitch, f32 *yaw, f32 *roll UNUSED,
                                     u8 *hitType) {
    f32 delta[3];
    f32 axis[3];
    f32 tmp[3];
    f32 dir[3];
    f32 right[3];
    f32 probeOffset[3];
    struct ProbeFrame probes[6];
    struct ProbeHit hits[12];
    struct PlayerMtx saved;
    Mat4x3 rot;
    Vec4f q;
    struct SegmentSphereHit groundHit;
    struct SegmentSphereHit npcHit UB_INIT({0});
    u32 nearest UB_INIT(0);
    u32 pass;
    u8 result;
    struct PlayerMtx *mtx;
    u32 i;
    u32 j;
    u32 hitCount;
    u16 hitNpc UB_INIT(0);
    f32 normalTilt;
    f32 fwdAngle UB_INIT(0);
    f32 groundY;
    struct ProbeHit *rec;
    struct ProbeHit *hitRec;

    result = 0;
    if (dt != 0.0f) {
        delta[0] = self->frame.v.vel[0] * dt;
        delta[1] = self->frame.v.vel[1] * dt;
        delta[2] = self->frame.v.vel[2] * dt;
        if (delta[0] != 0.0f || delta[1] != 0.0f || delta[2] != 0.0f) {
            pass = 0;
            mtx = (struct PlayerMtx *)&gPlayerCraftMatrices[self->playerIndex];
        again: // a goto loop, not do/while: a real loop hoists 0.0f into a saved register
            probes[0] = *(struct ProbeFrame *)&self->frame;
            for (i = 1; i < 6; i++) {
                computeAttachPointTransform(self->object, craftCollisionProbePointNames[i - 1], 0, probes[i].pos, NULL, 0);
            }
            if (gSceneViewSlots[0].camera->viewMode == 3) {
                switch (self->craftType) {
                    case 0:
                        probeOffset[0] = probeOffset[2] = 0.0f;
                        probeOffset[1] = -8.2f;
                        break;
                    case 3:
                        probeOffset[0] = probeOffset[2] = 0.0f;
                        probeOffset[1] = -1.0f;
                        break;
                    default:
                        probeOffset[0] = probeOffset[1] = probeOffset[2] = 0.0f;
                        break;
                }
                vec3Cross(right, probes[5].up, probes[5].fwd);
                probes[5].pos[0] += right[0] * probeOffset[0] + probes[5].up[0] * probeOffset[1] + probes[5].fwd[0] * probeOffset[2];
                probes[5].pos[1] += right[1] * probeOffset[0] + probes[5].up[1] * probeOffset[1] + probes[5].fwd[1] * probeOffset[2];
                probes[5].pos[2] += right[2] * probeOffset[0] + probes[5].up[2] * probeOffset[1] + probes[5].fwd[2] * probeOffset[2];
            }
            hitCount = 0;
            for (i = 0; i < 6; i++) {
                for (j = 0; craftCollisionNpcCategories[j] != 0xFFFF; j++) {
                    hitNpc = findProbeNpcHit(gNpcCategoryHeads[craftCollisionNpcCategories[j]], self->npcSlot,
                                            (struct Struct3f *)probes[i].pos, delta, &npcHit);
                    if (hitNpc != 0xFFFF) {
                        break;
                    }
                }
                if (craftCollisionNpcCategories[j] != 0xFFFF) {
                    hits[hitCount].npc = hitNpc;
                    hits[hitCount].hit = npcHit;
                    hits[hitCount].type = 0;
                    hits[hitCount].idx = i;
                    hitCount++;
                }
            }
            for (i = 0; i < 6; i++) {
                if (raycastTerrain(probes[i].pos, delta, D_main_bss_80138058,
                                               (f32 *)&hits[hitCount].hit)) {
                    hits[hitCount].type = 1;
                    hits[hitCount].idx = i;
                    hitCount++;
                }
            }
            if (hitCount == 0) {
                goto ground;
            }
            nearest = 0;
            for (j = 1; j < hitCount; j++) {
                if (hits[nearest].hit.t > hits[j].hit.t) { // this operand order puts hits[j] in f0 as the target does
                    nearest = j;
                }
            }
            switch (hits[nearest].idx) {
                case 3:
                    buildRotationMatrixY(rot, dt * 120.0f);
                    *yaw -= dt * 120.0f;
                    if (self->flightParams[3] > 0.0f) {
                        self->flightParams[3] = 0.0f;
                    }
                    break;
                case 4:
                    buildRotationMatrixY(rot, dt * -120.0f);
                    *yaw += dt * 120.0f;
                    if (self->flightParams[3] < 0.0f) {
                        self->flightParams[3] = 0.0f;
                    }
                    break;
                case 1:
                    if (hits[nearest].type == 1) {
                        goto snap;
                    }
                    buildRotationMatrixX(rot, dt * -180.0f);
                    *pitch += dt * 180.0f;
                    if (self->flightParams[4] < 0.0f) {
                        self->flightParams[4] = 0.0f;
                    }
                    break;
                case 2:
                    if (hits[nearest].type == 1) {
                        goto snap;
                    }
                    buildRotationMatrixX(rot, dt * 180.0f);
                    *pitch -= dt * 180.0f;
                    if (self->flightParams[4] > 0.0f) {
                        self->flightParams[4] = 0.0f;
                    }
                    break;
                case 0:
                case 5:
                    rec = &hits[nearest];
                    normalTilt = asinfApprox(vec3Dot(self->frame.v.up, rec->hit.delta)) * 57.295776f;
                    fwdAngle = acosfApprox(vec3Dot(self->frame.v.fwd, rec->hit.delta)) * 57.295776f;
                    if (fabsfAsm(normalTilt) < 15.0f) {
                        if (fwdAngle < 90.0f) {
                            switch (rec->type) {
                                case 0:
                                    if (rec->hit.volume < 0.7f) {
                                        goto steep;
                                    }
                                case 1:
                                    result = 2;
                                    *(struct Struct3f *)self->frame.v.pos = hits[nearest].hit.pos;
                                    self->frame.v.vel[0] = self->frame.v.vel[1] = self->frame.v.vel[2] = 0.0f;
                                    self->flightParams[7] = 0.0f;
                                    goto done;
                            }
                        }
                        setMat34Identity(rot);
                        break;
                    }
                steep:
                    if (fwdAngle > 90.0f) {
                        if (hits[nearest].type == 1) {
                            goto snap;
                        }
                        buildRotationMatrixX(rot, dt * -180.0f);
                        *pitch += dt * 180.0f;
                        if (self->flightParams[4] < 0.0f) {
                            self->flightParams[4] = 0.0f;
                        }
                    } else if (hits[nearest].type == 1) {
                    snap:
                        if (hits[nearest].idx == 0) {
                            *(struct Struct3f *)self->frame.v.pos = hits[nearest].hit.pos;
                            if (fwdAngle < 90.0f) {
                                vec3Cross(tmp, self->frame.v.up, hits[nearest].hit.delta);
                                quatFromAxisAngleSafe(q, tmp, (90.0f - fwdAngle) * 1.25f);
                                *(struct Struct3f *)tmp = *(struct Struct3f *)self->frame.v.fwd;
                                rotateVec3ByQuat(q, tmp, self->frame.v.fwd);
                                *(struct Struct3f *)tmp = *(struct Struct3f *)self->frame.v.up;
                                rotateVec3ByQuat(q, tmp, self->frame.v.up);
                            }
                        }
                        buildRotationMatrixX(rot, dt * 180.0f);
                        *pitch -= dt * 180.0f;
                        if (self->flightParams[4] > 0.0f) {
                            self->flightParams[4] = 0.0f;
                        }
                    } else {
                        buildRotationMatrixX(rot, dt * 180.0f);
                        *pitch -= dt * 180.0f;
                        if (self->flightParams[4] > 0.0f) {
                            self->flightParams[4] = 0.0f;
                        }
                    }
                    break;
            }
            saved = *mtx;
            mat3x4Multiply(saved.m, rot, mtx->m);
            extractFrameFromMat34(self->frame.m, mtx->m);
            delta[0] = (self->frame.v.vel[0] = self->frame.v.fwd[0] * self->flightParams[7]) * dt;
            delta[1] = (self->frame.v.vel[1] = self->frame.v.fwd[1] * self->flightParams[7]) * dt;
            delta[2] = (self->frame.v.vel[2] = self->frame.v.fwd[2] * self->flightParams[7]) * dt;
            result = 1;
            if (++pass < 5) {
                goto again;
            }
        }
    ground:
        groundY = sampleTerrainHeightAtWorldXz(self->frame.v.pos[0] + delta[0], self->frame.v.pos[2] + delta[2], D_main_bss_80138058, (f32 *)&groundHit);
        if (groundY < getFlightLimitMinY()) {
            groundY = getFlightLimitMinY();
        }
        if (groundY < self->frame.v.pos[1] + delta[1]) {
            tmp[0] = self->frame.v.pos[0] + delta[0] - groundHit.delta[0] * 0.02f;
            tmp[1] = groundY - groundHit.delta[1] * 0.02f;
            tmp[2] = self->frame.v.pos[2] + delta[2] - groundHit.delta[2] * 0.02f;
            dir[0] = tmp[0] - self->frame.v.pos[0];
            dir[1] = tmp[1] - self->frame.v.pos[1];
            dir[2] = tmp[2] - self->frame.v.pos[2];
            normalize_vector(dir);
            *(struct Struct3f *)self->frame.v.pos = *(struct Struct3f *)tmp;
            fwdAngle = acosfApprox(vec3Dot(self->frame.v.fwd, dir)) * 57.295776f;
            vec3Cross(axis, self->frame.v.fwd, dir);
            quatFromAxisAngleSafe(q, axis, fwdAngle);
            *(struct Struct3f *)tmp = *(struct Struct3f *)self->frame.v.fwd;
            rotateVec3ByQuat(q, tmp, self->frame.v.fwd);
            *(struct Struct3f *)tmp = *(struct Struct3f *)self->frame.v.up;
            rotateVec3ByQuat(q, tmp, self->frame.v.up);
            self->frame.v.vel[0] = self->frame.v.fwd[0] * self->flightParams[7];
            self->frame.v.vel[1] = self->frame.v.fwd[1] * self->flightParams[7];
            self->frame.v.vel[2] = self->frame.v.fwd[2] * self->flightParams[7];
        }
    done:
        if (result != 0) {
            hitRec = &hits[nearest];
            if ((*hitType = hitRec->type) == 0) {
                struct ProbeOwnerMsg ownerMsg;
                struct ProbeDamageMsg damageMsg;
                f32 damage;

                ownerMsg.owner = getPlayerNpcSlot(0);
                ownerMsg.flag = 0;
                slotDispatcherIter(hitRec->npc, 6, (UNIDENTIFIED_TYPE *)&ownerMsg);
                if (ownerMsg.flag == 0) {
                    damage = (5.0f - hitRec->hit.volume) * 8.0f;
                    damage = (damage < 6.0f) ? 6.0f : (damage > 40.0f) ? 40.0f : damage;
                    damageMsg.source = 0xFFFF;
                    damageMsg.owner = 0xFFFF;
                    damageMsg.kind = 0;
                    if (result != 2) {
                        damageMsg.damage = damage;
                    } else {
                        damageMsg.damage = 500;
                    }
                    damageMsg.hit = NULL;
                    slotDispatcherIter(hits[nearest].npc, 5, (UNIDENTIFIED_TYPE *)&damageMsg);
                }
            }
        }
        buildMat34FromFrame(gPlayerCraftMatrices[self->playerIndex].mtx.m, self->frame.m, 1.0f);
    }
    return result;
}

// Garbage words in the rodata alignment padding after the last literal (2^31 for the float to u16 conversion).
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x240300FF\n"
        ".word 0xA0430034\n"
        ".section .text\n");
#endif
