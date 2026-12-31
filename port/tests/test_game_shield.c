#include "main/shield_ripple_npcs.c"

#include <stdio.h>

#include "rs64_test.h"

static u8 heap[0x100];
static const void *dome_mesh;
static float dome_clock;
static float dome_up;
static int dome_hits;
static s16 dome_way;
static float dome_age;
static int dome_green;

void rs64_dome_show(const void *mesh, float clock, float up) {
    dome_mesh = mesh;
    dome_clock = clock;
    dome_up = up;
    dome_hits = 0;
}

void rs64_dome_hit(const short *way, float age, int green) {
    dome_hits++;
    dome_way = way[1];
    dome_age = age;
    dome_green = green;
}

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
    instMesh.sourceMesh = &src;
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

TEST(shield_colours_are_stored_red_first) {
    static struct meshdef1 mesh;
    static s16 verts[4];
    static u8 corner[4];
    static u32 *out[2] = {(u32 *)corner, NULL};
    static HaMeshState state;

    mesh.vertex_counts[0] = 1;
    mesh.vertex_pointers[0] = (struct vertex *)verts;
    state.mesh = (void *)&mesh;
    state.out = (void **)out;
    state.slot[0].active = 5;
    state.slot[0].r = 139;
    state.slot[0].g = 139;
    state.slot[0].b = 235;
    state.slot[0].dr = -56.0f;
    state.slot[0].dg = 56.0f;
    state.slot[0].db = 20.0f;
    state.slot[0].da = 128.0f;
    transformMeshVerticesForNpc((struct NpcMeshState *)&state);
    checkf(corner[0] == 83 && corner[1] == 195 && corner[2] == 255 && corner[3] == 128, "pale blue, half see-through: %d %d %d %d",
           corner[0], corner[1], corner[2], corner[3]);
}

static ShieldState shield;
static struct MeshInstance shield_inst;
static struct meshdef1 shield_mesh;

static void raise_shield(void) {
    __builtin_memset(&shield, 0, sizeof(shield));
    shield_inst.meshdef0[0].meshdef1_pointer = &shield_mesh;
    shield.mesh = &shield_inst;
    shield.clock = 2.5f;
    shield.ms.slot[0].active = 5;
    shield.ms.slot[1].active = 3;
}

TEST(shield_shows_its_dome_without_the_n64_ripples) {
    raise_shield();
    showDome(&shield);
    check(dome_mesh == &shield_mesh && dome_clock == 2.5f && dome_up == 1.0f, "the dome stands");
    check(dome_hits == 0, "the ring and the sweep are not hits");
}

TEST(shield_passes_each_shot_on_to_the_dome) {
    raise_shield();
    shield.ms.slot[2].active = 1;
    shield.ms.slot[2].dir[1] = -200;
    shield.ms.slot[2].t = 0.25f;
    shield.ms.slot[2].r = 255;
    showDome(&shield);
    check(dome_hits == 1 && dome_way == -200 && dome_age == 0.25f && !dome_green, "a red hit");
    shield.ms.slot[2].r = 0;
    shield.ms.slot[2].g = 255;
    showDome(&shield);
    check(dome_hits == 1 && dome_green, "a green hit");
}

TEST(shield_takes_its_dome_down_in_two_seconds) {
    raise_shield();
    shield.phase = 1;
    showDome(&shield);
    check(dome_up == 1.0f, "still whole when it starts");
    shield.phase = 2;
    shield.timer = 1.0f;
    showDome(&shield);
    check(dome_up == 1.0f, "whole at the start of the fall");
    shield.timer = 0.0f;
    showDome(&shield);
    check(dome_up == 0.5f, "half way");
    shield.timer = -1.1f;
    showDome(&shield);
    check(dome_up <= 0.0f, "gone");
    shield.phase = 3;
    shield.timer = 0.7f;
    showDome(&shield);
    check(dome_up == 0.0f, "stays gone while the N64 dome fades");
}
