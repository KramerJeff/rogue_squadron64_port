#include "mission_overlay/npc_turret.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "rs64_test.h"

static void *meshSeen;
static void *objSeen;

s32 computeAttachPointTransform(struct MeshInstance *mesh, char *name, s32 i, f32 *out, Mat4x3 m, s32 k) {
    meshSeen = mesh;
    return 0;
}

void generatePerpEmitDirectionWithJitter(struct ActorObject *obj, f32 *v, u8 i) {
    objSeen = obj;
}

u8 checkGunLineOfFire(struct ActorObject *obj, f32 *v, s32 i, f32 *p) {
    return 0;
}

s32 gMissionDifficulty;
u16 gNpcCategoryHeads[0x20];
static struct MeshInstance spawnMesh;
static struct object_entry spawnEntry;
static struct meshdef0 spawnBones[3];
static struct meshdef0_inner spawnNodes[3];

struct MeshInstance *instantiateHobObjectByName(char *name) {
    return &spawnMesh;
}

void *findMeshInstanceNodeByName(struct UnkHmtOwner *inst, char *name, s32 *out) {
    s32 i = name[0] == 't' ? 0 : name[0] == 'b' && name[1] == 'a' && name[6] == '_' ? 1 : 2;
    *out = (s32)(intptr_t)&spawnBones[i];
    return &spawnNodes[i];
}

s32 createAndInitObject(struct ActorObject **out, s32 extra, struct NpcContext *npc,
                        void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *),
                        struct UnkObjectSpawnData *spawn) {
    return 1;
}

u16 linkNpcIntoChain(u16 head, struct NpcContext *npc) {
    return 1;
}

void setFrameFromEulerAngles(Mat4x3 m, f32 x, f32 y, f32 z) {
}

void buildScaleMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
}

void rotateMat34X(Mat4x3 m, f32 a) {
}

void rotateMat34Y(Mat4x3 m, f32 a) {
}

void rotateMat34Z(Mat4x3 m, f32 a) {
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
}

TEST(turret_views_name_the_context) {
    check(offsetof(struct NiObj, tmpl) == offsetof(struct TurretCtx, tmpl), "reset view: template");
    check(offsetof(struct NiObj, obj) == offsetof(struct TurretCtx, obj), "reset view: object");
    check(offsetof(struct NiObj, kind) == offsetof(struct TurretCtx, kind), "reset view: kind");
    check(offsetof(struct NiObj, timer) == offsetof(struct TurretCtx, timer), "reset view: timer");
    check(offsetof(NiActor, obj) == offsetof(struct NpcContext, ctx), "reset view: owner context");
    check(offsetof(struct TurretOwner, ctx) == offsetof(struct NpcContext, ctx), "gun owner context");
    check(sizeof(((struct TurretCtx *)0)->audio) >= sizeof(struct SndEmitter), "turret audio node holds an emitter");
}

TEST(turret_guns_read_the_context_by_name) {
    static struct TurretCtx ctx;
    static struct NpcContext owner;
    static u8 mesh[16];
    static u8 obj[16];

    ctx.mesh = (struct MeshInstance *)mesh;
    ctx.obj = obj;
    owner.ctx = (void *)&ctx;
    meshSeen = NULL;
    objSeen = NULL;
    fireTurretSingleLaser((u8 *)&owner);
    check(meshSeen == mesh && objSeen == obj, "single laser reads the turret mesh and object");
    meshSeen = NULL;
    objSeen = NULL;
    fireTurretTwinLasers((u8 *)&owner);
    check(meshSeen == mesh && objSeen == obj, "twin lasers read the turret mesh and object");
}

TEST(turret_spawn_keeps_whole_bone_pointers) {
    static struct TurretCtx ctx;
    static struct NpcContext owner;
    static struct TurretTmpl tmpl;
    s32 i;

    __builtin_memset(&ctx, 0xFF, sizeof(ctx));
    tmpl.type = 0xD;
    tmpl.u6C.health[0] = 1;
    tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 1.0f;
    spawnEntry.afloat = 1.0f;
    spawnMesh.object_entry = &spawnEntry;
    owner.ctx = (void *)&ctx;
    npcTurretUpdate(&owner, 1, &tmpl);
    for (i = 0; i < 3; i++) {
        check(ctx.mat[i] == &spawnNodes[i] && ctx.bone[i] == &spawnBones[i], "turret spawn keeps each node's bone pointer whole");
    }
}
