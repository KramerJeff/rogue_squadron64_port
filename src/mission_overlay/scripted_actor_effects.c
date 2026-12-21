// Scripted movement for mission actors (pooled objects owned by an NPC slot): moveType 1 follows a spline path of DAT
// nodes (UnkType1Anim: speed ramps, timed type-7 effect commands, wait conditions, bob/roll wobble, terrain follow),
// 2 and 3 wander inside a sphere or box, 4 chases the player inside an area with raycast obstacle avoidance
// (UnkType4Sub, UnkEffectGrid). Entry points: initActorAsType1-4 and their setters, dispatchEffectByActorType (per
// frame), runActorEffectCommand (runs one effect command). Also the model animation cache (load_model_animation)
// and the objective check handles (addBooleanCountHandle, addTimerHandle, checkObjectiveHandles).
#include <stdint.h>
#include "rs64_native.h"
#include <stddef.h>
#include "common.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "main/npc_slots.h"

struct UnkScriptCursor {
    u8 *name;
    u8 pad04[0x18 - sizeof(u8 *)];
    u8 kind;
};

struct UnkModelAnimation {
    void *anim;
    char name[0x20];
};

struct UnkScriptCursor gActorType4NameMsg;
struct UnkModelAnimation gModelAnimationCache[16];

#include "level_objectives.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/math_vec_trig.h"
#include "main/npc_cues_emitters.h"
#include "main/terrain_sampling.h"
#include "main/random_numbers.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/model_animation.h"
#include "main/dat_file_loading.h"
#include "main/string_utils.h"
#include "main/model_projection_helpers.h"
#include "main/craft_npc_spawning.h"
#include "main/matrix_frame_math.h"

#include "fp_asm_helpers.h"

struct UnkType1Vec3 {
    s32 v[3];
};

struct UnkType1Sub {
    struct UnkType1Vec3 dir;
    f32 returnTurnRate;
    f32 turnRate;
    f32 speed;
    s32 wanderTimer;
    f32 wanderAngle;
    f32 wanderAngleRange;
    f32 wanderInterval;
    f32 wanderIntervalRange;
    f32 wanderTurnRate;
    s32 target;
    u8 turning;
    u8 turnDone;
    u8 pad36[2];
    f32 heightOffset;
    u8 pad3C[0xC];
    f32 pathSpeed;
    u8 pad4C[0x14];
    f32 bobAmplitude;
    u8 pad64[0x18];
    f32 bobRollFactor;
    u8 pad80[0x4C];
    f32 maxTurnAngle;
};

struct UnkType1Actor {
    u8 pad000[16];
    struct UnkType1Sub sub;
    u8 pad0D8[0x24];
    s32 tiltRate;
    f32 tilt;
    u8 waitBooleanIdx;
    u8 waitBooleanValue;
    u8 waitCountIdx;
    s32 waitCountMin;
    f32 waitTime;
    u16 flags;
    u8 moveType;
    u8 pad113[offsetof(struct ActorObject, npcSlot) - offsetof(struct ActorObject, moveType) - 1];
    u16 npcSlot;
    u8 pad19A[offsetof(struct ActorObject, status) - offsetof(struct ActorObject, npcSlot) - 2];
    u8 finished;
};

struct UnkType1RampTarget {
    u8 pad00[0x24];
    f32 length;
};

struct UnkType1Ramp {
    u8 pad00[0x24];
    u32 node;
    u8 pad28[4];
    f32 paramRate;
    u8 pad30[0x18];
    f32 pathSpeed;
    f32 rampStartSpeed;
    f32 targetSpeed;
    f32 rampDelta;
    f32 rampProgress;
    f32 rampRate;
};

struct UnkScriptToken {
    s32 type;
    f32 a;
    f32 b;
    s32 strOffset;
};

struct UnkScriptTokenBlock {
    u8 pad00[0x54];
    struct UnkScriptToken tokens[8];
};

struct UnkScriptOwner {
    u8 pad000[offsetof(struct ActorObject, status.b.unk1)];
    u8 unk1A5;
};

struct UnkScriptLevelItem {
    u8 pad00[0x50];
    s32 unk50;
};

struct UnkScriptActor {
    u8 pad000[0x14];
    f32 rotZ;
    u8 pad018[0xC];
    u32 node;
    u32 nextNode;
    u8 pad02C[8];
    s32 nodesPassed;
    u8 pad038[0xCC];
    f32 waitTime;
};


static inline u8 getScriptObjectiveBoolean(struct UnkScriptOwner *owner, s32 idx) {
    if (idx == 0) {
        return 1;
    }
    if (idx <= 0x80) {
        return gObjectiveBooleans[idx - 1] != 0;
    }
    return returnZero_800F3258(owner, idx);
}

s32 resolveScriptedNameTokenList(struct UnkScriptOwner *owner, struct UnkScriptActor *actor) {
    struct UnkScriptActor *act = actor; // needed to match: the copy puts act in s1 and str in s2
    char *str;
    char buf[0x40];
    s32 i;
    s32 idx;
    struct UnkScriptToken *tok;
    struct UnkScriptLevelItem *item;

    tok = ((struct UnkScriptTokenBlock *)(uintptr_t)act->node)->tokens;
    for (i = 0; i < 8; i++) {
        str = (char *)(uintptr_t)act->node + tok->strOffset;
        switch (tok->type) {
            case 1:
                if ((s32)tok->a < act->nodesPassed) {
                    break;
                }
                goto end;
            case 2:
                if (getScriptObjectiveBoolean(owner, (s32)tok->a) != (s32)tok->b) {
                    break;
                }
                goto copy;
            case 3:
                idx = (s32)tok->a;
                if (idx > 0) {
                    if (gObjectiveCounts[idx - 1] < (s32)tok->b) {
                        break;
                    }
                    goto copy;
                }
                break;
            case 4:
                copyRandomPipeDelimitedField(str, buf);
                goto lookup;
            case 5:
            copy:
                copyPipeDelimitedField(str, 0, buf);
            lookup:
                act->nextNode = (u32)(uintptr_t)getLevelDatItemByName(buf);
                act->nodesPassed = 0;
                return 1;
            case 6:
                if ((s32)tok->a == 1) {
                    owner->unk1A5 = 1;
                }
                return 0;
            case 7:
                copyPipeDelimitedField(str, 0, buf);
                item = getLevelDatItemByName(buf);
                act->nextNode = (u32)(uintptr_t)item;
                act->nodesPassed = 0;
                act->waitTime = tok->a;
                if (item->unk50 == 1) {
                    act->rotZ += 180.0f;
                }
                return 1;
            default:
                act->nextNode = act->node;
                return 1;
        }
        tok++;
    }
end:
    act->nextNode = act->node;
    return 1;
}

struct UnkVec3f {
    f32 v[3];
};

struct UnkNpcFrame {
    struct UnkVec3f pos;
    struct UnkVec3f fwd;
    struct UnkVec3f up;
    struct UnkVec3f vel;
};

void vec3Cross(Vec3f, Vec3f, Vec3f);
void orthonormalizeFrame(Mat4x3);
extern u8 D_main_bss_80138058[];

struct UnkVec4f {
    f32 v[4];
};

struct UnkOrientState {
    u8 pad00[0x14];
    f32 rotZ;
    u8 pad18[0x30];
    f32 pathSpeed;
    u8 pad4C[0x14];
    f32 bobAmplitude;
    f32 bobAmplitudeOverride;
    f32 bobAmplitudeCur;
    f32 bobAmplitudeRate;
    f32 bobRampTime;
    f32 bobPhaseRate;
    f32 rollRate;
    f32 bobRollFactor;
    f32 bobPhase;
    f32 bobPhaseTarget;
    f32 bobPhaseTimer;
    f32 bobPhaseProgress;
    f32 bobPhaseDelta;
    f32 bobPhaseStart;
    f32 roll;
    f32 rollTarget;
    f32 rollTimer;
    f32 rollProgress;
    f32 rollDelta;
    f32 rollStart;
    f32 prevPointX;
    f32 prevPointY;
    f32 prevPointZ;
    struct UnkVec4f turnQuat;
    f32 maxTurnAngle;
};

f32 cosf(f32);


void computeRandomizedOrientationFrame(void *actor UNUSED, struct UnkOrientState *s, struct UnkNpcFrame *m, f32 dt) {
    struct UnkVec4f q;
    struct UnkVec3f rot;
    struct UnkVec3f off;
    struct UnkVec3f delta;
    struct UnkVec3f p;
    struct UnkVec3f axis;
    struct UnkVec4f q2;
    struct UnkVec4f q3;
    f32 target;
    f32 r;
    f32 ang;
    f32 diff;
    f32 t;

    if (s->bobAmplitude == 0.0f && s->bobAmplitudeOverride == 0.0f && s->bobAmplitudeCur == 0.0f) {
        goto reset;
    }
    if (s->bobAmplitudeOverride != 0.0f) { // needed to match: gives the target=bobAmplitudeOverride mov.s copy
        target = s->bobAmplitudeOverride;
    } else {
        target = s->bobAmplitude;
    }
    if (s->bobAmplitudeCur != target) {
        if (s->bobAmplitudeRate == 0.0f) {
            if (s->bobRampTime != 0.0f) {
                s->bobAmplitudeRate = fabsf(target - s->bobAmplitudeCur) / s->bobRampTime;
            } else {
                s->bobAmplitudeRate = 100000.0f;
            }
        }
        if (s->bobAmplitudeCur < target) {
            s->bobAmplitudeCur = s->bobAmplitudeCur + s->bobAmplitudeRate * dt;
            if (target - 0.01f < s->bobAmplitudeCur) {
                s->bobAmplitudeCur = target;
                s->bobAmplitudeRate = 0.0f;
            }
        } else {
            s->bobAmplitudeCur = s->bobAmplitudeCur - s->bobAmplitudeRate * dt;
            if (s->bobAmplitudeCur < target + 0.01f) {
                s->bobAmplitudeCur = target;
                s->bobAmplitudeRate = 0.0f;
            }
        }
    }
    s->bobPhaseTimer -= dt;
    if (s->bobPhaseTimer <= 0.0f) {
        s->bobPhaseTimer = 120.0f;
        {
            f32 x = ((f32)(rand() & 0x7F) - 64.0f) / 160.0f;
            f32 k = 0.1f; // needed to match: 0.1f loaded before the abs.s
            r = fabsfAsm(x) + k;
        }
        if (0.0f < s->bobPhaseDelta) {
            s->bobPhaseTarget -= r;
            if (s->bobPhaseTarget < 0.0f) {
                s->bobPhaseTarget = 0.0f;
            }
        } else {
            s->bobPhaseTarget += r;
            if (1.0f < s->bobPhaseTarget) {
                s->bobPhaseTarget = 1.0f;
            }
        }
        s->bobPhaseProgress = 0.0f;
        s->bobPhaseStart = s->bobPhase;
        s->bobPhaseDelta = s->bobPhaseTarget - s->bobPhaseStart; // needed to match: re-read of bobPhaseStart orders the loads
    }
    if (s->bobPhase != s->bobPhaseTarget) {
        s->bobPhaseProgress += s->bobPhaseRate * (s->pathSpeed * 0.25f);
        if (1.0f <= s->bobPhaseProgress) {
            s->bobPhaseTimer = 0.0f;
            s->bobPhase = s->bobPhaseTarget;
        } else {
            s->bobPhase = s->bobPhaseStart + (1.0f - cosf(s->bobPhaseProgress * 3.1415927f)) * 0.5f * s->bobPhaseDelta;
        }
    } else {
        s->bobPhaseTimer = 0.0f;
    }
    s->rollTimer -= dt;
    if (s->rollTimer <= 0.0f) {
        {
            f32 k = 10.0f; // needed to match: 10.0f loaded after the 120.0f
            s->rollTimer = 120.0f;
            if (s->rollDelta < 0.0f) {
                ang = fabsf(((f32)(rand() & 0x7F) - 64.0f) / 0.3764706f) + k;
            } else {
                ang = -(fabsf(((f32)(rand() & 0x7F) - 64.0f) / 0.3764706f) + k);
            }
        }
        ang *= s->pathSpeed * 0.25f;
        s->rollTarget = floatModulo(s->roll + ang + 360.0f, 360.0f);
        s->rollProgress = 0.0f;
        s->rollStart = s->roll;
        diff = fabsfAsm(s->rollTarget - s->rollStart); // needed to match: rollStart, not roll
        if (180.0f < diff) {
            diff = 360.0f - diff;
        }
        t = floatModulo(s->rollStart + diff, 360.0f);
        if (t < s->rollTarget - 1.0f || s->rollTarget + 1.0f < t) {
            diff = -diff;
        }
        s->rollDelta = diff;
    }
    if (s->roll != s->rollTarget) {
        s->rollProgress += s->rollRate;
        if (1.0f <= s->rollProgress) {
            s->rollTimer = 0.0f;
            s->roll = s->rollTarget;
        } else {
            s->roll = s->rollStart + (1.0f - cosf(s->rollProgress * 3.1415927f)) * 0.5f * s->rollDelta;
        }
    } else {
        s->rollTimer = 0.0f;
    }
    s->roll = floatModulo(s->roll, 360.0f);
    off.v[0] = 0.0f;
    off.v[1] = cosf(s->bobPhase * 3.1415927f) * s->bobAmplitudeCur * 0.25f;
    if (s->rotZ * (s->bobRollFactor * (s->pathSpeed * 0.25f)) < 90.0f) {
        off.v[1] *= cosf(s->rotZ * (s->bobRollFactor * (s->pathSpeed * 0.25f)) * 0.017453292f);
    } else {
        off.v[1] = 0.0f;
    }
    off.v[1] *= s->pathSpeed * 0.25f;
    off.v[2] = 0.0f;
    quatFromAxisAngle(q.v, m->fwd.v, -s->roll);
    rotateVec3ByQuat(q.v, off.v, rot.v);
    m->pos.v[0] += rot.v[0];
    m->pos.v[1] += rot.v[1];
    m->pos.v[2] += rot.v[2];
    p.v[0] = m->vel.v[0] + rot.v[0];
    p.v[1] = m->vel.v[1] + rot.v[1];
    p.v[2] = m->vel.v[2] + rot.v[2];
    delta.v[0] = p.v[0] - s->prevPointX;
    delta.v[1] = p.v[1] - s->prevPointY;
    delta.v[2] = p.v[2] - s->prevPointZ;
    s->prevPointX = p.v[0];
    s->prevPointY = p.v[1];
    s->prevPointZ = p.v[2];
    if (vec3Length(p.v) > 0.00001f && vec3Length(delta.v) > 0.00001f) {
        normalize_vector(p.v);
        normalize_vector(delta.v);
        vec3Cross(axis.v, delta.v, m->fwd.v);
        ang = acosfApprox(vec3Dot(p.v, m->fwd.v)) * 57.29578f;
        ang *= s->pathSpeed * 0.25f;
        quatFromAxisAngle(q2.v, axis.v, -ang);
        if (s->maxTurnAngle < ang) {
            slerpQuaternions(s->turnQuat.v, q2.v, s->maxTurnAngle / ang, q3.v);
            q2 = q3;
        }
        s->turnQuat = q2;
        rotateVec3ByQuat(q2.v, m->fwd.v, delta.v);
        m->fwd = delta;
        rotateVec3ByQuat(q2.v, m->up.v, delta.v);
        m->up = delta;
        orthonormalizeFrame((void *)m);
    }
    return;
reset:
    quatFromCardinalAxis(s->turnQuat.v, 2, 0.0f);
    s->prevPointX = 0.0f;
    s->prevPointY = 0.0f;
    s->prevPointZ = 0.0f;
}

union UnkWord {
    s32 i;
    f32 f;
};

struct UnkEffectCmd {
    u16 type;
    u8 pad02[0x26];
    s32 condBooleanIdx;
    s32 condCountIdx;
    s32 condCountMin;
    s32 addCountIdx;
    s32 addCountAmount;
    s32 setBooleanIdx;
    s32 setBooleanValue;
    union UnkWord p[6];
};

struct UnkEffectEvent {
    union UnkWord u0;
    union UnkWord u4;
    union {
        f32 f;
        struct {
            u8 a;
            u8 b;
            u8 c;
            u8 d;
        } b;
    } u8_;
    f32 u0C;
    f32 u10;
    f32 u14;
    u8 kind;
};

struct UnkEffectActor {
    u8 pad000[16];
    struct UnkType1Ramp ramp;
    f32 bobAmplitude;
    u8 pad06C[0xC];
    f32 bobRampTime;
    u8 pad07C[0x80];
    f32 tiltRate;
    f32 tilt;
    u8 pad104[0xC];
    u16 flags;
    u8 pad112[offsetof(struct ActorObject, targeting.retargetTimer) - offsetof(struct ActorObject, actorFlags) - 2];
    s32 unk124;
    u8 pad128[offsetof(struct ActorObject, targeting.forcedTargetName) - offsetof(struct ActorObject, targeting.retargetTimer) - 4];
    void *unk128;
    u8 unk12C;
    u8 unk12D;
    u8 pad12E[offsetof(struct ActorObject, npcSlot) - offsetof(struct ActorObject, targeting.altModeOverride) - 1];
    u16 npcSlot;
    u8 pad19A[offsetof(struct ActorObject, status.b.unk1) - offsetof(struct ActorObject, npcSlot) - 2];
    u8 unk1A5;
    u8 unk1A6;
};




static inline void applyRampCmd(struct UnkEffectActor *actor, struct UnkEffectCmd *cmd) {
    struct UnkEffectCmd *c1 = cmd;
    struct UnkType1Ramp *r;

    if (actor->flags & 0x20) {
        return;
    }
    r = &actor->ramp;

    if (cmd->p[1].i != 0) {
        r->targetSpeed = r->pathSpeed * cmd->p[0].f;
    } else {
        r->targetSpeed = cmd->p[0].f;
    }
    if (r->targetSpeed <= 0.0f) {
        r->targetSpeed = 0.1f;
    }
    r->rampStartSpeed = r->pathSpeed;
    r->rampDelta = r->targetSpeed - r->pathSpeed;
    if (r->rampDelta != 0.0f) {
        r->rampProgress = 0.0f;
        if (0.0f < c1->p[2].f) {
            r->rampRate = 1.0f / c1->p[2].f;
        } else {
            r->pathSpeed = r->targetSpeed;
            r->paramRate = r->targetSpeed / ((struct UnkType1RampTarget *)(uintptr_t)r->node)->length;
        }
    }
}

static inline void applyScaleCmd(struct UnkEffectActor *actor, struct UnkEffectCmd *cmd) {
    struct UnkEffectCmd *c1 = cmd;

    if (cmd->p[1].i == 0) {
        actor->bobAmplitude = cmd->p[0].f * 0.25f;
    } else {
        actor->bobAmplitude *= cmd->p[0].f * 0.25f;
    }
    actor->bobRampTime = c1->p[2].f;
}

s32 runActorEffectCommand(struct UnkEffectActor *actor, struct UnkEffectCmd *cmd) {
    struct UnkEffectEvent ev;
    u8 *str;
    struct UnkEffectCmd *c = cmd;
    struct UnkEffectCmd *c2;

    if (c->condBooleanIdx != 0 && !getScriptObjectiveBoolean((struct UnkScriptOwner *)actor, c->condBooleanIdx)) {
        return 0;
    }
    if (c->condCountIdx != 0 && gObjectiveCounts[c->condCountIdx - 1] < c->condCountMin) {
        return 0;
    }
    if (c->setBooleanIdx != 0) {
        gObjectiveBooleans[c->setBooleanIdx - 1] = c->setBooleanValue;
    }
    if (c->addCountIdx != 0) {
        gObjectiveCounts[c->addCountIdx - 1] += c->addCountAmount;
    }
    switch (cmd->type) {
        case 0x1A:
            ev.kind = 0;
            ev.u0.i = cmd->p[0].i;
            ev.u4.f = cmd->p[1].f;
            ev.u8_.f = cmd->p[2].f;
            ev.u0C = cmd->p[3].f;
            ev.u10 = cmd->p[4].f;
            ev.u14 = cmd->p[5].f;
            slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&ev);
            return 0;
        case 0x1B:
            applyRampCmd(actor, cmd);
            break;
        case 0x1C:
            if (actor->flags & 0x20) {
                return 0;
            }
            applyScaleCmd(actor, cmd);
            break;
        case 0x1D:
            if (cmd->p[0].i != 0) {
                actor->unk1A5 = 1;
            }
            actor->unk1A6 = 1;
            break;
        case 0x20:
            actor->unk12C = cmd->p[0].i;
            actor->unk12D = cmd->p[1].i;
            setEffectIntensity((struct ActorObject *)actor, cmd->p[4].f);
            str = (u8 *)(cmd->p[2].i + (s32)cmd);
            if (*str == 0 || *str == '-') {
                actor->unk128 = NULL;
            } else {
                actor->unk128 = str;
            }
            actor->unk124 = 0;
            ev.kind = 4;
            ev.u0.i = cmd->p[3].i;
            ev.u4.f = cmd->p[4].f;
            slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&ev);
            return 0;
        case 0x22:
            if (actor->flags & 0x20) {
                return 0;
            }
            ev.kind = 1;
            ev.u0.f = cmd->p[0].f;
            c2 = cmd;
            if (c2->p[1].i != 0 && gObjectiveBooleans[c2->p[1].i - 1] == c2->p[2].i) {
                ev.u8_.b.b = 0;
                ev.u8_.b.c = 0;
            } else {
                ev.u8_.b.b = c2->p[1].i;
                ev.u8_.b.c = c2->p[2].i;
            }
            if (c2->p[3].i != 0 && gObjectiveCounts[c2->p[3].i - 1] >= c2->p[4].i) {
                ev.u8_.b.a = 0;
                ev.u4.i = 0;
            } else {
                ev.u8_.b.a = c2->p[3].i;
                ev.u4.i = c2->p[4].i;
            }
            if (ev.u0.f == 0.0f && ev.u8_.b.a == 0 && ev.u8_.b.b == 0) {
                return 0;
            }
            slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&ev);
            break; // needed to match: break (not return 0) keeps this copy of the call as the cross-jump target
        case 0x23:
            if (cmd->p[0].i != 0) {
                actor->tiltRate = 1.0f / cmd->p[1].f;
                actor->tilt = 0.0f;
            } else {
                actor->tiltRate = -1.0f / cmd->p[1].f;
                actor->tilt = 1.0f;
            }
            break;
        case 0x4E:
            gActorType4NameMsg.kind = 7;
            gActorType4NameMsg.name = (u8 *)(cmd->p[0].i + (s32)cmd);
            return 1;
    }
    return 0;
}

/* One timed event of a type-1 animation: when splineT reaches `time`, command `cmdIdx` runs. */
struct UnkType1Event {
    f32 time;
    u16 unk4;
    u16 cmdIdx;
};

/* Entry of the table at (u8 *)src + 0xD4 + src->cmdTableOffset. */
struct UnkType1CmdRef {
    u16 unk0;
    u16 idx;
};

struct UnkType1Src {
    u8 pad00[0x10];
    u8 spline[0xC];
    s32 unk1C;
    u32 unk20;
    f32 length;
    s32 eventCount;
    u32 events;
    u8 pad30[0x10];
    s32 addCountIdx;
    s32 addCountAmount;
    s32 setBooleanIdx;
    s32 setBooleanValue;
    s32 unk50;
    u8 pad54[0x84];
    s32 cmdTableOffset;
};

#define TYPE1_POINTS(n) ((struct UnkType1Vec3 *)(uintptr_t)(n)->unk20)
#define TYPE1_EVENTS(n) ((struct UnkType1Event *)(uintptr_t)(n)->events)

struct UnkType1Anim {
    s32 unk00;
    u32 unk04;
    u32 unk08;
    f32 rotX;
    f32 rotY;
    f32 rotZ;
    struct UnkVec3f groundNormal;
    u32 node;
    u32 nextNode;
    f32 paramRate;
    f32 splineT;
    s32 nodesPassed;
    f32 heightOffset;
    s32 nextEventIdx;
    f32 nextEventTime;
    f32 splineArg;
    f32 pathSpeed;
    f32 rampStartSpeed;
    f32 targetSpeed;
    f32 rampDelta;
    f32 rampProgress;
    f32 rampRate;
    f32 bobAmplitude;
    f32 bobAmplitudeOverride;
    f32 bobAmplitudeCur;
    f32 bobAmplitudeRate;
    f32 bobRampTime;
    f32 bobPhaseRate;
    f32 rollRate;
    f32 bobRollFactor;
    f32 bobPhase;
    f32 bobPhaseTarget;
    f32 bobPhaseTimer;
    u8 pad8C[4];
    f32 bobPhaseDelta;
    u8 pad94[4];
    f32 roll;
    f32 rollTarget;
    f32 rollTimer;
    u8 padA4[4];
    f32 rollDelta;
    u8 padAC[4];
    f32 prevPointX;
    f32 prevPointY;
    f32 prevPointZ;
    f32 turnQuat[4];
    f32 maxTurnAngle;
    struct UnkVec3f splinePos;
    f32 offsetDist;
    f32 offsetAngle;
    f32 pushAngle;
    f32 pushDist;
    f32 pushProgress;
    f32 pushRate;
    f32 tiltRate;
    f32 tilt;
    u8 waitBooleanIdx;
    u8 waitBooleanValue;
    u8 waitCountIdx;
    u8 padFF;
    s32 waitCountMin;
    f32 waitTime;
};

struct UnkSlotEvent5 {
    u16 srcSlot;
    u16 owner;
    u16 damageKind;
    u16 amount;
    void *hit;
};

/* The level DAT header: +0x3C is the type-7 entry table (effect commands). */
struct UnkType1LevelDat {
    u8 pad00[0x3C];
    u32 cmds;
};

void placeOnSplineWithOrientation(void *, void *, void *, void *, f32, f32, f32);
f32 sinf(f32);

#define TYPE1_WAITING(s) ((s)->waitBooleanIdx | (s)->waitCountIdx)

s32 executeActorType1Effect(struct UnkType1Actor *actor, f32 dt) {
    Mat4x3 rm;
    struct UnkVec3f prev;
    struct UnkEffectEvent msg;
    struct UnkType1Anim *s;
    struct UnkNpcFrame *m;
    u8 stop;
    u8 fired;
    f32 t;

    s = (struct UnkType1Anim *)&actor->sub;
    stop = 0;
    m = getNpcFrame(actor->npcSlot);
    prev = s->splinePos;
    fired = 0;
    t = s->waitTime;
    if (t != 0.0f || TYPE1_WAITING(s) != 0) { /* waitBooleanIdx and waitCountIdx tested as one word */
        if (t > 0.0f) {
            t -= dt;
            s->waitTime = t;
            if (t > 0.0f) {
                goto stopped;
            }
            s->waitTime = 0.0f;
        }
        if (s->waitBooleanIdx != 0 && gObjectiveBooleans[s->waitBooleanIdx - 1] != s->waitBooleanValue) {
            stop = 1;
            goto anim;
        }
        if (s->waitCountIdx != 0 && gObjectiveCounts[s->waitCountIdx - 1] < s->waitCountMin) {
        stopped:
            stop = 1;
            goto anim;
        }
        if (actor->flags & 2) {
            s->waitCountIdx = 0;
            s->waitBooleanIdx = 0;
            msg.kind = 3;
            slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&msg);
        }
    }
    if (s->pathSpeed != s->targetSpeed) {
        s->rampProgress += s->rampRate * dt;
        if (s->rampProgress >= 1.0f) {
            s->pathSpeed = s->targetSpeed;
        } else {
            s->pathSpeed = s->rampStartSpeed + sinf(s->rampProgress * 3.1415927f * 0.5f) * s->rampDelta;
        }
        s->paramRate = s->pathSpeed / ((struct UnkType1Src *)(uintptr_t)s->node)->length;
        if (actor->flags & 1) {
            msg.kind = 2;
            msg.u0.f = s->pathSpeed;
            slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&msg);
        }
    }
    s->splineT += s->paramRate * dt;
    if (s->splineT > 1.0f) {
        struct UnkType1Src *cur;
        struct UnkType1Src *nx;
        f32 saved;
        s->nodesPassed++;
        cur = (struct UnkType1Src *)(uintptr_t)s->node;
        if (cur->addCountIdx != 0) {
            gObjectiveCounts[cur->addCountIdx - 1] += cur->addCountAmount;
        }
        if (cur->setBooleanIdx != 0) {
            gObjectiveBooleans[cur->setBooleanIdx - 1] = cur->setBooleanValue;
        }
        /* the callers saw a u8 return */
        if (!(u8)resolveScriptedNameTokenList((struct UnkScriptOwner *)actor, (struct UnkScriptActor *)s)) {
            actor->finished = 1;
            return 0;
        }
        nx = (struct UnkType1Src *)(uintptr_t)s->nextNode;
        s->splineT = (s->splineT - 1.0f) / s->paramRate * (s->pathSpeed / nx->length);
        saved = s->rotZ;
        {
            f32 dd = nx->length;
            s->paramRate = s->pathSpeed / dd;
        }
        s->node = (u32)(uintptr_t)nx;
        s->nextNode = 0;
        s->unk00 = nx->unk1C;
        s->unk04 = ((struct UnkType1Src *)(uintptr_t)s->node)->unk20;
        s->unk08 = (u32)(uintptr_t)(TYPE1_POINTS((struct UnkType1Src *)(uintptr_t)s->node) + s->unk00);
        setupActorAnchorTransformType1(s, ((struct UnkType1Src *)(uintptr_t)s->node)->spline, &s->splinePos, &s->rotX,
                                       s->splineT);
        s->rotZ = saved;
        s->nextEventIdx = 0;
        if (((struct UnkType1Src *)(uintptr_t)s->node)->eventCount != 0) {
            s->nextEventTime = TYPE1_EVENTS((struct UnkType1Src *)(uintptr_t)s->node)->time;
        } else {
            s->nextEventTime = 10.0f;
        }
    }
anim:
    placeOnSplineWithOrientation(s, ((struct UnkType1Src *)(uintptr_t)s->node)->spline, &s->splinePos, &s->rotX, s->splineArg, 1.0f, s->splineT);
    m->vel.v[0] = (s->splinePos.v[0] - prev.v[0]) / dt;
    m->vel.v[1] = (s->splinePos.v[1] - prev.v[1]) / dt;
    m->vel.v[2] = (s->splinePos.v[2] - prev.v[2]) / dt;
    buildRotationMatrixZ(rm, s->rotZ);
    rotateMat34X(rm, s->rotX);
    rotateMat34Y(rm, s->rotY);
    m->up.v[0] = rm[0][1];
    m->up.v[1] = rm[1][1];
    m->up.v[2] = rm[2][1];
    m->fwd.v[0] = rm[0][2];
    m->fwd.v[1] = rm[1][2];
    m->fwd.v[2] = rm[2][2];
    if (actor->flags & 8) {
        struct UnkVec3f up = { { 0.0f, 1.0f, 0.0f } };
        Vec3f c1;
        Vec3f c2;
        Vec4f q;
        vec3Cross(c1, m->up.v, m->fwd.v);
        vec3Cross(c2, up.v, c1);
        normalize_vector(c2);
        vec3Cross(up.v, c1, c2);
        normalize_vector(up.v);
        quatFromAxisAngle(q, c1, asinfApprox(vec3Dot(m->fwd.v, up.v)) * 57.29578f);
        rotateVec3ByQuat(q, m->up.v, up.v);
        m->up = up;
        rotateVec3ByQuat(q, m->fwd.v, up.v);
        m->fwd = up;
    }
    if (s->splineT >= s->nextEventTime) {
        struct UnkType1Src *p = (struct UnkType1Src *)(uintptr_t)s->node;
        s32 idx;
        /* the table sits at a byte offset from the source */
        struct UnkType1CmdRef *tb = (struct UnkType1CmdRef *)((u8 *)p + (p->cmdTableOffset + 0xD4));
        fired = runActorEffectCommand((struct UnkEffectActor *)actor,
                                         (struct UnkEffectCmd *)(uintptr_t)((u32 *)(uintptr_t)((struct UnkType1LevelDat *)gLevelDat.file)->cmds)[tb[TYPE1_EVENTS(p)[s->nextEventIdx].cmdIdx].idx]);
        idx = s->nextEventIdx + 1;
        s->nextEventIdx = idx;
        if (idx < ((struct UnkType1Src *)(uintptr_t)s->node)->eventCount) {
            s->nextEventTime = TYPE1_EVENTS((struct UnkType1Src *)(uintptr_t)s->node)[idx].time;
        } else {
            s->nextEventTime = 10.0f;
        }
    }
    if (s->offsetDist > 0.0f) {
        Vec3f off;
        Vec3f v;
        Vec4f q;
        v[0] = 0.0f;
        v[1] = s->offsetDist * 0.25f;
        v[2] = 0.0f;
        quatFromAxisAngle(q, m->fwd.v, -s->offsetAngle);
        rotateVec3ByQuat(q, v, off);
        m->pos.v[0] = s->splinePos.v[0] + off[0];
        m->pos.v[1] = s->splinePos.v[1] + off[1];
        m->pos.v[2] = s->splinePos.v[2] + off[2];
    } else {
        m->pos = s->splinePos;
    }
    if (s->pushDist > 0.0f) {
        s->pushProgress += dt * s->pushRate;
        if (s->pushProgress < 1.0f) {
            Vec3f w;
            Vec4f q;
            f32 k;
            w[2] = 0.0f;
            w[0] = 0.0f;
            k = 1.0f - (cosf((s->pushProgress + s->pushProgress) * 3.1415927f) + 1.0f) * 0.5f;
            w[1] = -s->pushDist * k;
            quatFromAxisAngle(q, m->fwd.v, s->pushAngle);
            rotateVec3ByQuat(q, w, w);
            m->pos.v[0] += w[0];
            m->pos.v[1] += w[1];
            m->pos.v[2] += w[2];
            if (sampleTerrainHeightAtWorldXz(m->pos.v[0], m->pos.v[2], D_main_bss_80138058, 0) < m->pos.v[1]) {
                struct UnkSlotEvent5 msg2;
                msg2.srcSlot = 0xFFFF;
                msg2.owner = 0xFFFF;
                msg2.damageKind = 7;
                msg2.amount = 0xFFFF;
                msg2.hit = 0;
                slotDispatcherIter(actor->npcSlot, 5, (UNIDENTIFIED_TYPE *)&msg2);
            }
        } else {
            s->pushDist = 0.0f;
        }
    }
    if (!stop) {
        computeRandomizedOrientationFrame(actor, (struct UnkOrientState *)s, m, dt);
    }
    if (s->tilt != 0.0f || s->tiltRate != 0.0f) {
        Vec3f w;
        Vec4f q;
        f32 *ax;
        if (s->tiltRate > 0.0f) {
            s->tilt += s->tiltRate * dt;
            if (s->tilt > 1.0f) {
                s->tilt = 1.0f;
                s->tiltRate = 0.0f;
            }
        } else if (s->tiltRate < 0.0f) {
            s->tilt += s->tiltRate * dt;
            if (s->tilt < 0.0f) {
                s->tilt = 0.0f;
                s->tiltRate = 0.0f;
            }
        }
        ax = w;
        vec3Cross(ax, m->up.v, m->fwd.v);
        if (((struct UnkType1Src *)(uintptr_t)s->node)->unk50 == 0) {
            quatFromAxisAngle(q, ax, acosfApprox(cosf(s->tilt * 3.1415927f)) * 57.29578f * 0.5f);
        } else {
            quatFromAxisAngle(q, ax, -acosfApprox(cosf(s->tilt * 3.1415927f)) * 57.29578f * 0.5f);
        }
        rotateVec3ByQuat(q, m->fwd.v, w);
        m->fwd = *(struct UnkVec3f *)w;
        rotateVec3ByQuat(q, m->up.v, w);
        m->up = *(struct UnkVec3f *)w;
    }
    if (fired) {
        slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&gActorType4NameMsg);
        return 1;
    }
    if (actor->flags & 4) {
        if (!(actor->flags & 0x10)) {
            m->pos.v[1] = sampleTerrainHeightAtWorldXz(m->pos.v[0], m->pos.v[2], D_main_bss_80138058, 0) - s->heightOffset * 0.25f;
        } else {
            f32 terr[10];
            struct UnkVec3f c;
            Vec4f q;
            f32 ang;
            m->pos.v[1] = sampleTerrainSurfaceAtWorldXz(m->pos.v[0], m->pos.v[2], D_main_bss_80138058, terr) -
                          s->heightOffset * 0.25f;
            ang = acosfApprox(vec3Dot(s->groundNormal.v, &terr[3])) * 57.29578f;
            if (ang > 0.0001f) {
                if (dt * 30.0f < ang) {
                    ang = dt * 30.0f;
                }
                vec3Cross(c.v, s->groundNormal.v, &terr[3]);
                quatFromAxisAngleSafe(q, c.v, ang);
                rotateVec3ByQuat(q, s->groundNormal.v, c.v);
                s->groundNormal = c;
            } else {
                s->groundNormal = *(struct UnkVec3f *)&terr[3];
            }
            ang = acosfApprox(vec3Dot(s->groundNormal.v, m->up.v)) * 57.29578f;
            if (ang > 0.0001f) {
                vec3Cross(c.v, m->up.v, s->groundNormal.v);
                quatFromAxisAngleSafe(q, c.v, ang);
                rotateVec3ByQuat(q, m->fwd.v, c.v);
                m->fwd = c;
                rotateVec3ByQuat(q, m->up.v, c.v);
                m->up = c;
            }
        }
    } else if (actor->flags & 0x10) {
        f32 terr[10];
        struct UnkVec3f c;
        Vec4f q;
        f32 ang;
        sampleTerrainSurfaceAtWorldXz(m->pos.v[0], m->pos.v[2], D_main_bss_80138058, terr);
        ang = acosfApprox(vec3Dot(s->groundNormal.v, &terr[3])) * 57.29578f;
        if (ang > 0.0001f) {
            if (dt * 30.0f < ang) {
                ang = dt * 30.0f;
            }
            vec3Cross(c.v, s->groundNormal.v, &terr[3]);
            quatFromAxisAngleSafe(q, c.v, ang);
            rotateVec3ByQuat(q, s->groundNormal.v, c.v);
            s->groundNormal = c;
        } else {
            s->groundNormal = *(struct UnkVec3f *)&terr[3];
        }
        ang = acosfApprox(vec3Dot(s->groundNormal.v, m->up.v)) * 57.29578f;
        if (ang > 0.0001f) {
            vec3Cross(c.v, m->up.v, s->groundNormal.v);
            quatFromAxisAngleSafe(q, c.v, ang);
            rotateVec3ByQuat(q, m->fwd.v, c.v);
            m->fwd = c;
            rotateVec3ByQuat(q, m->up.v, c.v);
            m->up = c;
        }
    }
    return 0;
}

struct UnkType2Target {
    u8 pad00[0x10];
    struct UnkVec3f pos;
    f32 radius;
    u8 pad20[8];
    struct UnkVec3f size;
};

struct UnkType2Sub {
    struct UnkVec3f dir;
    f32 returnTurnRate;
    f32 turnRate;
    f32 speed;
    f32 wanderTimer;
    f32 wanderAngle;
    f32 wanderAngleRange;
    f32 wanderInterval;
    f32 wanderIntervalRange;
    f32 wanderTurnRate;
    u32 target;
    u8 turning;
    u8 turnDone;
};


void executeActorType2Effect(struct UnkType1Actor *actor, f32 dt) {
    struct UnkType2Sub *s = (struct UnkType2Sub *)&actor->sub;
    struct UnkNpcFrame *ctx;
    Vec3f d;
    struct UnkVec3f dir;
    Vec4f q;
    Vec3f axis;
    f32 len;
    f32 ang;
    f32 maxTurn;
    f32 r;
    f32 t;

    ctx = getNpcFrame(actor->npcSlot);
    t = ctx->vel.v[0]; // needed to match: vel loaded first, pos+vel in f0
    d[0] = ctx->pos.v[0] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[0];
    t = ctx->vel.v[1];
    d[1] = ctx->pos.v[1] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[1];
    t = ctx->vel.v[2];
    d[2] = ctx->pos.v[2] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[2];
    len = vec3Length(d);
    if (len == 0.0f) {
        len = 1.0f;
    }
    dir.v[0] = d[0] / len;
    dir.v[1] = d[1] / len;
    dir.v[2] = d[2] / len;
    ang = acosfApprox(vec3Dot(dir.v, ctx->fwd.v)) * 57.29578f;
    len = vec3Length(d);
    if (((struct UnkType2Target *)(uintptr_t)s->target)->radius <= len) {
        if (s->turning == 0) {
            if (s->turnDone == 0) {
                quatFromAxisAngle(q, dir.v, 180.0f);
                rotateVec3ByQuat(q, ctx->fwd.v, dir.v);
                s->dir.v[0] = -dir.v[0];
                s->dir.v[1] = -dir.v[1];
                s->dir.v[2] = -dir.v[2];
                s->turning = 1;
                s->turnDone = 0;
                s->turnRate = s->returnTurnRate;
            } else if (ang < 112.5f) {
                vec3Cross(axis, dir.v, ctx->fwd.v);
                quatFromAxisAngleSafe(q, axis, 180.0f - ang);
                rotateVec3ByQuat(q, ctx->fwd.v, s->dir.v);
                s->turning = 1;
                s->turnDone = 0;
                s->turnRate = s->returnTurnRate;
            }
        } else if (((struct UnkType2Target *)(uintptr_t)s->target)->radius + 0.25f <= len) {
            s->turning = 0;
            s->turnDone = 0;
        }
    } else {
        if (s->wanderInterval != 0.0f) {
            s->wanderTimer -= dt;
            if (s->turning == 0 && s->wanderTimer <= 0.0f) {
                s->wanderTimer = s->wanderInterval + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / s->wanderIntervalRange));
                ang = s->wanderAngle + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / s->wanderAngleRange));
                if (rand() & 1) {
                    r = ang;
                } else {
                    r = -ang;
                }
                quatFromAxisAngle(q, ctx->up.v, r);
                rotateVec3ByQuat(q, ctx->fwd.v, s->dir.v);
                s->turning = 1;
                s->turnRate = s->wanderTurnRate;
            }
        }
        s->turnDone = 0;
    }
    maxTurn = s->turnRate * 30.0f * dt;
    if (actor->flags & 4) {
        s->dir.v[1] = 0.0f;
        normalize_vector(s->dir.v);
    }
    if (s->turning != 0) {
        ang = acosfApprox(vec3Dot(s->dir.v, ctx->fwd.v)) * 57.29578f;
        if (0.01f < ang) {
            vec3Cross(axis, ctx->fwd.v, s->dir.v);
            if (maxTurn < ang) {
                ang = maxTurn;
            }
            quatFromAxisAngleSafe(q, axis, ang);
            rotateVec3ByQuat(q, ctx->fwd.v, dir.v);
            ctx->fwd = dir;
            rotateVec3ByQuat(q, ctx->up.v, dir.v);
            ctx->up = dir;
            orthonormalizeFrame((void *)ctx);
        } else {
            ctx->fwd = s->dir;
            s->turning = 0;
            s->turnDone = 1;
        }
    }
    ctx->vel.v[0] = ctx->fwd.v[0] * s->speed;
    ctx->vel.v[1] = ctx->fwd.v[1] * s->speed;
    ctx->vel.v[2] = ctx->fwd.v[2] * s->speed;
    ctx->pos.v[0] += ctx->vel.v[0] * dt;
    ctx->pos.v[1] += ctx->vel.v[1] * dt;
    ctx->pos.v[2] += ctx->vel.v[2] * dt;
    if (actor->flags & 4) {
        ctx->pos.v[1] = sampleTerrainHeightAtWorldXz(ctx->pos.v[0], ctx->pos.v[2], D_main_bss_80138058, 0);
    }
}

void executeActorType3Effect(struct UnkType1Actor *actor, f32 dt) {
    struct UnkType2Sub *s = (struct UnkType2Sub *)&actor->sub;
    struct UnkNpcFrame *ctx;
    Vec3f d;
    struct UnkVec3f e;
    Vec3f a;
    Vec4f q;
    Vec3f axis;
    f32 ang;
    f32 maxTurn;
    f32 r;
    s32 code;
    f32 t;

    ctx = getNpcFrame(actor->npcSlot);
    t = ctx->vel.v[0]; // needed to match: vel loaded first, pos+vel in f0
    d[0] = ctx->pos.v[0] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[0];
    t = ctx->vel.v[1];
    d[1] = ctx->pos.v[1] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[1];
    t = ctx->vel.v[2];
    d[2] = ctx->pos.v[2] + t - ((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[2];
    e.v[0] = ctx->pos.v[0] - (((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[0] + ((struct UnkType2Target *)(uintptr_t)s->target)->size.v[0] * 0.5f);
    e.v[1] = ctx->pos.v[1] - (((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[1] + ((struct UnkType2Target *)(uintptr_t)s->target)->size.v[1] * 0.5f);
    e.v[2] = ctx->pos.v[2] - (((struct UnkType2Target *)(uintptr_t)s->target)->pos.v[2] + ((struct UnkType2Target *)(uintptr_t)s->target)->size.v[2] * 0.5f);
    normalize_vector(e.v);
    code = 0;
    if (d[0] < 0.0f) {
        code = 1;
    } else if (((struct UnkType2Target *)(uintptr_t)s->target)->size.v[0] < d[0]) {
        code = 2;
    }
    if (d[2] < 0.0f) {
        code |= 4;
    } else if (((struct UnkType2Target *)(uintptr_t)s->target)->size.v[2] < d[2]) {
        code |= 8;
    }
    if (code != 0) {
        a[1] = 0.0f;
        switch (code) {
            case 1:
                a[2] = 0.0f;
                a[0] = 1.0f;
                break;
            case 2:
                a[2] = 0.0f;
                a[0] = -1.0f;
                break;
            case 1 | 4:
                a[2] = 0.70710677f;
                a[0] = 0.70710677f;
                break;
            case 2 | 4:
                a[0] = -0.70710677f;
                a[2] = 0.70710677f;
                break;
            case 4:
                a[0] = 0.0f;
                a[2] = 1.0f;
                break;
            case 8:
                a[0] = 0.0f;
                a[2] = -1.0f;
                break;
            case 1 | 8:
                a[0] = 0.70710677f;
                a[2] = -0.70710677f;
                break;
            case 2 | 8:
                a[2] = -0.70710677f;
                a[0] = -0.70710677f;
                break;
        }
        ang = acosfApprox(vec3Dot(e.v, ctx->fwd.v)) * 57.29578f;
        if (s->turning == 0) {
            if (s->turnDone == 0) {
                quatFromAxisAngle(q, a, 180.0f);
                rotateVec3ByQuat(q, ctx->fwd.v, e.v);
                s->dir.v[0] = -e.v[0];
                s->dir.v[1] = -e.v[1];
                s->dir.v[2] = -e.v[2];
                s->turning = 1;
                s->turnDone = 0;
                s->turnRate = s->returnTurnRate;
            } else if (ang < 112.5f) {
            turn:
                vec3Cross(axis, e.v, ctx->fwd.v);
                quatFromAxisAngleSafe(q, axis, 180.0f - ang);
                rotateVec3ByQuat(q, ctx->fwd.v, s->dir.v);
                s->turning = 1;
                s->turnDone = 0;
                s->turnRate = s->returnTurnRate;
            }
        } else if (d[0] < -0.25f || ((struct UnkType2Target *)(uintptr_t)s->target)->size.v[0] + 0.25f < d[0] || d[2] < -0.25f ||
                   ((struct UnkType2Target *)(uintptr_t)s->target)->size.v[2] + 0.25f < d[2]) {
            goto turn;
        }
    } else {
        if (s->wanderInterval != 0.0f) {
            s->wanderTimer -= dt;
            if (s->turning == 0 && s->wanderTimer <= 0.0f) {
                s->wanderTimer = s->wanderInterval + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / s->wanderIntervalRange));
                ang = s->wanderAngle + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / s->wanderAngleRange));
                if (rand() & 1) {
                    r = ang;
                } else {
                    r = -ang;
                }
                quatFromAxisAngle(q, ctx->up.v, r);
                rotateVec3ByQuat(q, ctx->fwd.v, s->dir.v);
                s->turning = 1;
                s->turnRate = s->wanderTurnRate;
            }
        }
        s->turnDone = 0;
    }
    maxTurn = s->turnRate * 30.0f * dt;
    if (actor->flags & 4) {
        s->dir.v[1] = 0.0f;
        normalize_vector(s->dir.v);
    }
    if (s->turning != 0) {
        ang = acosfApprox(vec3Dot(s->dir.v, ctx->fwd.v)) * 57.29578f;
        if (0.01f < ang) {
            vec3Cross(axis, ctx->fwd.v, s->dir.v);
            if (maxTurn < ang) {
                ang = maxTurn;
            }
            quatFromAxisAngleSafe(q, axis, ang);
            rotateVec3ByQuat(q, ctx->fwd.v, e.v);
            ctx->fwd = e;
            rotateVec3ByQuat(q, ctx->up.v, e.v);
            ctx->up = e;
            orthonormalizeFrame((void *)ctx);
        } else {
            ctx->fwd = s->dir;
            s->turning = 0;
            s->turnDone = 1;
        }
    }
    ctx->vel.v[0] = ctx->fwd.v[0] * s->speed;
    ctx->vel.v[1] = ctx->fwd.v[1] * s->speed;
    ctx->vel.v[2] = ctx->fwd.v[2] * s->speed;
    ctx->pos.v[0] += ctx->vel.v[0] * dt;
    ctx->pos.v[1] += ctx->vel.v[1] * dt;
    ctx->pos.v[2] += ctx->vel.v[2] * dt;
    if (actor->flags & 4) {
        ctx->pos.v[1] = sampleTerrainHeightAtWorldXz(ctx->pos.v[0], ctx->pos.v[2], D_main_bss_80138058, 0);
    }
}

struct UnkType4Item {
    u8 pad00[2];
    u8 category;
    u8 pad03[0xD];
    struct UnkType1Vec3 pos;
    f32 radius;
    u8 pad20[8];
    struct UnkType1Vec3 size;
};

union UnkType4Vec {
    struct UnkType1Vec3 v;
    f32 f[3];
};

struct UnkType4Sub {
    union UnkType4Vec goal;
    union UnkType4Vec steerTarget;
    f32 cruiseSpeed;
    f32 baseTurnRate;
    f32 speed;
    f32 turnRate;
    f32 goalDist;
    f32 avoidSpeed;
    f32 chaseSpeed;
    f32 reactionScale;
    f32 rearTurnScale;
    f32 targetSpeed;
    f32 speedRampTime;
    f32 speedRampRate;
    f32 gridParams[4]; /* the first words of the UnkEffectGrid at actor+0x50 */
    u8 pad58[0x18];
    union UnkType4Vec avoidPoint;
    f32 avoidTime;
    f32 avoidPitch;
    f32 avoidYaw;
    f32 avoidClearDist;
    f32 avoidRecheckTimer;
    u16 avoidDirCount;
    s16 otherDirCount;
    s8 avoidDir;
    s8 lastDir;
    u8 avoiding;
    u8 pad97;
    struct UnkType1Vec3 homePos;
    f32 unkA4;
    f32 unkA8;
    f32 unkAC;
    f32 unkB0;
    f32 unkB4;
    f32 unkB8;
    f32 unkBC;
    f32 unkC0;
    f32 unkC4;
    union {
        struct UnkType1Vec3 v;
        f32 f[3];
    } areaOrigin;
    union {
        struct UnkType1Vec3 v;
        f32 f[3];
    } areaCenter;
    union {
        struct UnkType1Vec3 v;
        f32 f;
        f32 a[3];
    } areaSize;
    s16 areaShape;
    u8 padEE[2];
    u16 probeHitNpc;
    s16 outsideArea;
    f32 straightTime;
    f32 lastSteerDist;
    f32 avoidHoldTime;
    f32 brakeTimer;
};


s32 initActorAsType4(struct UnkType1Actor *actor, char *name, f32 speed, f32 turnRate, s32 skill) {
    struct UnkType4Sub *s = (struct UnkType4Sub *)&actor->sub;
    f32 *p = s->gridParams;
    struct UnkType4Item *item;
    f32 t;

    actor->moveType = 4;
    if (name[0] != 0) {
        item = getLevelDatItemByName(name);
        if (item != NULL) {
            switch (item->category) {
                case 6:
                    s->areaShape = 1;
                    s->areaOrigin.v = item->pos;
                    s->areaSize.v = item->size;
                    s->areaCenter.f[0] = ((f32 *)&item->pos)[0] + ((f32 *)&item->size)[0] * 0.5f;
                    s->areaCenter.f[1] = ((f32 *)&item->pos)[1] + ((f32 *)&item->size)[1] * 0.5f;
                    s->areaCenter.f[2] = ((f32 *)&item->pos)[2] + ((f32 *)&item->size)[2] * 0.5f;
                    goto common;
                case 7:
                    s->areaShape = 2;
                    s->areaOrigin.v = item->pos;
                    s->areaSize.f = item->radius;
                    s->areaCenter.f[0] = s->areaOrigin.f[0];
                    s->areaCenter.f[1] = s->areaOrigin.f[1] - s->areaSize.f * 0.5f;
                    s->areaCenter.f[2] = s->areaOrigin.f[2];
                    goto common;
            }
        }
    }
    s->areaCenter.v = *(struct UnkType1Vec3 *)getNpcFrame(actor->npcSlot);
    s->areaOrigin.v = s->areaCenter.v;
    s->areaShape = 0;
common:
    s->homePos = s->areaCenter.v;
    s->unkA4 = 0.0f;
    s->unkA8 = 0.0f;
    s->unkB0 = 0.0f;
    s->unkB8 = 0.0f;
    s->unkBC = 0.0f;
    s->unkC0 = 0.0f;
    s->unkC4 = 0.0f;
    s->avoiding = 0;
    s->cruiseSpeed = speed;
    s->speed = speed;
    s->targetSpeed = speed;
    s->avoidSpeed = 0.0f;
    s->chaseSpeed = 0.0f;
    s->unkAC = 1.0f;
    s->unkB4 = 1.0f;
    if (turnRate < 10.0f) {
        turnRate = 10.0f;
    }
    if (180.0f < turnRate) {
        turnRate = 180.0f;
    }
    t = (f32)skill / 10.0f;
    s->baseTurnRate = turnRate;
    s->turnRate = turnRate;
    s->reactionScale = 1.0f - t;
    if (s->reactionScale < 0.1f) {
        s->reactionScale = 0.1f;
    }
    s->lastSteerDist = 10000000.0f;
    s->goalDist = 10000000.0f;
    s->straightTime = 0;
    s->outsideArea = 0;
    s->rearTurnScale = t + 1.0f;
    p[0] = 11.25f;
    p[1] = 22.5f;
    p[2] = s->reactionScale * 5.0f;
    if (p[2] < 1.8f) {
        p[2] = 1.0f;
    }
    p[3] = s->reactionScale + s->reactionScale;
    if (p[3] < 1.0f) {
        p[3] = 0.4f;
    }
    s->brakeTimer = 0;
    rs_memset((u8 *)(p + 4), 0xFF, 0x15);
    return 1;
}

struct UnkEffectGrid {
    f32 yawSpread;
    f32 pitchStep;
    f32 scale;
    f32 threshold;
    u8 cells[7][3];
};


void fillObstacleGridFromHit(s32 ray, f32 *normal, f32 dist, struct UnkEffectGrid *g) {
    f32 v[8];
    f32 scale;
    f32 k;
    f32 d;

    scale = g->scale;
    k = 255.0f / scale;
    d = (1.0f - (asinfApprox(normal[2]) / 1.5707964f)) * dist;
    v[0] = dist + d;
    if (v[0] < 0.0f) {
        v[0] = 0.0f;
    }
    if (scale < v[0]) {
        v[0] = scale;
    }
    v[4] = dist - d;
    if (v[4] < 0.0f) {
        v[4] = 0.0f;
    }
    if (scale < v[4]) {
        v[4] = scale;
    }
    d = (asinfApprox(normal[0]) / 1.5707964f) * (scale - dist);
    v[6] = dist + d;
    v[2] = dist - d;
    switch (ray) {
    case 0:
        g->cells[3][0] = v[0] * k;
        g->cells[3][2] = v[4] * k;
        if (g->cells[1][1] == 0xFF) {
            g->cells[2][1] = v[6] * k;
        } else {
            g->cells[2][1] = ((f32)g->cells[1][1] + (f32)g->cells[3][1]) * 0.5f;
        }
        if (g->cells[5][1] == 0xFF) {
            g->cells[4][1] = v[2] * k;
        } else {
            g->cells[4][1] = ((f32)g->cells[5][1] + (f32)g->cells[3][1]) * 0.5f;
        }
        v[7] = v[0] * (v[6] / dist);
        if (scale < v[7]) {
            v[7] = scale;
        }
        g->cells[2][0] = v[7] * k;
        v[1] = v[0] * (v[2] / dist);
        if (scale < v[1]) {
            v[1] = scale;
        }
        g->cells[4][0] = v[1] * k;
        v[5] = v[4] * (v[6] / dist);
        if (scale < v[5]) {
            v[5] = scale;
        }
        g->cells[2][2] = v[5] * k;
        v[3] = v[4] * (v[2] / dist);
        if (scale < v[3]) {
            v[3] = scale;
        }
        g->cells[4][2] = v[3] * k;
        break;
    case 1:
        g->cells[1][0] = v[0] * k;
        g->cells[1][2] = v[4] * k;
        if (g->cells[3][1] == 0xFF) {
            g->cells[2][1] = v[2] * k;
        } else {
            g->cells[2][1] = ((f32)g->cells[3][1] + (f32)g->cells[1][1]) * 0.5f;
        }
        g->cells[0][1] = v[6] * k;
        if (g->cells[2][0] == 0xFF) {
            v[1] = v[0] * (v[2] / dist);
            if (scale < v[1]) {
                v[1] = scale;
            }
            g->cells[2][0] = v[1] * k;
        } else {
            g->cells[2][0] = ((f32)g->cells[1][0] + (f32)g->cells[3][0]) * 0.5f;
        }
        if (g->cells[2][2] == 0xFF) {
            v[3] = v[4] * (v[2] / dist);
            if (scale < v[3]) {
                v[3] = scale;
            }
            g->cells[2][2] = v[3] * k;
        } else {
            g->cells[2][2] = ((f32)g->cells[1][2] + (f32)g->cells[3][2]) * 0.5f;
        }
        v[7] = v[0] * (v[6] / dist);
        if (scale < v[7]) {
            v[7] = scale;
        }
        g->cells[0][0] = v[7] * k;
        v[5] = v[4] * (v[6] / dist);
        if (scale < v[5]) {
            v[5] = scale;
        }
        g->cells[0][2] = v[5] * k;
        break;
    case 2:
        g->cells[5][0] = v[0] * k;
        g->cells[5][2] = v[4] * k;
        if (g->cells[3][1] == 0xFF) {
            g->cells[4][1] = v[6] * k;
        } else {
            g->cells[4][1] = ((f32)g->cells[3][1] + (f32)g->cells[5][1]) * 0.5f;
        }
        g->cells[6][1] = v[2] * k;
        if (g->cells[4][0] == 0xFF) {
            v[7] = v[0] * (v[6] / dist);
            if (scale < v[7]) {
                v[7] = scale;
            }
            g->cells[4][0] = v[7] * k;
        } else {
            g->cells[4][0] = ((f32)g->cells[5][0] + (f32)g->cells[3][0]) * 0.5f;
        }
        if (g->cells[4][2] == 0xFF) {
            v[5] = v[4] * (v[6] / dist);
            if (scale < v[5]) {
                v[5] = scale;
            }
            g->cells[4][2] = v[5] * k;
        } else {
            g->cells[4][2] = ((f32)g->cells[5][2] + (f32)g->cells[3][2]) * 0.5f;
        }
        v[1] = v[0] * (v[2] / dist);
        if (scale < v[1]) {
            v[1] = scale;
        }
        g->cells[6][0] = v[1] * k;
        v[3] = v[4] * (v[2] / dist);
        if (scale < v[3]) {
            v[3] = scale;
        }
        g->cells[6][2] = v[3] * k;
        break;
    }
}

void fillObstacleGridFromPitchedHit(s32 ray, f32 *normal, f32 dist, struct UnkEffectGrid *g) {
    f32 v[8];
    f32 scale;
    f32 k;
    f32 d;

    scale = g->scale;
    k = 255.0f / scale;
    d = (1.0f - asinfApprox(normal[2]) / 1.5707964f) * dist;
    v[0] = dist + d;
    if (v[0] < 0.0f) {
        v[0] = 0.0f;
    }
    if (scale < v[0]) {
        v[0] = scale;
    }
    v[4] = dist - d;
    if (v[4] < 0.0f) {
        v[4] = 0.0f;
    }
    if (scale < v[4]) {
        v[4] = scale;
    }
    d = asinfApprox(normal[0]) / 1.5707964f * (scale - dist);
    v[6] = dist + d;
    v[2] = dist - d;
    switch (ray) {
        case 0:
            g->cells[3][1] = v[0] * k;
            g->cells[2][2] = v[6] * k;
            g->cells[4][2] = v[2] * k;
            v[7] = v[0] * (v[6] / dist);
            if (scale < v[7]) {
                v[7] = scale;
            }
            g->cells[2][1] = v[7] * k;
            v[1] = v[0] * (v[2] / dist);
            if (scale < v[1]) {
                v[1] = scale;
            }
            g->cells[4][1] = v[1] * k;
            break;
        case 1:
            g->cells[1][1] = v[0] * k;
            if (g->cells[3][1] == 0xFF) {
                g->cells[2][2] = v[2] * k;
                v[1] = v[0] * (v[2] / dist);
                if (scale < v[1]) {
                    v[1] = scale;
                }
                g->cells[2][1] = v[1] * k;
            } else {
                g->cells[2][1] = ((f32)g->cells[3][1] + (f32)g->cells[1][1]) * 0.5f;
                g->cells[2][2] = ((f32)g->cells[3][2] + (f32)g->cells[1][2]) * 0.5f;
            }
            g->cells[0][2] = v[6] * k;
            v[7] = v[0] * (v[6] / dist);
            if (scale < v[7]) {
                v[7] = scale;
            }
            g->cells[0][1] = v[7] * k;
            break;
        case 2:
            g->cells[5][1] = v[0] * k;
            if (g->cells[3][1] == 0xFF) {
                g->cells[4][2] = v[6] * k;
                v[7] = v[0] * (v[6] / dist);
                if (scale < v[7]) {
                    v[7] = scale;
                }
                g->cells[4][1] = v[7] * k;
            } else {
                g->cells[4][1] = ((f32)g->cells[3][1] + (f32)g->cells[5][1]) * 0.5f;
                g->cells[4][2] = ((f32)g->cells[3][2] + (f32)g->cells[5][2]) * 0.5f;
            }
            g->cells[6][2] = v[2] * k;
            v[1] = v[0] * (v[2] / dist);
            if (scale < v[1]) {
                v[1] = scale;
            }
            g->cells[6][1] = v[1] * k;
            break;
    }
}

struct UnkProcEffectSub {
    u8 pad00[0xF0];
    u16 probeHitNpc;
};

struct UnkProcEffectActor {
    u8 pad000[16];
    struct UnkProcEffectSub sub;
    u8 pad0FA[0x16];
    u16 flags;
    u8 pad112[offsetof(struct ActorObject, npcSlot) - offsetof(struct ActorObject, actorFlags) - 2];
    u16 npcSlot;
};

void buildMat34FromFrame(Mat4x3, Mat4x3, f32);
void rotateVec3ByMat3x3(Mat4x3, Vec3f, Vec3f);

/* The flags test + fillObstacleGridFromPitchedHit call is repeated in each case on purpose: gcc cross-jumps the
   copies, and the extra references give the target's register allocation. */
void probeActorObstacleGrid(struct UnkProcEffectActor *actor) {
    Mat4x3 m;
    Mat4x3 inv;
    Vec4f q1;
    Vec4f q2;
    Vec4f qA;
    Vec4f q3;
    Vec3f normals[3];
    Vec3f dir;
    Vec3f axis;
    struct UnkNpcFrame f;
    struct UnkNpcFrame *fr;
    struct UnkNpcFrame *ctx;
    f32 dist[3];
    u8 flags[3];
    u16 idx;
    struct UnkProcEffectSub *p;
    struct UnkEffectGrid *g;
    u8 init;
    u8 mode;
    s32 i;
    f32 d;

    init = 0;
    p = &actor->sub;
    g = (struct UnkEffectGrid *)((u8 *)&actor->sub + 0x48);
    ctx = getNpcFrame(actor->npcSlot);
    fr = &f;
    *fr = *ctx;
    buildMat34FromFrame(m, (f32(*)[3])fr, 1.0f);
    mat3x3InverseInto(inv, m);
    rs_memset(g->cells[0], 0xFF, 0x15);
    if (!(actor->flags & 0x40)) {
        mode = 1;
        g->cells[3][1] = raycastTerrainAndNpcs(fr->pos.v, fr->fwd.v, actor->npcSlot, &idx, g->scale, 0.0f, &dist[0],
                                               (struct UnkARVec3 *)normals[0], mode, &flags[0]) *
                         (255.0f / g->scale);
        quatFromAxisAngle(q1, fr->up.v, g->yawSpread * -0.6666667f);
        rotateVec3ByQuat(q1, fr->fwd.v, dir);
        g->cells[1][1] = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, g->scale, 0.0f, &dist[1],
                                               (struct UnkARVec3 *)normals[1], mode, &flags[1]) *
                         (255.0f / g->scale);
        quatFromAxisAngle(q2, fr->up.v, g->yawSpread * 0.6666667f);
        rotateVec3ByQuat(q2, fr->fwd.v, dir);
        g->cells[5][1] = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, g->scale, 0.0f, &dist[2],
                                               (struct UnkARVec3 *)normals[2], mode, &flags[2]) *
                         (255.0f / g->scale);
        for (i = 0; i < 3; i++) {
            if (flags[i] & 1) {
                rotateVec3ByMat3x3(inv, normals[i], normals[i]);
                fillObstacleGridFromHit(i, normals[i], dist[i], g);
            } else {
                switch (i) {
                    case 0:
                        if (!init) {
                            init = 1;
                            vec3Cross(axis, fr->up.v, fr->fwd.v);
                            quatFromAxisAngle(qA, axis, -g->pitchStep);
                        }
                        rotateVec3ByQuat(qA, fr->fwd.v, dir);
                        g->cells[3][2] = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, g->scale, 0.0f,
                                                               &dist[i], (struct UnkARVec3 *)normals[i], mode, &flags[i]) *
                                         (255.0f / g->scale);
                        if (flags[i] & 1) {
                            rotateVec3ByMat3x3(inv, normals[i], normals[i]);
                            fillObstacleGridFromPitchedHit(i, normals[i], dist[i], g);
                        }
                        break;
                    case 1:
                        if (!init) {
                            init = 1;
                            vec3Cross(axis, fr->up.v, fr->fwd.v);
                            quatFromAxisAngle(qA, axis, -g->pitchStep);
                        }
                        quatMultiply(q1, qA, q3);
                        rotateVec3ByQuat(q3, fr->fwd.v, dir);
                        g->cells[1][2] = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, g->scale, 0.0f,
                                                               &dist[i], (struct UnkARVec3 *)normals[i], mode, &flags[i]) *
                                         (255.0f / g->scale);
                        if (flags[i] & 1) {
                            rotateVec3ByMat3x3(inv, normals[i], normals[i]);
                            fillObstacleGridFromPitchedHit(i, normals[i], dist[i], g);
                        }
                        break;
                    case 2:
                        if (!init) {
                            init = 1;
                            vec3Cross(axis, fr->up.v, fr->fwd.v);
                            quatFromAxisAngle(qA, axis, -g->pitchStep);
                        }
                        quatMultiply(q2, qA, q3);
                        rotateVec3ByQuat(q3, fr->fwd.v, dir);
                        g->cells[5][2] = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, g->scale, 0.0f,
                                                               &dist[i], (struct UnkARVec3 *)normals[i], mode, &flags[i]) *
                                         (255.0f / g->scale);
                        if (flags[i] & 1) {
                            rotateVec3ByMat3x3(inv, normals[i], normals[i]);
                            fillObstacleGridFromPitchedHit(i, normals[i], dist[i], g);
                        }
                        break;
                    default:
                        continue;
                }
            }
        }
    }
    if (!(actor->flags & 0x80)) {
        if (!init) {
            vec3Cross(axis, fr->up.v, fr->fwd.v);
        }
        d = raycastTerrainAndNpcs(fr->pos.v, fr->fwd.v, actor->npcSlot, &idx, (f32)g->cells[3][1] * (g->scale / 255.0f),
                                  0.0f, NULL, NULL, 2, flags);
        if (flags[0] & 2) {
            g->cells[3][1] = d * (255.0f / g->scale);
            p->probeHitNpc = idx;
        } else {
            p->probeHitNpc = 0xFFFF;
        }
        quatFromAxisAngle(q3, axis, g->pitchStep);
        rotateVec3ByQuat(q3, fr->fwd.v, dir);
        d = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, (f32)g->cells[3][0] * (g->scale / 255.0f), 0.0f,
                                  NULL, NULL, 2, flags);
        if (flags[0] & 2) {
            g->cells[3][0] = d * (255.0f / g->scale);
        }
        quatFromAxisAngle(q3, axis, -g->pitchStep);
        rotateVec3ByQuat(q3, fr->fwd.v, dir);
        d = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, (f32)g->cells[3][2] * (g->scale / 255.0f), 0.0f,
                                  NULL, NULL, 2, flags);
        if (flags[0] & 2) {
            g->cells[3][2] = d * (255.0f / g->scale);
        }
        quatFromAxisAngle(q3, fr->up.v, g->yawSpread * -0.33333334f);
        rotateVec3ByQuat(q3, fr->fwd.v, dir);
        d = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, (f32)g->cells[2][1] * (g->scale / 255.0f), 0.0f,
                                  NULL, NULL, 2, flags);
        if (flags[0] & 2) {
            g->cells[2][1] = d * (255.0f / g->scale);
        }
        quatFromAxisAngle(q3, fr->up.v, g->yawSpread * 0.33333334f);
        rotateVec3ByQuat(q3, fr->fwd.v, dir);
        d = raycastTerrainAndNpcs(fr->pos.v, dir, actor->npcSlot, &idx, (f32)g->cells[4][1] * (g->scale / 255.0f), 0.0f,
                                  NULL, NULL, 2, flags);
        if (flags[0] & 2) {
            g->cells[4][1] = d * (255.0f / g->scale);
        }
    }
}


struct UnkEffectGridOwner {
    u8 pad00[0x50];
    struct UnkEffectGrid grid;
};

s32 pickObstacleAvoidanceDirection(struct UnkEffectGridOwner *owner, s32 dtUnused UNUSED, f32 *outZ, f32 *outX) {
    f32 m0[3];
    f32 m1[3];
    f32 m2[3];
    f32 m3[3];
    s32 b[3];
    s32 a[3];
    s32 d[3];
    s32 c[3];
    struct UnkEffectGrid *g = &owner->grid;
    s32 ret;
    s32 row;
    s32 col;
    s32 i;
    s32 j;
    f32 v;
    f32 v0;
    f32 v2;
    f32 best;
    f32 dx;
    f32 dz;

    row = 0;
    col = 0;
    ret = 8;
    dx = 0.0f;
    dz = 0.0f;
    if (g->cells[3][1] != 0xFF) {
        v = g->cells[3][1] / 255.0f * g->scale;
        if (v < g->threshold) {
            for (i = 0; i < 3; i++) {
                a[i] = 3;
                b[i] = 3;
                c[i] = -1;
                d[i] = -1;
            }
            m3[1] = v;
            m2[1] = v;
            m1[1] = v;
            m0[1] = v;
            v0 = g->cells[3][0] / 255.0f * g->scale;
            m3[0] = v0;
            m2[0] = v0;
            m1[0] = v0;
            m0[0] = v0;
            v2 = g->cells[3][2] / 255.0f * g->scale;
            m3[2] = v2;
            m2[2] = v2;
            m1[2] = v2;
            m0[2] = v2;
            for (i = 2; i >= 0; i--) {
                for (j = 0; j < 3; j++) {
                    v = g->cells[i][j] / 255.0f * g->scale;
                    if (g->threshold < v && d[j] == -1) {
                        d[j] = i;
                        m2[j] = v;
                    }
                    if (m0[j] < v) {
                        m0[j] = v;
                        b[j] = i;
                    }
                    v = g->cells[(6 - i)][j] / 255.0f * g->scale;
                    if (g->threshold < v && c[j] == -1) {
                        c[j] = (6 - i);
                        m3[j] = v;
                    }
                    if (m1[j] < v) {
                        m1[j] = v;
                        a[j] = (6 - i);
                    }
                }
            }
            if (d[1] != -1 || c[1] != -1 || d[0] != -1 || c[0] != -1) {
                best = -1.0f;
                if (d[1] != -1 && best < m2[1]) {
                    row = d[1];
                    best = m2[1];
                    col = 0;
                }
                if (c[1] != -1) {
                    if (best < m3[1] || (m3[1] == best && (rand() & 1))) {
                        col = 0;
                        row = c[1];
                        best = m3[1];
                    }
                }
                if (d[0] != -1) {
                    if (best < m2[0] || (m2[0] == best && (rand() & 1))) {
                        col = 1;
                        row = d[0];
                        best = m2[0];
                    }
                }
                if (c[0] != -1) {
                    if (best < m3[0] || (m3[0] == best && (rand() & 1))) {
                        row = c[0];
                        col = 1;
                    }
                }
            } else {
                best = -1.0f;
                if (best < m0[1]) {
                    row = b[1];
                    best = m0[1];
                    col = 0;
                }
                if (best < m1[1] || (m1[1] == best && (rand() & 1))) {
                    col = 0;
                    row = a[1];
                    best = m1[1];
                }
                if (best < m0[0] || (m0[0] == best && (rand() & 1))) {
                    col = 1;
                    row = b[0];
                    best = m0[0];
                }
                if (best < m1[0] || (m1[0] == best && (rand() & 1))) {
                    col = 1;
                    row = a[0];
                    best = m1[0];
                }
                if (best < g->threshold) {
                    if (d[2] != -1 && best < m2[2]) {
                        row = d[2];
                        best = m2[2];
                        col = -1;
                    }
                    if (c[2] != -1) {
                        if (best < m3[2] || (m3[2] == best && (rand() & 1))) {
                            col = -1;
                            row = c[2];
                            best = m3[2];
                        }
                    }
                    if (best < g->threshold) {
                        if (best < m0[2] || (m0[2] == best && (rand() & 1))) {
                            col = -1;
                            row = b[2];
                            best = m0[2];
                        }
                        if (best < m1[2] || (m1[2] == best && (rand() & 1))) {
                            row = a[2];
                            col = -1;
                        }
                    }
                }
            }
            dx = g->yawSpread / 3.0f * (f32)(row - 3);
            dz = g->pitchStep * (f32)col;
            if (dz == 0.0f) {
                if (dx == 0.0f) {
                    ret = 8;
                } else if (dx < 0.0f) {
                    ret = 6;
                } else {
                    ret = 2;
                }
            } else if (0.0f < dz) {
                if (dx == 0.0f) {
                    ret = 0;
                } else if (dx < 0.0f) {
                    ret = 7;
                } else {
                    ret = 1;
                }
            } else {
                if (dx == 0.0f) {
                    ret = 4;
                } else if (dx < 0.0f) {
                    ret = 5;
                } else {
                    ret = 3;
                }
            }
        }
    }
    *outZ = dz;
    *outX = dx;
    return ret;
}

/* Message 9 kind 6 sent to the actor's slot. */
struct UnkType4Event {
    u16 srcSlot;
    u16 owner;
    u8 pad04[0x14];
    u8 kind;
};

#include "main/scene_slots.h"

struct UnkType4Npc {
    u8 pad00[0x48];
    f32 unk48;
};

void executeActorType4Effect(struct UnkType1Actor *actor, f32 dt) {
    Vec3f d;
    Vec3f c;
    Vec3f t;
    Vec3f e;
    Vec4f q;
    Vec4f q2;
    Vec4f q1;
    struct UnkType4Event msg;
    struct UnkSlotEvent5 msg5;
    f32 a;
    f32 b;
    struct UnkType4Sub *s;
    struct UnkNpcFrame *ctx;
    struct UnkEffectGrid *grid;
    f32 *vel;
    u8 tracking;
    u32 dir;
    f32 k;
    f32 lvl;
    f32 zero;
    f32 ground;
    f32 turn;
    f32 ang;

    s = (struct UnkType4Sub *)&actor->sub;
    grid = &((struct UnkEffectGridOwner *)actor)->grid;
    ctx = getNpcFrame(actor->npcSlot);
    if (!(getNpcContextByIndex(getPlayerNpcSlot(0))->flags & 0x10)) {
        s->goal.v = *(struct UnkType1Vec3 *)getPlayerPosition(0);
        vel = getPlayerCraftPosition(0);
        tracking = 1;
    } else {
        vel = (f32 *)&s->homePos;
        s->goal.v = s->homePos;
        tracking = 0;
    }
    /* the original callers passed dt to both */
    ((void (*)(struct UnkType1Actor *, f32))probeActorObstacleGrid)(actor, dt);
    dir = ((s32(*)(struct UnkType1Actor *, f32, f32 *, f32 *))pickObstacleAvoidanceDirection)(actor, dt, &a, &b);
    k = s->reactionScale * 0.4f;
    s->turnRate = s->baseTurnRate;
    if (dir < 8) {
        if (s->avoiding == 0) {
        activate:
            s->avoiding = 1;
            s->lastDir = dir;
            s->avoidDir = dir;
            s->avoidDirCount = 1;
            s->otherDirCount = 0;
            s->avoidClearDist = grid->cells[3][1] * (grid->scale / 255.0f);
            if (s->avoidClearDist < grid->threshold) {
                s->avoidSpeed = s->speed / 3.0f;
            }
            s->avoidTime = 0.0f;
            s->avoidRecheckTimer = 0.2f;
            s->avoidPitch = a;
            s->avoidYaw = b;
            vec3Cross(e, ctx->up.v, ctx->fwd.v);
            quatFromAxisAngle(q1, e, a);
            quatFromAxisAngle(q2, ctx->up.v, b);
            quatMultiply(q2, q1, q);
            rotateVec3ByQuat(q, ctx->fwd.v, t);
            s->avoidPoint.f[0] = ctx->pos.v[0] + t[0] * s->speed * k * s->reactionScale;
            s->avoidPoint.f[1] = ctx->pos.v[1] + t[1] * s->speed * k * s->reactionScale;
            s->avoidPoint.f[2] = ctx->pos.v[2] + t[2] * s->speed * k * s->reactionScale;
            s->steerTarget.v = s->avoidPoint.v;
            s->avoidHoldTime = grid->scale / s->speed;
        } else {
            s->avoidTime += dt;
            lvl = grid->cells[3][1] * (grid->scale / 255.0f);
            if (dir == (u32)s->avoidDir) {
                s->avoidDirCount++;
                s->avoidRecheckTimer -= dt;
                if (s->avoidRecheckTimer <= 0.0f) {
                    s->avoidRecheckTimer = 0.2f;
                    if (s->avoidClearDist < lvl) {
                        k = s->reactionScale * 0.4f;
                    } else {
                        k = s->reactionScale;
                        s->turnRate = 100.0f;
                    }
                    goto activate;
                }
                s->otherDirCount = 0;
                s->lastDir = s->avoidDir;
            } else if (dir == (u32)s->lastDir) {
                s->otherDirCount++;
                if (s->otherDirCount >= 20 || lvl < 1.0f) {
                    goto activate;
                }
            } else {
                s->lastDir = dir;
                s->otherDirCount = 1;
            }
        }
    } else {
        if (s->avoiding != 0) {
            s->avoidHoldTime -= dt;
            if (s->avoidHoldTime > 0.0f) {
                s->avoidPoint.f[0] = ctx->pos.v[0] + ctx->fwd.v[0] * s->speed * k * s->reactionScale;
                s->avoidPoint.f[1] = ctx->pos.v[1] + ctx->fwd.v[1] * s->speed * k * s->reactionScale;
                s->avoidPoint.f[2] = ctx->pos.v[2] + ctx->fwd.v[2] * s->speed * k * s->reactionScale;
                s->steerTarget.v = s->avoidPoint.v;
            } else {
                s->avoiding = 0;
            }
        } else {
            s->steerTarget.v = s->goal.v;
        }
        s->avoidSpeed = 0.0f;
    }
    ground = sampleTerrainHeightAtWorldXz(ctx->pos.v[0], ctx->pos.v[2], D_main_bss_80138058, 0);
    if (ground <= ctx->pos.v[1] + 0.5f) {
        s->steerTarget.f[0] = ctx->pos.v[0];
        s->steerTarget.f[1] = ground - 10.0f;
        s->steerTarget.f[2] = ctx->pos.v[2];
        s->turnRate = 100.0f;
    }
    if (s->areaShape != 0) switch (s->areaShape) { /* the guard gives the target's ==0 / ==1 / !=2 test chain */
        case 2:
            t[0] = ctx->pos.v[0] - s->areaOrigin.f[0];
            t[1] = ctx->pos.v[1] - s->areaOrigin.f[1];
            t[2] = ctx->pos.v[2] - s->areaOrigin.f[2];
            lvl = vec3Length(t);
            if (s->outsideArea == 1) {
                ang = s->areaSize.f - 4.0f;
                if (ang <= 0.0f) {
                    ang = 0.5f;
                }
                if (lvl < ang) {
                    s->outsideArea = 0;
                } else {
                    s->steerTarget.v = s->areaCenter.v;
                }
                break;
            }
            if (s->areaSize.f <= lvl) {
                s->outsideArea = 1;
                goto snap;
            }
            break;
        case 1:
            if (s->outsideArea == 1) {
                f32 ex;
                f32 ey;
                f32 ez;
                ex = s->areaSize.a[0] * 0.5f - 4.0f;
                if (ex <= 0.0f) {
                    ex = 0.5f;
                }
                ey = s->areaSize.a[1] * 0.5f - 4.0f;
                if (ey <= 0.0f) {
                    ey = 0.5f;
                }
                ez = s->areaSize.a[2] * 0.5f - 4.0f;
                if (ez <= 0.0f) {
                    ez = 0.5f;
                }
                if (s->areaCenter.f[0] - ex < ctx->pos.v[0] && ctx->pos.v[0] < s->areaCenter.f[0] + ex &&
                    s->areaCenter.f[1] - ey < ctx->pos.v[1] && ctx->pos.v[1] < s->areaCenter.f[1] + ey &&
                    s->areaCenter.f[2] - ez < ctx->pos.v[2] && ctx->pos.v[2] < s->areaCenter.f[2] + ez) {
                    s->outsideArea = 0;
                    break;
                }
                goto snap;
            }
            if (ctx->pos.v[0] < s->areaOrigin.f[0] || s->areaOrigin.f[0] + s->areaSize.a[0] < ctx->pos.v[0] ||
                ctx->pos.v[1] < s->areaOrigin.f[1] || s->areaOrigin.f[1] + s->areaSize.a[1] < ctx->pos.v[1] ||
                ctx->pos.v[2] < s->areaOrigin.f[2] || s->areaOrigin.f[2] + s->areaSize.a[2] < ctx->pos.v[2]) {
                s->outsideArea = 1;
            snap:
                s->steerTarget.v = s->areaCenter.v;
            }
            break;
    }
    d[0] = s->goal.f[0] - ctx->pos.v[0];
    d[1] = s->goal.f[1] - ctx->pos.v[1];
    d[2] = s->goal.f[2] - ctx->pos.v[2];
    if (s->brakeTimer > 0.0f) {
        s->brakeTimer -= dt;
        if (s->brakeTimer < 0.0f) {
            s->brakeTimer = 0.0f;
        }
    }
    if (tracking) {
        s->goalDist = vec3Length(d);
        if (vec3Dot(d, ctx->fwd.v) >= 0.0f) {
            u8 near;
            turn = 1.0f;
            k = grid->scale + 0.1f;
            near = 0;
            if (gSceneViewSlots[0].camera->slotIndex >= 4 || (gSceneViewSlots[0].camera->flags & 0x10)) {
                near = 1;
            }
            if (near) {
                if (k < 3.0f) {
                    k = 3.0f;
                }
                if (s->goalDist <= k) {
                    s->chaseSpeed = vec3Length(&vel[9]);
                    if (s->cruiseSpeed + 1.0f < s->chaseSpeed) {
                        s->chaseSpeed = s->cruiseSpeed + 1.0f;
                    }
                } else if (s->goalDist >= 18.0f) {
                    s->chaseSpeed = s->cruiseSpeed + 1.0f;
                } else {
                    s->chaseSpeed = 0.0f;
                }
            } else {
                if (s->brakeTimer > 0.0f) {
                    lvl = s->reactionScale + 4.0f;
                } else {
                    lvl = 3.0f;
                }
                if (k < lvl) {
                    k = lvl;
                }
                if (s->goalDist <= k) {
                    s->chaseSpeed = vec3Length(&vel[9]);
                    if (s->brakeTimer > 0.0f) {
                        s->chaseSpeed = s->chaseSpeed - s->chaseSpeed / 0.075f;
                    } else {
                        s->brakeTimer = s->reactionScale + 2.0f;
                    }
                    if (s->cruiseSpeed + 1.0f < s->chaseSpeed) {
                        s->chaseSpeed = s->cruiseSpeed + 1.0f;
                    }
                } else if (s->goalDist >= 18.0f) {
                    s->chaseSpeed = s->cruiseSpeed + 1.0f;
                } else if (s->brakeTimer == 0.0f) {
                    s->chaseSpeed = 0.0f;
                } else {
                    s->brakeTimer = 0.0f;
                }
            }
        } else {
            turn = s->rearTurnScale;
            s->chaseSpeed = 0.0f;
        }
    } else {
        s->chaseSpeed = 0.0f;
        turn = 1.0f;
        s->goalDist = 1000000.0f;
    }
    if (s->speed != s->targetSpeed) {
        s->speedRampTime -= dt;
        if (s->speedRampTime > 0.0f) {
            s->speed += s->speedRampRate * dt;
        } else {
            s->speed = s->targetSpeed;
        }
    } else {
        if (s->chaseSpeed == 0.0f && s->avoidSpeed == 0.0f) {
            lvl = 0.0f;
        } else if (s->chaseSpeed == 0.0f && s->avoidSpeed != 0.0f) {
            lvl = s->avoidSpeed;
        } else if (s->chaseSpeed != 0.0f && s->avoidSpeed == 0.0f) {
            lvl = s->chaseSpeed;
        } else {
            lvl = (s->chaseSpeed < s->avoidSpeed) ? s->avoidSpeed : s->chaseSpeed;
        }
        if (lvl != 0.0f) {
            s->targetSpeed = lvl;
            if (lvl < 1.0f) {
                s->targetSpeed = 1.0f;
            }
            if (s->targetSpeed > s->speed) {
                s->speedRampTime = (s->reactionScale + s->reactionScale) * 0.5f;
            } else {
                s->speedRampTime = s->reactionScale * 0.5f;
            }
            s->speedRampRate = (s->targetSpeed - s->speed) / s->speedRampTime;
        } else if (s->targetSpeed != s->cruiseSpeed) {
            s->targetSpeed = s->cruiseSpeed;
            if (s->targetSpeed < 1.0f) {
                s->targetSpeed = 1.0f;
            }
            if (s->targetSpeed > s->speed) {
                s->speedRampTime = (s->reactionScale + s->reactionScale) * 0.5f;
            } else {
                s->speedRampTime = s->reactionScale * 1.8f * 0.5f;
            }
            s->speedRampRate = (s->targetSpeed - s->speed) / s->speedRampTime;
        } else {
            s->speed = s->targetSpeed;
        }
    }
    d[0] = s->steerTarget.f[0] - ctx->pos.v[0];
    d[1] = s->steerTarget.f[1] - ctx->pos.v[1];
    d[2] = s->steerTarget.f[2] - ctx->pos.v[2];
    lvl = vec3Length(d);
    zero = 0.0f;
    if (lvl != zero) {
        normalize_vector(d);
        ang = acosfApprox(vec3Dot(d, ctx->fwd.v)) * 57.29578f;
        if (ang != zero) {
            if (s->turnRate * turn * dt < ang) {
                ang = s->turnRate * turn * dt;
            }
            vec3Cross(c, ctx->fwd.v, d);
            quatFromAxisAngleSafe(q, c, ang);
            rotateVec3ByQuat(q, ctx->fwd.v, c);
            ctx->fwd = *(struct UnkVec3f *)c;
            rotateVec3ByQuat(q, ctx->up.v, c);
            ctx->up = *(struct UnkVec3f *)c;
            orthonormalizeFrameAndSnapToZero((Vec3f *)ctx);
            s->straightTime = zero;
        } else {
            s->straightTime += dt;
            if (s->lastSteerDist < lvl && s->straightTime > 0.5f) {
                quatFromAxisAngle(q, ctx->up.v, ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / (s->turnRate * dt)));
                rotateVec3ByQuat(q, ctx->fwd.v, c);
                ctx->fwd = *(struct UnkVec3f *)c;
                rotateVec3ByQuat(q, ctx->up.v, c);
                ctx->up = *(struct UnkVec3f *)c;
                orthonormalizeFrameAndSnapToZero((Vec3f *)ctx);
            }
        }
        s->lastSteerDist = lvl;
    }
    ctx->vel.v[0] = ctx->fwd.v[0] * s->speed;
    ctx->vel.v[1] = ctx->fwd.v[1] * s->speed;
    ctx->vel.v[2] = ctx->fwd.v[2] * s->speed;
    ctx->pos.v[0] += ctx->vel.v[0] * dt;
    ctx->pos.v[1] += ctx->vel.v[1] * dt;
    ctx->pos.v[2] += ctx->vel.v[2] * dt;
    d[0] = 0.0f;
    d[1] = 1.0f;
    d[2] = 0.0f;
    vec3Cross(t, ctx->up.v, ctx->fwd.v);
    vec3Cross(e, d, ctx->fwd.v);
    lvl = vec3Length(e);
    if (lvl > 0.000001f) {
        e[0] /= lvl;
        e[1] /= lvl;
        e[2] /= lvl;
        vec3Cross(d, ctx->fwd.v, e);
        normalize_vector(d);
        ang = -asinfApprox(vec3Dot(t, d)) * 57.29578f;
        if (fabsfAsm(ang) > s->turnRate * dt) {
            f32 lim = s->turnRate * dt;
            if (ang < 0.0f) {
                lim = -lim;
            }
            ang = lim;
        }
        quatFromAxisAngle(q, ctx->fwd.v, ang);
        rotateVec3ByQuat(q, ctx->up.v, e);
        ctx->up = *(struct UnkVec3f *)e;
    }
    if (ground <= ctx->pos.v[1]) {
    send:
        msg.kind = 6;
        msg.srcSlot = 0xFFFF;
        msg.owner = 0xFFFF;
        slotDispatcherIter(actor->npcSlot, 9, (UNIDENTIFIED_TYPE *)&msg);
    } else if (grid->cells[3][1] == 0 && s->probeHitNpc != 0xFFFF) {
        struct UnkType4Npc **o = (struct UnkType4Npc **)getNpcContextByIndex(s->probeHitNpc)->mesh;
        if (o != NULL) {
            lvl = 3.0f - (*o)->unk48;
            if (lvl > 0.0f) {
                msg5.srcSlot = 0xFFFF;
                msg5.owner = 0xFFFF;
                msg5.damageKind = 0;
                msg5.amount = lvl * 66.666664f;
                msg5.hit = 0;
                slotDispatcherIter(s->probeHitNpc, 5, (UNIDENTIFIED_TYPE *)&msg5);
            }
        }
        goto send;
    }
}

void clearActorMoveType(struct UnkType1Actor *actor) {
    actor->moveType = 0;
}


s32 initActorAsType1(struct UnkType1Actor *actor, struct UnkType1Src *node, f32 speed, f32 startTime, f32 offsetDist, f32 offsetAngle,
                     f32 splineArg) {
    struct UnkType1Anim *s = (struct UnkType1Anim *)&actor->sub;
    struct UnkVec3f *pos;

    actor->moveType = 1;
    s->node = (u32)(uintptr_t)node;
    s->nextNode = 0;
    s->unk00 = node->unk1C;
    s->unk04 = node->unk20;
    s->unk08 = (u32)(uintptr_t)(TYPE1_POINTS(node) + node->unk1C);
    s->rotZ = 0.0f;
    s->rotY = 0.0f;
    s->rotX = 0.0f;
    s->nodesPassed = 0;
    s->groundNormal.v[2] = 0.0f;
    s->groundNormal.v[0] = 0.0f;
    s->groundNormal.v[1] = 1.0f;
    s->pathSpeed = speed;
    s->targetSpeed = speed;
    s->paramRate = speed / node->length;
    s->waitTime = 0.0f;
    s->splineT = startTime * s->paramRate;
    s->waitBooleanIdx = 0;
    s->waitCountIdx = 0;
    if (1.0f < s->splineT) {
        s->splineT = 0.0f;
    }
    if (node->eventCount != 0) {
        s->nextEventTime = TYPE1_EVENTS(node)->time;
    } else {
        s->nextEventTime = 10.0f;
    }
    s->nextEventIdx = 0;
    s->splineArg = splineArg;
    s->heightOffset = 0.0f;
    pos = getNpcFrame(actor->npcSlot);
    setupActorAnchorTransformType1(s, node->spline, pos, &s->rotX, s->splineT);
    s->rollDelta = 0.0f;
    s->bobAmplitude = 0.0f;
    s->bobAmplitudeOverride = 0.0f;
    s->bobAmplitudeCur = 0.0f;
    s->bobAmplitudeRate = 0.0f;
    s->bobPhaseTimer = 0.0f;
    s->roll = 0.0f;
    s->rollTarget = 0.0f;
    s->rollTimer = 0.0f;
    s->bobPhaseDelta = 0.0f;
    s->bobRampTime = 2.0f;
    s->bobPhaseRate = 0.05f;
    s->rollRate = 0.022f;
    s->bobPhase = 0.5f;
    s->bobPhaseTarget = 0.5f;
    quatFromCardinalAxis(s->turnQuat, 2, s->rollDelta);
    s->prevPointX = 0.0f;
    s->prevPointY = 0.0f;
    s->prevPointZ = 0.0f;
    s->bobRollFactor = 0.0f;
    s->offsetDist = offsetDist;
    s->maxTurnAngle = 360.0f;
    s->offsetAngle = offsetAngle;
    s->splinePos = *pos;
    s->pushDist = 0.0f;
    s->tiltRate = 0.0f;
    s->tilt = 0.0f;
    return 1;
}

u8 initActorAsType1WithAnchor(struct UnkType1Actor *actor, struct UnkType1Src *node, f32 speed, f32 startTime, f32 offsetDist UNUSED,
                               f32 offsetAngle UNUSED, f32 splineArg) {
    struct UnkType1Anim *s = (struct UnkType1Anim *)&actor->sub;

    actor->moveType = 1;
    s->node = (u32)(uintptr_t)node;
    s->nextNode = 0;
    s->unk00 = node->unk1C;
    s->unk04 = node->unk20;
    s->unk08 = (u32)(uintptr_t)(TYPE1_POINTS(node) + node->unk1C);
    s->rotZ = 0.0f;
    s->rotY = 0.0f;
    s->rotX = 0.0f;
    s->nodesPassed = 0;
    s->groundNormal.v[2] = 0.0f;
    s->groundNormal.v[0] = 0.0f;
    s->groundNormal.v[1] = 1.0f;
    s->pathSpeed = speed;
    s->targetSpeed = speed;
    s->paramRate = speed / node->length;
    s->waitTime = 0.0f;
    s->splineT = startTime * s->paramRate;
    s->waitBooleanIdx = 0;
    s->waitCountIdx = 0;
    if (1.0f < s->splineT) {
        s->splineT = 0.0f;
    }
    if (node->eventCount != 0) {
        s->nextEventTime = TYPE1_EVENTS(node)->time;
    } else {
        s->nextEventTime = 10.0f;
    }
    s->nextEventIdx = 0;
    s->splineArg = splineArg;
    s->heightOffset = 0.0f;
    setupActorAnchorTransformType1(s, node->spline, getNpcFrame(actor->npcSlot), &s->rotX, s->splineT);
    s->tiltRate = 0.0f;
    s->tilt = 0.0f;
    return 1;
}

s32 setType1ActorWobble(struct UnkType1Actor *actor, f32 bobAmplitude, f32 bobRollFactor, f32 maxTurnAngle) {
    struct UnkType1Sub *sub;

    if (actor->moveType == 1) {
        sub = &actor->sub;
        sub->bobRollFactor = bobRollFactor;
        sub->maxTurnAngle = maxTurnAngle;
        sub->bobAmplitude = bobAmplitude * 0.25f;
        return 1;
    }
    return 0;
}

f32 setType1ActorHeightOffset(struct UnkType1Actor *actor, f32 heightOffset) {
    f32 old = 0.0f;

    if (actor->moveType == 1) {
        old = actor->sub.heightOffset;
        actor->sub.heightOffset = heightOffset;
    }
    return old;
}

s32 initActorAsType2(struct UnkType1Actor *actor, s32 target, f32 speed, f32 turnRate) {
    struct UnkType1Sub *sub = &actor->sub;
    f32 zero;

    actor->moveType = 2;
    sub->dir = *(struct UnkType1Vec3 *)((u8 *)getNpcFrame(actor->npcSlot) + 0xC);
    sub->wanderTimer = 0;
    zero = *(f32 *)&sub->wanderTimer;
    sub->turnRate = turnRate;
    sub->returnTurnRate = turnRate;
    sub->speed = speed;
    sub->target = target;
    sub->turnDone = 0;
    sub->turning = 0;
    sub->wanderIntervalRange = zero;
    sub->wanderInterval = zero;
    sub->wanderAngleRange = zero;
    sub->wanderAngle = zero;
    sub->wanderTurnRate = zero;
    return 1;
}

s32 setType2ActorVelocity(struct UnkType1Actor *actor, f32 wanderInterval, f32 wanderIntervalRange, f32 wanderAngle, f32 wanderAngleRange, f32 wanderTurnRate) {
    struct UnkType1Sub *sub;

    if (actor->moveType == 2) {
        sub = &actor->sub;
        sub->wanderTimer = 0;
        sub->wanderInterval = wanderInterval;
        sub->wanderIntervalRange = wanderIntervalRange;
        sub->wanderAngle = wanderAngle;
        sub->wanderAngleRange = wanderAngleRange;
        sub->wanderTurnRate = wanderTurnRate;
        return 1;
    }
    return 0;
}

s32 initActorAsType3(struct UnkType1Actor *actor, s32 target, f32 speed, f32 turnRate) {
    struct UnkType1Sub *sub = &actor->sub;
    f32 zero;

    actor->moveType = 3;
    sub->dir = *(struct UnkType1Vec3 *)((u8 *)getNpcFrame(actor->npcSlot) + 0xC);
    sub->wanderTimer = 0;
    zero = *(f32 *)&sub->wanderTimer;
    sub->turnRate = turnRate;
    sub->returnTurnRate = turnRate;
    sub->speed = speed;
    sub->target = target;
    sub->turnDone = 0;
    sub->turning = 0;
    sub->wanderIntervalRange = zero;
    sub->wanderInterval = zero;
    sub->wanderAngleRange = zero;
    sub->wanderAngle = zero;
    sub->wanderTurnRate = zero;
    return 1;
}

s32 setType3ActorParams(struct UnkType1Actor *actor, f32 wanderInterval, f32 wanderIntervalRange, f32 wanderAngle, f32 wanderAngleRange, f32 wanderTurnRate) {
    struct UnkType1Sub *sub;

    if (actor->moveType == 3) {
        sub = &actor->sub;
        sub->wanderTimer = 0;
        sub->wanderInterval = wanderInterval;
        sub->wanderIntervalRange = wanderIntervalRange;
        sub->wanderAngle = wanderAngle;
        sub->wanderAngleRange = wanderAngleRange;
        sub->wanderTurnRate = wanderTurnRate;
        return 1;
    }
    return 0;
}

s32 executeActorType1Effect(struct UnkType1Actor *, f32);
void executeActorType4Effect(struct UnkType1Actor *, f32);

void dispatchEffectByActorType(struct UnkType1Actor *actor, f32 dt) {
    switch (actor->moveType) {
        case 1:
            executeActorType1Effect(actor, dt);
            break;
        case 2:
            executeActorType2Effect(actor, dt);
            break;
        case 3:
            executeActorType3Effect(actor, dt);
            break;
        case 4:
            executeActorType4Effect(actor, dt);
            break;
    }
}

s32 setType1ActorParams(struct UnkType1Actor *actor, f32 waitTime, u8 waitBooleanIdx, u8 waitBooleanValue, u8 waitCountIdx, s32 waitCountMin) {
    if (actor->moveType == 1) {
        actor->waitTime = waitTime;
        actor->waitBooleanIdx = waitBooleanIdx;
        actor->waitBooleanValue = waitBooleanValue;
        actor->waitCountIdx = waitCountIdx;
        actor->waitCountMin = waitCountMin;
        return 1;
    }
    return 0;
}

void updateActorFlags(struct UnkType1Actor *actor, s32 set, s32 clear) {
    actor->flags = (actor->flags | set) & ~clear;
}

void resetType1ActorTilt(struct UnkType1Actor *actor) {
    if (actor->moveType == 1) {
        actor->tiltRate = 0;
        actor->tilt = 1.0f;
    }
}

void updateType1AnimRamp(struct UnkType1Actor *actor, f32 speed, f32 minSpeed, f32 rampTime, u8 relative) {
    struct UnkType1Ramp *ramp;

    if (actor->moveType == 1) {
        ramp = (struct UnkType1Ramp *)&actor->sub;
        if (relative == 1) {
            ramp->targetSpeed = ramp->pathSpeed * speed;
        } else {
            ramp->targetSpeed = speed;
        }
        if (ramp->targetSpeed < minSpeed) {
            ramp->targetSpeed = minSpeed;
        }
        ramp->rampStartSpeed = ramp->pathSpeed;
        ramp->rampDelta = ramp->targetSpeed - ramp->pathSpeed;
        if (ramp->rampDelta != 0.0f) {
            ramp->rampProgress = 0.0f;
            if (0.0f < rampTime) {
                ramp->rampRate = 1.0f / rampTime;
                return;
            }
            ramp->pathSpeed = ramp->targetSpeed;
            ramp->paramRate = ramp->targetSpeed / ((struct UnkType1RampTarget *)(uintptr_t)ramp->node)->length;
        }
    }
}

f32 getActorSpeed(struct UnkType1Actor *actor) {
    switch (actor->moveType) {
        case 1:
            return actor->sub.pathSpeed;
        case 4:
            return actor->sub.wanderAngleRange; /* the type-4 speed shares this word */
    }
    return 0.0f;
}

struct UnkType1Frame {
    u8 pad00[0x14];
    f32 rotZ;
    u8 pad18[0xCC];
    f32 pushAngle;
    f32 pushDist;
    f32 pushProgress;
    f32 pushRate;
};

void buildMat34FromFrame(Mat4x3, Mat4x3, f32);
void rotateVec3ByMat3x3(Mat4x3, Vec3f, Vec3f);
f32 sinf(f32);

void syncType1ActorFrameToAnchorIfZeroGate(struct UnkType1Actor *actor, Vec3f push) {
    Mat4x3 m;
    Mat4x3 inv;
    Vec3f v;
    struct UnkType1Frame *f;
    f32 ang;
    f32 s;

    if (actor->moveType == 1) {
        f = (struct UnkType1Frame *)&actor->sub;
        if (f->pushDist == 0.0f) {
            buildMat34FromFrame(m, getNpcFrame(actor->npcSlot), 1.0f);
            mat3x3InverseInto(inv, m);
            rotateVec3ByMat3x3(inv, push, v);
            if (v[0] == 0.0f && v[1] == 0.0f) {
                return;
            }
            normalize_vector(v);
            ang = atan2Approx(v[0], v[1]);
            s = sinf(ang + ang);
            ang *= 57.29578f;
            f->pushAngle = ang;
            ang = s * 45.0f;
            f->pushDist = vec3Length(push);
            f->pushProgress = 0.0f;
            f->pushRate = 0.5f;
            f->rotZ += ang;
        }
    }
}


u8 spawnNpcAnchoredEffectSlot(struct UnkType1Actor *actor, f32 range, s32 damage) {
    struct UnkSlotEvent5 ev5;
    u16 ev6;
    s32 ret;
    u16 idx;

    ret = 0;
    idx = findNpcHitAlongVelocityExcluding(getNpcFrame(actor->npcSlot), actor->npcSlot, range, 0xFFFF,
                                                gNpcCategoryHeads[0xE], 0);
    if (idx != 0xFFFF) {
        ev6 = actor->npcSlot;
        slotDispatcherIter(idx, 6, (UNIDENTIFIED_TYPE *)&ev6);
        if (damage != 0) {
            ev5.srcSlot = 0xFFFF;
            ev5.owner = 0xFFFF;
            ev5.damageKind = 7;
            ev5.amount = damage;
            ev5.hit = 0;
            slotDispatcherIter(idx, 5, (UNIDENTIFIED_TYPE *)&ev5);
        }
        ret = 1;
    }
    return ret;
}


void *load_asset(char *);

void *load_model_animation(char *name) {
    s32 i;
    s32 freeSlot;
    void **slot;
    void *p;

    i = 0;
    freeSlot = -1;
    for (; i < 16; i++) {
        if (gModelAnimationCache[i].anim != NULL) {
            if (rs_strcmp(gModelAnimationCache[i].name, (char *)name) == 0) {
                return gModelAnimationCache[i].anim;
            }
        } else {
            freeSlot = i;
        }
    }
    if (freeSlot == -1) {
        return NULL;
    }

    rs_strcpy(gModelAnimationCache[freeSlot].name, (char *)name);
    {
        extern s32 gDataManifestSlot;
        s32 get_asset_size_extra(s32, char *);
        p = rs64_anim_replace(load_asset(name), get_asset_size_extra(gDataManifestSlot, name), 0);
    }
    slot = &gModelAnimationCache[freeSlot].anim;
    *slot = p;
    return *slot;
}
s32 resetModelAnimSlotTable(void);

s32 reset_model_animations(void) {
    s32 i;

    resetModelAnimSlotTable();
    for (i = 15; i >= 0; i--) {
        gModelAnimationCache[i].anim = NULL;
    }
    return 1;
}

void rs_free(void *);

s32 reset_and_free_model_animations(void) {
    s32 i;

    for (i = 0; i < 16; i++) {
        if (gModelAnimationCache[i].anim != NULL) {
            rs_free(gModelAnimationCache[i].anim);
        }
        gModelAnimationCache[i].anim = NULL;
    }
    resetModelAnimSlotTable();
    return 1;
}

struct simpleCheckHandle simpleCheckHandles[0x30];

s32 checkObjectiveHandles(f32 dt) {
    s32 i;
    struct simpleCheckHandle *e;

    for (i = 0, e = simpleCheckHandles; i < 0x30; i++, e++) {
        if (e->active != 1) continue;

        switch (e->checkType) {
            case 0:
                if ((e->checks.boolcount.objectiveBooleanIndex != 0) && (gObjectiveBooleans[e->checks.boolcount.objectiveBooleanIndex - 1] != e->checks.boolcount.objectiveBooleanValue)) continue;
                if (e->checks.boolcount.objectiveCountIndex == 0) break;
                if ((e->checks.boolcount.countBelow == 0) && (gObjectiveCounts[e->checks.boolcount.objectiveCountIndex - 1] < e->objectiveCountValue)) continue;
                if (e->checks.boolcount.countBelow != 1) break;
                if (gObjectiveCounts[e->checks.boolcount.objectiveCountIndex - 1] >= e->objectiveCountValue) continue;
                break;
            case 1:
                e->checks.timer.timer -= dt;
                if (e->checks.timer.timer > 0.0f) continue;
                break;
            default:
                continue;
        }
        e->active = 0;
        if (e->unk0D == 0) {
            e->handle();
        }
    }
    return 1;
}

s32 initializeObjectiveHandles(void) {
    s32 i;

    for (i = 0x2F; i >= 0; i--) {
        simpleCheckHandles[i].active = 0;
    }
    return 1;
}

s32 addBooleanCountHandle(void (*handle)(), u8 booleanIndex, u8 booleanValue, u8 checkIndex, u32 checkCount, u8 countBelow) {
    s32 i;

    for (i = 0; i < 0x30; i++) {
        if (simpleCheckHandles[i].active == 0) break;
    }

    if (i == 0x30) {
        return 0;
    } else { 
        simpleCheckHandles[i].active = 1;
        simpleCheckHandles[i].unk0D = 0;
        simpleCheckHandles[i].checkType = 0;
        simpleCheckHandles[i].handle = handle;
        simpleCheckHandles[i].checks.boolcount.objectiveBooleanIndex = booleanIndex;
        simpleCheckHandles[i].checks.boolcount.objectiveBooleanValue = booleanValue;
        simpleCheckHandles[i].checks.boolcount.objectiveCountIndex = checkIndex;
        simpleCheckHandles[i].objectiveCountValue = checkCount;
        simpleCheckHandles[i].checks.boolcount.countBelow = countBelow;
        return 1;
    }
}

s32 addTimerHandle(void (*handle)(), f32 timerValue) {
    s32 i;

    for (i = 0; i < 0x30; i++) {
        if (simpleCheckHandles[i].active == 0) break;
    }

    if (i == 0x30) {
        return 0;
    } else {
        simpleCheckHandles[i].active = 1;
        simpleCheckHandles[i].unk0D = 0;
        simpleCheckHandles[i].checkType = 1;
        simpleCheckHandles[i].handle = handle;
        simpleCheckHandles[i].checks.timer.timer = timerValue;
        return 1;
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/scripted_actor_effects", fake_func_800FA248);

/* Trailing .rodata padding words that followed D_mission_overlay_800A8F64 (0.5f, now a C literal). */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        "    .word 0xAFBF002C\n"
        "    .word 0xAFBE0028\n"
        ".section .text");
#endif
