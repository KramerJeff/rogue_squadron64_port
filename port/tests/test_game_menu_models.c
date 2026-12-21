#include "menu_overlay/menu_screens.c"

#include <stdio.h>

#include "rs64_test.h"

RS64_ZERO_STUB(initRenderStateArrays);
RS64_ZERO_STUB(quadraticEaseInOut);
RS64_ZERO_STUB(setupCameraMatrices);
RS64_ZERO_STUB(strMenuLayerFmt);

static struct MeshInstance medal;
static struct meshdef0 layers[5];
static int nextLayer;

void *findMeshInstanceNodeByName(struct UnkHmtOwner *owner, char *name, s32 *out) {
    return &layers[nextLayer++ % 5];
}

static int linked_in_order(void *head, int count) {
    struct meshdef0_inner *n = head;
    int i;

    for (i = 0; i < count; i++) {
        if (n != &layers[count - 1 - i].inner || n->mtx[0][0] == 0.0f) {
            return 0;
        }
        if (n->prev_meshdef0_pointer != (i == 0 ? NULL : (struct meshdef0 *)&layers[count - i].inner)) {
            return 0;
        }
        n = (struct meshdef0_inner *)n->next_meshdef0_pointer;
    }
    return n == NULL && layers[0].flags == 0x5A5A && layers[count - 1].inner.meshdef1_pointer == NULL;
}


static u32 envFace[10];
static s16 envVerts[1][4];
static s16 envNormals[1][4] = { { 0, 100, 0, 0 } };

static void build_env_face(void) {
    __builtin_memset(envFace, 0, sizeof(envFace));
    envFace[0] = 4;
    envFace[1] = (40u << 22) | (12u << 16) | 0x140 | 7;
    envVerts[0][0] = envVerts[0][1] = envVerts[0][2] = 0;
}

TEST(medal_env_map_reads_the_face_group) {
    static struct meshdef1 mesh;
    static struct facegroup group;
    Mat4x3 mtx = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
    f32 eye[3] = { -0.5f, 0.0f, -1.0f };
    Vec3f dir;
    u32 want;
    build_env_face();
    group.face_offset = (struct face *)envFace;
    group.face_count = 1;
    mesh.facegroup_pointer = &group;
    mesh.vertex_pointers[0] = (struct vertex *)envVerts;
    mesh.vertex_pointers[1] = (struct vertex *)envNormals;
    computeScaledEnvMapUvs((struct EnvMapMesh *)&mesh, mtx, eye, 2.0f);
    dir[0] = 0.5f;
    dir[1] = 0.0f;
    dir[2] = 1.0f;
    normalize_vector(dir);
    want = ((u32)(u16)(s32)(2.0f * (1.0f - dir[0]) * 4096.0f) << 16) | (u16)(s32)(2.0f * (1.0f - dir[2]) * 4096.0f);
    check(envFace[7] == want && envFace[9] == want, "medal env map writes uv words from the face group");
}

TEST(controller_layers_link_by_name) {
    void *list[8];

    memset(layers, 0, sizeof(layers));
    memset(list, 0, sizeof(list));
    layers[0].flags = 0x5A5A;
    nextLayer = 0;
    drawControllerModel(list, 1.0f, 0.0f, 0.0f);
    check(linked_in_order(list[0], 5), "controller layers are posed and linked through the node fields");
}

TEST(helmet_layers_link_by_name) {
    void *list[8];

    memset(layers, 0, sizeof(layers));
    memset(list, 0, sizeof(list));
    layers[2].flags = 0x5A5A;
    nextLayer = 2;
    drawHelmetModel(list, 1.0f);
    check(layers[3].inner.next_meshdef0_pointer == &layers[2] && layers[2].inner.prev_meshdef0_pointer == &layers[3] &&
              layers[3].inner.prev_meshdef0_pointer == NULL && layers[2].inner.mtx[0][0] != 0.0f && layers[2].flags == 0x5A5A &&
              list[0] == &layers[0].inner && layers[0].inner.next_meshdef0_pointer == &layers[4] &&
              layers[4].inner.prev_meshdef0_pointer == &layers[0] && layers[0].inner.mtx[0][0] != 0.0f,
          "helmet layers are posed and linked through the node fields");
}

TEST(medal_matrix_is_the_root_node) {
    gMedalModel = &medal;
    check((void *)MEDAL_MAT == (void *)medal.meshdef0[0].mtx, "medal env map uses the instance's root matrix");
}
