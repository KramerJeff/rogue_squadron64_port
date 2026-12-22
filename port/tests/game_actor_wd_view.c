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
