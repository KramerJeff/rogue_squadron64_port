#include "main/shield_ripple_npcs.c"

#include <stdio.h>

#include "rs64_test.h"

static u8 heap[0x100];

void *rs_malloc(u32 size, u16 flags) {
    return size <= sizeof(heap) ? heap : NULL;
}

TEST(shield_mesh_state_reads_the_mesh_by_name) {
    static struct MeshInstance inst;
    static struct meshdef1 instMesh;
    static struct meshdef1 src;
    static struct facegroup group;
    static u32 face[6];
    static s16 verts[4];
    static HaMeshState state;
    u32 **out;

    face[0] = 0x18;
    face[1] = 0x06084000;
    ((u16 *)&face[2])[0] = 0;
    ((u16 *)&face[2])[1] = 5;
    ((u16 *)&face[2])[2] = 5;
    ((u16 *)&face[2])[3] = 5;
    group.face_offset = (struct face *)face;
    group.face_count = 1;
    src.vertex_counts[0] = 1;
    src.facegroup_pointer = &group;
    src.vertex_pointers[0] = (struct vertex *)verts;
    instMesh.sourceMesh = (uintptr_t)&src;
    inst.meshdef0[0].meshdef1_pointer = &instMesh;
    __builtin_memset(&state, 0xFF, sizeof(state));
    allocateNpcMeshVertexBuffer((u8 *)&state, (u8 *)&inst);
    check((void *)state.mesh == (void *)&src, "shield state keeps the source mesh");
    out = (u32 **)state.out;
    check(out[0] == &face[4] && out[1] == NULL, "shield colour list points at the face colours");
    check(state.slot[0].active == 0 && state.slot[3].active == 0, "shield ripples start idle");
    check((src.flags & 0x09010008) == 0x09010008, "shield mesh flags set");

    state.slot[1].active = 1;
    state.slot[1].t = 0.875f;
    state.slot[1].speed = 1.0f;
    npcDeformingMeshUpdate((u8 *)&state, 0.25f);
    check(state.slot[1].t == 1.125f && state.slot[1].active == 0, "shield ripple advances by name");

    state.slot[1].active = 0;
    transformMeshVerticesForNpc((struct NpcMeshState *)&state);
    check((src.flags & 0x20) != 0, "shield colours mark the source mesh");
}
