#include "mission_overlay/npc_water_craft.c"

#include <stddef.h>
#include <stdio.h>

#include "factor5_list.h"

#include "rs64_test.h"

static void *frameDst;
static void *identityDst;
static f32 firstMove[3];
static int moves;

void buildMat34FromFrame(Mat4x3 dst, Mat4x3 frame, f32 scale) {
    frameDst = dst;
}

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

s32 getNpcCurrentHealth(struct ActorObject *obj) {
    return 1;
}

TEST(turret_pose_uses_the_mesh_matrices_by_name) {
    static struct {
        struct MeshInstance mi;
        struct meshdef0_inner more[4];
    } mesh;
    static struct meshdef0 bone;
    static struct CraftActor actor;

    __builtin_memset(&actor, 0, sizeof(actor));
    bone.flags = 1;
    bone.somevector0[0] = 1.0f;
    bone.somevector0[1] = 2.0f;
    bone.somevector0[2] = 3.0f;
    actor.mesh = &mesh.mi;
    actor.topNodes[0] = &mesh.more[1];
    actor.topBones[0] = (struct CraftBone *)&bone;
    moves = 0;
    poseWaterCraftTurrets(&actor, 0.0f);
    check(frameDst == (void *)mesh.mi.meshdef0[0].mtx, "craft frame goes to the root node matrix");
    check(identityDst == (void *)mesh.more[1].mtx, "turret pose goes to the node matrix");
    check(moves > 0 && firstMove[0] == -1.0f && firstMove[1] == -2.0f && firstMove[2] == -3.0f,
          "turret pose reads the bone pivot");
}

TEST(craft_audio_node_holds_an_emitter) {
    check(sizeof(((struct CraftActor *)0)->audio) >= sizeof(struct SndEmitter), "water craft audio node holds an emitter");
}
