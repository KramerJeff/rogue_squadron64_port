#include "main/world_devastator.c"

#include <stddef.h>

#include "factor5_list.h"
#include "main/heavy_mech_effects.h"
#include "main/object_collision.h"
#include "mission_overlay/object_context_pool.h"

_Static_assert(offsetof(struct WdActorObject, ownerSlot) == offsetof(struct ActorObject, npcSlot), "devastator view npc slot");
_Static_assert(offsetof(struct WdActorMoveView, moveType) == offsetof(struct ActorObject, moveType), "devastator view move type");
_Static_assert(offsetof(struct WdHitSrc, part) == offsetof(struct SegmentSphereHit, part), "devastator hit view part");
_Static_assert(sizeof(((struct WdCtx *)0)->audio1) >= sizeof(struct SndEmitter), "devastator audio node 1 holds an emitter");
_Static_assert(sizeof(((struct WdCtx *)0)->audio2) >= sizeof(struct SndEmitter), "devastator audio node 2 holds an emitter");
_Static_assert(offsetof(struct WdVortexMesh, node) == offsetof(struct MeshInstance, meshdef0), "devastator vortex mesh node");
_Static_assert(offsetof(struct WdVortexMesh, rootMtx) == offsetof(struct MeshInstance, meshdef0[0].mtx), "devastator vortex mesh matrix");
_Static_assert(offsetof(struct WdVortexMeshDef, scale) == offsetof(struct object_entry, afloat), "devastator vortex mesh scale");
_Static_assert(offsetof(struct WdVortexMeshDef, radius) == offsetof(struct object_entry, afloat_list[2]), "devastator vortex mesh radius");
_Static_assert(offsetof(struct WdTurretInitCtx, tmpl) == offsetof(struct WdTurretCtx, rec), "devastator turret init view template");
_Static_assert(offsetof(struct WdTurretInitCtx, actor) == offsetof(struct WdTurretCtx, obj), "devastator turret init view actor");
_Static_assert(offsetof(struct WdTurretInitCtx, turnRate) == offsetof(struct WdTurretCtx, turnRate), "devastator turret init view turn rate");
_Static_assert(offsetof(struct WdTurretInitCtx, recoil) == offsetof(struct WdTurretCtx, recoil), "devastator turret init view recoil");
_Static_assert(offsetof(struct WdTurretInitCtx, type) == offsetof(struct WdTurretCtx, type), "devastator turret init view type");
_Static_assert(offsetof(struct WdTurretInitCtx, state) == offsetof(struct WdTurretCtx, state), "devastator turret init view state");
_Static_assert(offsetof(struct WdTurretInitCtx, muzzleIndex) == offsetof(struct WdTurretCtx, padAE), "devastator turret init view muzzle");
_Static_assert(offsetof(struct WdTurretInitOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator turret init owner ctx");
_Static_assert(offsetof(struct WdHeavyTmpl, velocity) == offsetof(struct HeavyMechPartTmpl, velocity), "devastator template velocity");
_Static_assert(offsetof(struct WdHeavyTmpl, accelY) == offsetof(struct HeavyMechPartTmpl, accelY), "devastator template accelY");
_Static_assert(offsetof(struct WdHeavyTmpl, timer) == offsetof(struct HeavyMechPartTmpl, timer), "devastator template timer");
_Static_assert(offsetof(struct WdHeavyTmpl, bounce) == offsetof(struct HeavyMechPartTmpl, bounce), "devastator template bounce");
_Static_assert(offsetof(struct WdHeavyTmpl, pivotX) == offsetof(struct HeavyMechPartTmpl, pivot), "devastator template pivot");
_Static_assert(offsetof(struct WdHeavyTmpl, spinRate) == offsetof(struct HeavyMechPartTmpl, spinRate), "devastator template spinRate");
_Static_assert(offsetof(struct WdNpcSelf, ctx) == offsetof(struct NpcContext, ctx), "devastator npc view ctx");
_Static_assert(offsetof(struct WdNpcSelf, frame) == offsetof(struct NpcContext, frame), "devastator npc view frame");
_Static_assert(offsetof(struct WdNpcSelf, mesh) == offsetof(struct NpcContext, mesh), "devastator npc view mesh");
_Static_assert(offsetof(struct WdNpcSelf, flags) == offsetof(struct NpcContext, flags), "devastator npc view flags");
_Static_assert(offsetof(struct WdNpcSelf, index) == offsetof(struct NpcContext, slot), "devastator npc view index is the npc slot");

static void *wdIdentity[3];
static int wdIdentityCount;
void *rs64t_last_identity;
static f32 wdFirstMove[3];
static int wdMoves;
static void *wdFrameDst;
static u16 wdFrameSlot;

void setMat34Identity(Mat4x3 m) {
    rs64t_last_identity = m;
    if (wdIdentityCount < 3) {
        wdIdentity[wdIdentityCount] = m;
    }
    wdIdentityCount++;
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    if (wdMoves++ == 0) {
        wdFirstMove[0] = x;
        wdFirstMove[1] = y;
        wdFirstMove[2] = z;
    }
}

void buildMat34FromFrame(Mat4x3 dst, Mat4x3 frame, f32 scale) {
    s32 i;

    wdFrameDst = dst;
    for (i = 0; i < 12; i++) {
        ((f32 *)dst)[i] = frame[i / 3][i % 3] * scale;
    }
}

int rs64t_actor_wd_turret_draw(void) {
    static struct WdTurretCtx obj;
    static struct NpcContext owner;
    static struct MeshInstance mesh;
    static struct meshdef0_inner nodes[3];
    static struct meshdef0 defs[3];
    static struct NpcRenderMsg draw;
    s32 i;

    __builtin_memset(&obj, 0, sizeof(obj));
    obj.mesh = (u8 *)&mesh;
    for (i = 0; i < 3; i++) {
        defs[i].flags = 1;
        defs[i].somevector0[0] = 1.0f;
        defs[i].somevector0[1] = 2.0f;
        defs[i].somevector0[2] = 3.0f;
        obj.nodes[i] = (u8 *)&nodes[i];
        obj.meshNodes[i] = (u8 *)&defs[i];
    }
    owner.ctx = (void *)&obj;
    wdIdentityCount = 0;
    wdMoves = 0;
    worldDevastatorTurretNpcHandler((u8 *)&owner, 4, (u8 *)&draw);
    return wdFrameDst == (void *)mesh.meshdef0[0].mtx && wdIdentityCount == 3 && wdIdentity[0] == (void *)nodes[0].mtx &&
           wdIdentity[2] == (void *)nodes[2].mtx && wdFirstMove[0] == -1.0f && wdFirstMove[2] == -3.0f;
}

void rs64t_wd_vortex_hit(unsigned long *o) {
    o[0] = offsetof(struct WdVortexHitMsg, hit);
    o[1] = sizeof(((struct WdVortexHitMsg *)0)->hit);
}

void rs64t_wd_debris_draw(int *o) {
    static struct VacuumDebrisCtx ctx;
    static struct VacuumDebrisOwner owner;
    static struct MeshInstance mesh;
    static struct MeshInstance before;
    static struct VacuumDebrisSrc emitter;
    static struct VacuumDebrisSrc particle;
    static struct UnkRenderCtx *render[1];
    struct VacuumDebrisMsg msg = { &emitter, &particle, 0.0f, render };
    struct meshdef0_inner *node = &mesh.meshdef0[0];

    node->parent = (struct meshdef0 *)&emitter;
    node->firstChild = (struct meshdef0 *)&particle;
    node->meshdef1_pointer = &mesh.meshdef1[0];
    node->two_floats[0] = 5.0f;
    before = mesh;
    emitter.pos[0] = 10.0f;
    particle.pos[0] = 1.0f;
    ctx.mesh = (void *)&mesh;
    ctx.baseScale = 2.0f;
    owner.ctx = &ctx;
    vacuumDebrisParticleHandler(&owner, 4, &msg);
    o[0] = __builtin_memcmp(&mesh, &before, offsetof(struct MeshInstance, meshdef0[0].mtx)) == 0;
    o[1] = node->mtx[0][0] == 22.0f;
}

void rs64t_wd_tilt(int *o) {
    static struct WdCtx ctx;

    __builtin_memset(&ctx, 0, sizeof(ctx));
    ctx.partsDead = 7;
    ctx.partsDeadCount = 3;
    tiltWorldDevastatorForDeadParts((void *)&ctx, 0.1f);
    o[0] = ctx.collapsing == 1;
    o[1] = ctx.partsDead == 7 && ctx.partsDeadCount == 3;
}

void rs64t_wd_fall(int *o) {
    static struct WdCtx ctx;
    static struct ActorObject actor;
    s32 i;

    __builtin_memset(&ctx, 0, sizeof(ctx));
    ctx.obj = &actor;
    ctx.tmpl = (void *)&actor;
    ctx.mesh = (void *)&actor;
    actor.npcSlot = 42;
    wdFrameSlot = 0;
    ctx.scale = 2.0f;
    ctx.frame.m[0][1] = 5.0f;
    ctx.savedFrame.m[0][1] = 5.0f;
    for (i = 0; i < 4; i++) {
        ctx.partNpc[i] = 0xFFFF;
    }
    ctx.partNpc[2] = 7;
    ctx.emitterCount = 2;
    ctx.emitter[0] = 0xFFFF;
    ctx.emitter[1] = 9;
    updateWorldDevastatorFall((void *)&ctx, 0.1f);
    o[0] = ctx.state == 3;
    o[1] = ctx.scaleY == 2.0f;
    o[2] = ctx.partNpc[2] == 0xFFFF;
    o[3] = ctx.emitter[1] == 0xFFFF && ctx.emitterCount == 2;
    o[4] = ctx.obj == &actor && ctx.tmpl == (void *)&actor && ctx.mesh == (void *)&actor && ctx.radius == 0.0f;
    o[5] = wdFrameSlot == 42;
}

void rs64t_wd_vacuum_timer(int *o) {
    static struct WdCtx ctx;

    __builtin_memset(&ctx, 0, sizeof(ctx));
    ctx.vacuumTimer = 1.0f;
    spawnWorldDevastatorVacuumDebris((void *)&ctx);
    o[0] = ctx.vacuumTimer < 1.0f && ctx.vacuumTimer > 0.9f;
}

void rs64t_wd_init(int *o) {
    static struct WdCtx ctx;
    static struct NpcContext owner;
    static struct ActorObject actor;
    static f32 item[0x100];

    __builtin_memset(&ctx, 0, sizeof(ctx));
    ctx.tmpl = (void *)item;
    ctx.obj = &actor;
    ctx.state = 5;
    ctx.vacuumTimer = 3.0f;
    ctx.collapsing = 1;
    ctx.partsDeadCount = 2;
    ctx.shieldUp = 0;
    ctx.emitterCount = 4;
    owner.ctx = (void *)&ctx;
    initWorldDevastatorActor((void *)&owner);
    o[0] = ctx.state == 0;
    o[1] = ctx.vacuumTimer == 0.0f;
    o[2] = ctx.collapsing == 0 && ctx.partsDeadCount == 0 && ctx.shieldUp == 1;
    o[3] = ctx.emitterCount == 4 && ctx.tmpl == (void *)item && ctx.obj == &actor;
}

void zmemcpy(void *dst, void *src, u32 size) {
    __builtin_memcpy(dst, src, size);
}

#define WD_SAME(view, field, name) \
    _Static_assert(offsetof(struct view, field) == offsetof(struct WdCtx, name), "devastator " #view " " #field)
#define WD_TILT(view, field, tilt) \
    _Static_assert(offsetof(struct view, field) == offsetof(struct WdTiltCtx, tilt), "devastator " #view " " #field)

WD_SAME(WdTiltCtx, frame, frame);
WD_SAME(WdTiltCtx, tiltAngle, pad5C);
WD_SAME(WdTiltCtx, collapsing, collapsing);
WD_SAME(WdTiltCtx, partsDead, partsDead);
WD_SAME(WdTiltCtx, partsDeadCount, partsDeadCount);
WD_SAME(WdFallCtx, obj, obj);
WD_SAME(WdFallCtx, scale, scale);
WD_SAME(WdFallCtx, scaleY, scaleY);
WD_SAME(WdFallCtx, minScaleY, pad48);
WD_SAME(WdFallCtx, partNpc, partNpc);
WD_SAME(WdFallCtx, state, state);
WD_SAME(WdFallCtx, emitterCount, emitterCount);
WD_SAME(WdFallCtx, emitter, emitter);
WD_SAME(WdFallCtx, savedFrame, savedFrame);
WD_SAME(WdSettleCtx, scale, scale);
WD_SAME(WdSettleCtx, scaleY, scaleY);
WD_SAME(WdSettleCtx, minScaleY, pad48);
WD_TILT(WdSettleCtx, tiltQuat, tiltQuat);
WD_TILT(WdSettleCtx, tiltAxis, tiltAxis);
WD_SAME(WdTurretSpawnCtx, mesh, mesh);
WD_SAME(WdTurretSpawnCtx, tmpl, tmpl);
WD_SAME(WdTurretSpawnCtx, obj, obj);
WD_SAME(WdTurretSpawnCtx, emitterCount, emitterCount);
WD_SAME(WdTurretSpawnCtx, emitter, emitter);
WD_SAME(WdTurretSpawnCtx, shieldGen, shieldGen);
WD_SAME(WdVortexSpawnCtx, mesh, mesh);
WD_SAME(WdVortexSpawnCtx, tmpl, tmpl);
WD_SAME(WdVortexSpawnCtx, obj, obj);
WD_TILT(WdVortexSpawnCtx, partPos, part0Pos);
WD_SAME(WdVortexSpawnCtx, vortex, vortex);
WD_SAME(WdVortexSpawnCtx, deadVortex, deadVortex);
WD_SAME(WdVortexSpawnCtx, shieldPart, shieldPart);
WD_SAME(WdVortexSpawnCtx, partNpc, partNpc);
WD_SAME(WdVortexSpawnCtx, partEffect, partEffect);
WD_SAME(WdVacuumCtx, mesh, mesh);
WD_SAME(WdVacuumCtx, seg, seg);
WD_SAME(WdVacuumCtx, vacuumTimer, vacuumTimer);
WD_SAME(WdInitCtx, tmpl, tmpl);
WD_SAME(WdInitCtx, actor, obj);
WD_SAME(WdInitCtx, sway, sway);
WD_SAME(WdInitCtx, swaySpeed, swaySpeed);
WD_TILT(WdInitCtx, tiltAngle, tiltAngle);
WD_TILT(WdInitCtx, tiltBlend, tiltBlend);
WD_TILT(WdInitCtx, firstDeadParts, firstDeadParts);
WD_SAME(WdInitCtx, collapsing, collapsing);
WD_SAME(WdInitCtx, vacuumDot, vacuumDot);
WD_SAME(WdInitCtx, part0Health, partHealth);
WD_SAME(WdInitCtx, shieldUp, shieldUp);
WD_SAME(WdInitCtx, partsDead, partsDead);
WD_SAME(WdInitCtx, partsDeadCount, partsDeadCount);
WD_SAME(WdInitCtx, state, state);
WD_SAME(WdInitCtx, vacuumTimer, vacuumTimer);
_Static_assert(offsetof(struct WdInitOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator init owner ctx");
_Static_assert(sizeof(struct WdTiltCtx) <= sizeof(struct WdCtx) && sizeof(struct WdFallCtx) <= sizeof(struct WdCtx) &&
               sizeof(struct WdTurretSpawnCtx) <= sizeof(struct WdCtx) && sizeof(struct WdVacuumCtx) <= sizeof(struct WdCtx) &&
               sizeof(struct WdInitCtx) <= sizeof(struct WdCtx), "devastator views stay inside the context");

static int wdParentGone;

void *getNpcFrame(u16 slot) {
    if (wdParentGone) {
        return NULL;
    }
    static Mat4x3 frame;

    wdFrameSlot = slot;
    return frame;
}


struct NpcContext *getNpcContextByIndex(u16 slot UNUSED) {
    static struct NpcContext owner;
    static void *mesh[sizeof(struct MeshInstance) / sizeof(void *)];
    static f32 model[0x100];
    u32 i;

    for (i = 0; i < sizeof(mesh) / sizeof(mesh[0]); i++) {
        mesh[i] = model;
    }
    owner.mesh = (void *)mesh;
    return &owner;
}

static void *wdAimCleared;

void clearPendingChildNpc(struct ActorObject *actor) {
    wdAimCleared = actor;
}

int rs64t_wd_turret_aim_actor(void) {
    static struct WdTurretCtx obj;
    static struct ActorObject actor;
    static u8 rec[8];

    __builtin_memset(&obj, 0, sizeof(obj));
    obj.rec = rec;
    obj.obj = &actor;
    wdAimCleared = NULL;
    aimOrientNpcTowardTarget((struct WdTurretAimCtx *)&obj, 0.1f);
    return wdAimCleared == (void *)&actor;
}

#define WD_TURRET(view, field, name) \
    _Static_assert(offsetof(struct view, field) == offsetof(struct WdTurretCtx, name), "devastator " #view " " #field)

WD_TURRET(WdTurretInitCtx, nodes, nodes);
WD_TURRET(WdTurretInitCtx, scale, scale);
WD_TURRET(WdTurretAimCtx, frame, frame);
WD_TURRET(WdTurretAimCtx, actor, obj);
WD_TURRET(WdTurretAimCtx, radius, scale);
WD_TURRET(WdTurretAimCtx, yaw, yaw);
WD_TURRET(WdTurretAimCtx, pitch, pitch);
WD_TURRET(WdTurretAimCtx, turnRate, turnRate);
WD_TURRET(WdTurretAimCtx, type, type);

_Static_assert(offsetof(struct WdShieldInitCtx, actor) == offsetof(struct WdShieldCtx, actor), "devastator shield init view actor");
_Static_assert(offsetof(struct WdShieldInitCtx, state) == offsetof(struct WdShieldCtx, state), "devastator shield init view state");
_Static_assert(offsetof(struct WdShieldInitOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator shield init owner ctx");

static const char *wdPointNames[] = { "tpt0", "xyz0", "spt1", "btm0", "sdh2", "btg1" };
static u32 wdPointNext;
static s16 wdSpawnTypes[8];
static u32 wdSpawnCount;

u8 readNextAttachPoint(struct UnkNameTreeCursor *cursor) {
    if (wdPointNext >= sizeof(wdPointNames) / sizeof(wdPointNames[0])) {
        return 0;
    }
    __builtin_memcpy(cursor, wdPointNames[wdPointNext++], 5);
    return 1;
}

u8 readFirstAttachPoint(struct UnkNameTreeOwner *inst UNUSED, struct UnkNameTreeCursor *cursor) {
    wdPointNext = 0;
    return readNextAttachPoint(cursor);
}

void *getLevelDatItemByName(char *name UNUSED) {
    static u8 item[8];

    return item;
}

u16 spawnNpcOfType(npc_update handler, void *msg, u32 size UNUSED, u8 priority UNUSED) {
    if (handler == (npc_update)worldDevastatorTurretNpcHandler && wdSpawnCount < 8) {
        wdSpawnTypes[wdSpawnCount] = ((struct WdTurretSpawn *)msg)->type;
    }
    return 100 + wdSpawnCount++;
}

void rs64t_wd_turret_list(int *o) {
    static struct WdCtx ctx;
    static struct ActorObject actor;
    static struct WdTemplateTurretView tmpl;

    __builtin_memset(&ctx, 0, sizeof(ctx));
    ctx.tmpl = (void *)&tmpl;
    ctx.obj = &actor;
    wdSpawnCount = 0;
    spawnWorldDevastatorTurrets((void *)&ctx);
    o[0] = ctx.emitterCount == 5;
    o[1] = wdSpawnTypes[0] == 0 && wdSpawnTypes[1] == 3 && wdSpawnTypes[2] == 4 && wdSpawnTypes[3] == 2 && wdSpawnTypes[4] == 1;
    o[2] = ctx.emitter[0] == 100 && ctx.emitter[4] == 104 && ctx.shieldGen == 105;
}

static char *wdHobName;

struct MeshInstance *instantiateHobObjectByName(char *name) {
    static struct MeshInstance mesh;
    static struct object_entry entry;

    wdHobName = name;
    entry.afloat = 4.0f;
    mesh.object_entry = &entry;
    return &mesh;
}

void rs64t_wd_turret_spawn_msg(int *o) {
    static struct WdTurretCtx obj;
    static struct NpcContext owner;
    static u8 item[8];
    struct WdTurretSpawn msg;

    __builtin_memset(&obj, 0, sizeof(obj));
    __builtin_memset(&msg, 0, sizeof(msg));
    msg.datItem = item;
    msg.frame[0][0] = 11.0f;
    msg.frame[2][1] = 1.0f;
    msg.scale = 2.0f;
    msg.parent = 7;
    msg.type = 3;
    owner.ctx = (void *)&obj;
    wdHobName = NULL;
    wdFrameSlot = 0;
    worldDevastatorTurretNpcHandler((u8 *)&owner, 1, (u8 *)&msg);
    o[0] = wdHobName != NULL && __builtin_strcmp(wdHobName, "spt") == 0 && obj.type == 3;
    o[1] = obj.rec == item && obj.frame.m[0][0] == 11.0f && obj.frame.m[2][1] == 1.0f;
    o[2] = obj.scale == 0.5f;
    o[3] = obj.link == 7 && wdFrameSlot == 7;
}

static f32 *wdShotScale;

s32 triggerCueWithSlotEffect(struct ActorObject *actor UNUSED, s32 cue UNUSED, f32 *pos UNUSED, f32 *scale, u8 flag UNUSED, f32 speed UNUSED, f32 t UNUSED) {
    wdShotScale = scale;
    return 0;
}

u8 checkGunLineOfFireAhead(struct ActorObject *actor UNUSED, u8 *frame UNUSED, f32 range UNUSED, s32 flag UNUSED, f32 *t) {
    *t = 0.0f;
    return 1;
}

void *getObjectMeshTransformOrLocal(struct ActorObject *actor UNUSED, void *buf) {
    __builtin_memset(buf, 0, sizeof(Mat4x3));
    return buf;
}

void rs64t_wd_turret_shots(int *o) {
    static struct WdTurretCtx obj;
    static struct NpcContext owner;
    static struct ActorObject actor;
    static struct WdGuidedTurretTemplate tmpl;
    s32 shots = 3;

    __builtin_memset(&obj, 0, sizeof(obj));
    obj.obj = &actor;
    obj.type = 1;
    obj.yaw = 37.5f;
    obj.mat[3][2] = 5.0f;
    obj.recoilPhase = 1.0f;
    owner.ctx = (void *)&obj;
    wdShotScale = NULL;
    fireWdTurretTwinShot((void *)&owner);
    o[0] = obj.mat[3][2] == 5.0f && obj.recoilPhase == 0.0f;
    o[1] = wdShotScale == gTurretTypeParams[1].shotScale;
    __builtin_memset(&obj, 0, sizeof(obj));
    __builtin_memset(&tmpl, 0, sizeof(tmpl));
    tmpl.maxTargetHeight = 100.0f;
    obj.rec = (void *)&tmpl;
    obj.obj = &actor;
    obj.type = 4;
    obj.radius = 9.0f;
    obj.turnRate = 30.0f;
    obj.padAE = 1;
    __builtin_memcpy(&obj.shotsLeft, &shots, sizeof(shots));
    wdShotScale = NULL;
    fireWdTurretGuidedShot((void *)&owner);
    __builtin_memcpy(&shots, &obj.shotsLeft, sizeof(shots));
    o[2] = shots == 2 && obj.padAE == 2;
    o[3] = obj.radius == 9.0f && obj.turnRate == 30.0f;
    o[4] = wdShotScale == gTurretTypeParams[4].shotScale;
}

WD_TURRET(WdTurretInitCtx, recoilPhase, recoilPhase);
WD_TURRET(WdTurretInitCtx, shotsLeft, shotsLeft);
WD_TURRET(WdTurretShotCtx, mesh, mesh);
WD_TURRET(WdTurretShotCtx, tmpl, rec);
WD_TURRET(WdTurretShotCtx, actor, obj);
WD_TURRET(WdTurretShotCtx, recoilPhase, recoilPhase);
WD_TURRET(WdTurretShotCtx, type, type);
WD_TURRET(WdGuidedShotCtx, mesh, mesh);
WD_TURRET(WdGuidedShotCtx, tmpl, rec);
WD_TURRET(WdGuidedShotCtx, actor, obj);
WD_TURRET(WdGuidedShotCtx, shotsLeft, shotsLeft);
WD_TURRET(WdGuidedShotCtx, type, type);
WD_TURRET(WdGuidedShotCtx, muzzleIndex, padAE);
_Static_assert(offsetof(struct WdTurretShotOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator turret shot owner ctx");
_Static_assert(offsetof(struct WdGuidedShotOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator guided shot owner ctx");
_Static_assert(offsetof(struct VacuumDebrisOwner, ctx) == offsetof(struct NpcContext, ctx), "devastator debris owner ctx");

int rs64t_wd_children_without_parent(void) {
    static struct WdTurretCtx turret;
    static struct WdShieldCtx shield;
    static struct WdVortexCtx vortex;
    static struct NpcContext turret_npc;
    static struct WdNpcSelf shield_npc;
    static struct WdNpcSelf vortex_npc;
    f32 dt = 0.1f;
    int done = 0;

    turret_npc.ctx = (void *)&turret;
    shield_npc.ctx = (void *)&shield;
    vortex_npc.ctx = (void *)&vortex;
    wdParentGone = 1;
    turret.link = shield.parent = vortex.parent = 5;
    turret.recoilPhase = shield.tex.pos[0] = vortex.spinAngle = 3.0f;
    done += worldDevastatorTurretNpcHandler((u8 *)&turret_npc, 3, (u8 *)&dt) == 1 && turret.recoilPhase == 3.0f;
    done += npcShieldGeneratorUpdate(&shield_npc, 3, &dt) == 1 && shield.tex.pos[0] == 3.0f;
    done += npcVortexUpdate(&vortex_npc, 3, &dt) == 1 && vortex.spinAngle == 3.0f;
    wdParentGone = 0;
    return done;
}
