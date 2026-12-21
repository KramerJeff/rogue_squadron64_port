#include "main/world_devastator.c"

#include <stddef.h>

unsigned long rs64t_actor_wd_slot(void) {
    return offsetof(struct WdActorObject, ownerSlot);
}

unsigned long rs64t_actor_wd_move(void) {
    return offsetof(struct WdActorMoveView, moveType);
}

unsigned long rs64t_actor_wd_hit_part(void) {
    return offsetof(struct WdHitSrc, part);
}

unsigned long rs64t_actor_wd_audio(void) {
    return sizeof(((struct WdCtx *)0)->audio1) < sizeof(((struct WdCtx *)0)->audio2) ? sizeof(((struct WdCtx *)0)->audio1)
                                                                                        : sizeof(((struct WdCtx *)0)->audio2);
}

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
    wdFrameDst = dst;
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

int rs64t_actor_wd_vortex_mesh(void) {
    return offsetof(struct WdVortexMesh, node) == offsetof(struct MeshInstance, meshdef0) &&
           offsetof(struct WdVortexMesh, rootMtx) == offsetof(struct MeshInstance, meshdef0[0].mtx) &&
           offsetof(struct WdVortexMeshDef, scale) == offsetof(struct object_entry, afloat) &&
           offsetof(struct WdVortexMeshDef, radius) == offsetof(struct object_entry, afloat_list[2]);
}

int rs64t_actor_wd_turret_init_view(void) {
    return offsetof(struct WdTurretInitCtx, tmpl) == offsetof(struct WdTurretCtx, rec) &&
           offsetof(struct WdTurretInitCtx, actor) == offsetof(struct WdTurretCtx, obj) &&
           offsetof(struct WdTurretInitCtx, turnRate) == offsetof(struct WdTurretCtx, turnRate) &&
           offsetof(struct WdTurretInitCtx, recoil) == offsetof(struct WdTurretCtx, recoil) &&
           offsetof(struct WdTurretInitCtx, type) == offsetof(struct WdTurretCtx, type) &&
           offsetof(struct WdTurretInitCtx, state) == offsetof(struct WdTurretCtx, state) &&
           offsetof(struct WdTurretInitCtx, muzzleIndex) == offsetof(struct WdTurretCtx, padAE) &&
           offsetof(struct WdTurretInitOwner, ctx) == offsetof(struct NpcContext, ctx);
}

void rs64t_heavy_tmpl_wd(unsigned long *o) {
    o[0] = offsetof(struct WdHeavyTmpl, velocity);
    o[1] = offsetof(struct WdHeavyTmpl, accelY);
    o[2] = offsetof(struct WdHeavyTmpl, timer);
    o[3] = offsetof(struct WdHeavyTmpl, bounce);
    o[4] = offsetof(struct WdHeavyTmpl, pivotX);
    o[5] = offsetof(struct WdHeavyTmpl, spinRate);
}

void rs64t_wd_vortex_hit(unsigned long *o) {
    o[0] = offsetof(struct WdVortexHitMsg, hit);
    o[1] = sizeof(((struct WdVortexHitMsg *)0)->hit);
}

void rs64t_actor_wd_npc_self(unsigned long *o) {
    o[0] = offsetof(struct WdNpcSelf, ctx);
    o[1] = offsetof(struct WdNpcSelf, frame);
    o[2] = offsetof(struct WdNpcSelf, mesh);
    o[3] = offsetof(struct WdNpcSelf, flags);
    o[4] = offsetof(struct WdNpcSelf, index);
}
