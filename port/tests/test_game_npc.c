#include "mission_overlay/npc_static_structure.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "rs64_test.h"

RS64_ZERO_STUB(buildMat34FromFrameScaled3);
RS64_ZERO_STUB(createMeshGlows);
RS64_ZERO_STUB(linkNpcIntoChain);
RS64_ZERO_STUB(setFrameFromEulerAngles);
RS64_ZERO_STUB(slotDispatcherIter);

static struct object_entry testEntry;
static struct MeshInstance testMesh;

static char *lastHobName;

struct MeshInstance *instantiateHobObjectByName(char *name) {
    lastHobName = name;
    return &testMesh;
}

u16 gNpcCategoryHeads[0x20];

TEST(static_structure_cull_radius_uses_the_object_size) {
    static u8 item[0xC0] __attribute__((aligned(8)));
    struct NpcContext self;
    StaticStructureNpc npc;
    f32 one = 1.0f;
    f32 three = 3.0f;

    memset(&self, 0, sizeof(self));
    memset(&npc, 0, sizeof(npc));
    memset(&testEntry, 0, sizeof(testEntry));
    memset(&testMesh, 0, sizeof(testMesh));
    testEntry.afloat_list[2] = 2.5f;
    testMesh.object_entry = &testEntry;
    self.ctx = &npc;
    *(u16 *)item = 0x4B;
    memcpy(item + 0x28, &one, 4);
    memcpy(item + 0x2C, &three, 4);
    memcpy(item + 0x30, &one, 4);
    *(u32 *)(item + 0x5C) = 0x10001234;
    *(u32 *)(item + 0x60) = 0x55;
    npcStaticStructureUpdate(&self, 1, item);
    check(lastHobName == (char *)(uintptr_t)0x10001234, "the mesh name is the 32-bit arena address at 0x5C");
    check(npc.cullRadius == 7.5f, "cull radius is the object radius times the largest scale");
}

u32 rs64t_building_spawn_flags(u8 *item);

TEST(building_detail_level_sets_the_spawn_flags) {
    static u8 item[0xC0] __attribute__((aligned(8)));
    memset(item, 0, sizeof(item));
    *(u16 *)item = 0x14;
    *(s32 *)(item + 0x88) = 1;
    check(rs64t_building_spawn_flags(item) == ((2 << 6) | 1), "a level 1 building spawns with flags 0x81");
}

u8 rs64t_trigger_sets_boolean(u8 *item, u8 which, s32 idx);

TEST(trigger_sphere_sets_the_objective_boolean) {
    static u8 item[0xE0] __attribute__((aligned(8)));
    memset(item, 0, sizeof(item));
    *(u16 *)item = 0x18;
    *(s32 *)(item + 0x38 + 8) = 5;
    *(u32 *)(item + 0x38 + 0xC) = 1;
    check(rs64t_trigger_sets_boolean(item, 1, 5) == 1, "entering a 0x18 sphere sets its boolean to the word at 0x44");
    *(u16 *)item = 0x19;
    *(s32 *)(item + 0x58 + 8) = 6;
    *(u32 *)(item + 0x58 + 0xC) = 3;
    check(rs64t_trigger_sets_boolean(item, 0, 6) == 3, "leaving a 0x19 sphere sets its boolean to the word at 0x64");
}

u16 rs64t_structure_spawn(void **params, void **spawnedArg);

TEST(structure_spawn_reads_its_target_by_name) {
    static u16 target[4] = { 0x3B, 0, 0, 0 };
    void *params[6] = { "name", NULL, NULL, target, NULL, NULL };
    void *arg = NULL;
    u16 slot = rs64t_structure_spawn(params, &arg);
    check(slot == 0x21 && arg == (void *)params, "structure spawn picks the handler from its target's type");
    check(target[3] == 0x21, "structure spawn writes the slot into its target");
}

RS64_ZERO_STUB(resetMeshFrameStamp);

void *rs_malloc(u32 size, u16 flags) {
    (void)flags;
    return calloc(1, size);
}

void zmemcpy(void *to, void *from, u32 size) {
    memcpy(to, from, size);
}

void rs64t_shadow_face(int texture, int whole, int k, u16 vertex[4], u32 st[4], u8 *alpha);

static void shadow_faces(int texture, int whole, u32 middle, u32 right, const char *name) {
    static const u16 want[4][4] = { { 0, 3, 4, 1 }, { 1, 4, 5, 2 }, { 3, 6, 7, 4 }, { 4, 7, 8, 5 } };
    u16 vertex[4];
    u32 st[4];
    u8 alpha;
    int k;
    int i;

    for (k = 0; k < 4; k++) {
        rs64t_shadow_face(texture, whole, k, vertex, st, &alpha);
        for (i = 0; i < 4; i++) {
            u32 column = want[k][i] % 3;
            u32 word = (column == 0 ? 0 : column == 1 ? middle : right) << 16 | (u32)(want[k][i] / 3) * 0x800;
            checkf(vertex[i] == want[k][i], "%s shadow, face %d corner %d: vertex %u, want %u", name, k, i, vertex[i], want[k][i]);
            checkf(st[i] == word, "%s shadow, face %d corner %d: texture word %08x, want %08x", name, k, i,
                   (unsigned)st[i], (unsigned)word);
        }
        checkf(alpha == 0x7F, "%s shadow, face %d: alpha %d, want 127", name, k, alpha);
    }
}

TEST(craft_shadows_face_up_and_run_across_the_craft) {
    shadow_faces(2, 0, 0x1000, 0, "mirrored");
    shadow_faces(5, 1, 0x800, 0x1000, "Falcon");
    shadow_faces(12, 1, 0x800, 0x1000, "whole");
}

u16 rs64t_spawned_shadow(int fading, f32 pos[3], f32 size[2]);

TEST(spawned_shadows_keep_their_size_place_and_picture) {
    int fading;

    for (fading = 0; fading < 2; fading++) {
        const char *name = fading ? "fading" : "static";
        f32 pos[3];
        f32 size[2];
        u16 tex = rs64t_spawned_shadow(fading, pos, size);

        checkf(size[0] == 0.25f && size[1] == 0.5f, "%s shadow: size %g x %g, want 0.25 x 0.5", name, size[0], size[1]);
        checkf(pos[0] == 3.0f && pos[2] == 5.0f, "%s shadow: at %g, %g, want 3, 5", name, pos[0], pos[2]);
        checkf(tex == 0x10 + 12, "%s shadow: picture %x, want 1c", name, tex);
    }
}

void rs_memset(void *p, u8 v, u32 n) {
    memset(p, v, n);
}

u8 *rs64t_loaded_subtypes(void);
u8 *rs64t_load_item_of_subtype(u16 subtype);

TEST(items_without_a_subtype_leave_memory_alone) {
    u8 *past = rs64t_loaded_subtypes() + 0xFFFF;

    mmap((void *)((uintptr_t)past & ~(uintptr_t)0xFFF), 0x1000, PROT_READ | PROT_WRITE,
         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    *past = 0;
    rs64t_load_item_of_subtype(0xFFFF);
    check(*past == 0, "an item of subtype 0xFFFF writes nothing past the loaded table");
}
