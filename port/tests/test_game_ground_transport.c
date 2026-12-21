#include "mission_overlay/npc_ground_transport.c"

#include <stddef.h>
#include <stdio.h>

#include "rs64_test.h"

static void *identityDst;
static f32 firstMove[3];
static int moves;

void setMat34Identity(Mat4x3 m) {
    identityDst = m;
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    if (moves++ == 0) {
        firstMove[0] = x;
        firstMove[1] = y;
        firstMove[2] = z;
    }
}

void rotateMat34Y(Mat4x3 m, f32 a) {
}

static void *frameDst;

void buildMat34FromFrame(Mat4x3 dst, Mat4x3 frame, f32 scale) {
    frameDst = dst;
}

TEST(transport_views_name_the_actor_and_mesh) {
    check(offsetof(struct NpcObj, objState) == offsetof(struct ActorObject, payload), "transport object state is the payload");
    check(offsetof(struct NpcNodeXform, flags) == offsetof(struct meshdef0, flags), "transport node transform flags");
    check(offsetof(struct NpcNodeXform, pivot) == offsetof(struct meshdef0, somevector0), "transport node transform pivot");
    check(sizeof(((struct NpcObjState *)0)->node) >= sizeof(struct SndEmitter), "transport turret audio node holds an emitter");
    check(sizeof(((struct NpcActor *)0)->audio) >= sizeof(struct SndEmitter), "transport engine audio node holds an emitter");
}

TEST(turret_matrices_go_to_the_node_matrix) {
    static struct meshdef0_inner nodes[2];
    static struct meshdef0 def;
    static struct NpcActor actor;
    static struct MeshInstance mesh;

    __builtin_memset(&actor, 0, sizeof(actor));
    def.flags = 1;
    def.somevector0[0] = 1.0f;
    def.somevector0[1] = 2.0f;
    def.somevector0[2] = 3.0f;
    actor.mesh = &mesh;
    actor.yawNodes[0] = (u8 *)&nodes[1];
    actor.yawNodeDefs[0] = (struct NpcNodeXform *)&def;
    moves = 0;
    updateGroundTransportTurretMatrices(&actor, 0.0f);
    check(identityDst == (void *)nodes[1].mtx, "transport turret pose goes to the node matrix");
    check(moves > 0 && firstMove[0] == -1.0f && firstMove[1] == -2.0f && firstMove[2] == -3.0f,
          "transport turret pose reads the node pivot");
    check(frameDst == (void *)mesh.meshdef0[0].mtx, "transport frame goes to the root node matrix");
}
