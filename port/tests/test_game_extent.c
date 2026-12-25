#include "main/explosion_effects.c"

#include "rs64_test.h"

static struct NpcContext npc;
static struct NpcFrameBox { f32 m[4][3]; } npcFrame = { { { 10.0f, 20.0f, 30.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f } } };

struct NpcContext *getNpcContextByIndex(u16 slot) {
    return &npc;
}

void *getNpcFrame(u16 slot) {
    return &npcFrame;
}

TEST(a_model_gives_its_own_size_and_middle) {
    static struct MeshInstance inst;
    static struct object_entry entry;
    Vec3f size;
    Vec3f middle;
    s32 i;

    inst.object_entry = &entry;
    npc.mesh = (u32)(uintptr_t)&inst;
    for (i = 0; i < 3; i++) {
        entry.bfloat_list[i] = -1.0f - i;
        entry.bfloat_list[3 + i] = 3.0f + i;
        inst.meshdef0[0].mtx[i][i] = 2.0f;
        inst.meshdef0[0].mtx[3][i] = npcFrame.m[0][i];
    }
    getNpcModelExtentAndCenter(1, size, middle);
    checkf(size[0] == 8.0f && size[1] == 12.0f && size[2] == 16.0f, "size %g %g %g, want 8 12 16", size[0], size[1], size[2]);
    checkf(__builtin_fabsf(__builtin_fabsf(middle[0]) - 2.0f) < 0.01f && __builtin_fabsf(middle[1] - 2.0f) < 0.01f &&
               __builtin_fabsf(middle[2] - 2.0f) < 0.01f,
           "middle %g %g %g, want 2 2 2 from the frame", middle[0], middle[1], middle[2]);
}
