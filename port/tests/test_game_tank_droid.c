#include "mission_overlay/npc_tank_droid.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "rs64_test.h"

static struct MeshInstance mesh;
static struct object_entry entry;
static struct meshdef0_inner nodes[2];
static u8 obj[0x40];
static void *meshSeen;
static void *objSeen;
static void *moveDst;
static void *released;

u16 gNpcCategoryHeads[0x20];
s32 gMissionDifficulty;

struct MeshInstance *instantiateHobObjectByName(char *name) {
    return &mesh;
}

void *findMeshInstanceNodeByName(struct UnkHmtOwner *inst, char *name, s32 *out) {
    return name[0] == 't' ? &nodes[0] : &nodes[1];
}

s32 createAndInitObject(struct ActorObject **out, s32 extra, struct NpcContext *npc,
                        void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *),
                        struct UnkObjectSpawnData *spawn) {
    *out = (struct ActorObject *)obj;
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
    moveDst = m;
}

s32 computeAttachPointTransform(struct MeshInstance *m, char *name, s32 i, f32 *out, Mat4x3 mtx, s32 k) {
    meshSeen = m;
    return 0;
}

u8 checkGunLineOfFire(struct ActorObject *o, f32 *v, s32 i, f32 *p) {
    objSeen = o;
    return 0;
}

void resolveNpcAttachmentPos(struct ActorObject *o, Mat4x3 m, f32 a, f32 b) {
}

s32 initActorRenderDescriptorIfUninit(struct ActorObject *o, u8 a, struct UnkActorRenderDesc *d, u8 b, struct ObjectiveCallArgs *c) {
    return 0;
}

s32 getNpcCurrentHealth(struct ActorObject *o) {
    return 1;
}

s32 clearPendingAndDestroyChildNpc(void **p) {
    return 0;
}

void releaseMeshInstance(struct MeshInstance *m) {
    released = m;
}

TEST(tank_droid_views_name_the_mesh) {
    check(offsetof(TankDroidBone, flags) == offsetof(struct meshdef0, flags), "tank droid bone flags");
    check(offsetof(TankDroidBone, pivotX) == offsetof(struct meshdef0, somevector0), "tank droid bone pivot");
}

TEST(tank_droid_spawns_fires_and_frees_through_its_context) {
    static u64 block[0x60];
    static struct NpcContext owner;
    static u32 rec[0x40];

    rec[0x8C / 4] = 0x80;
    rec[0x80 / 4] = '-';
    entry.afloat = 1.0f;
    mesh.object_entry = &entry;
    owner.ctx = (void *)block;
    npcTankDroidUpdate((u8 *)&owner, 1, (u8 *)rec);
    check(moveDst == (void *)mesh.meshdef0[0].mtx, "spawn places the root node matrix");
    check(owner.frame == (void *)block, "spawn sets the npc frame");
    check(owner.mesh == (u32)(uintptr_t)&mesh, "spawn sets the npc mesh");
    meshSeen = NULL;
    objSeen = NULL;
    ((s32 (*)(struct NpcContext *, s32))fireTankDroidWeaponB)(&owner, 0);
    check(meshSeen == &mesh && objSeen == obj, "the gun reads the droid mesh and object");
    released = NULL;
    npcTankDroidUpdate((u8 *)&owner, 2, NULL);
    check(released == &mesh, "free releases the droid mesh");
}
