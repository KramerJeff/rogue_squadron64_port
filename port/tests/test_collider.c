#include "PR/ultratypes.h"
#include <stdio.h>
#include <string.h>

#include "hob.h"
#include "main/mesh_objects.h"

u8 D_main_bss_80139C90[0x800];
u16 gMeshInstanceIdFreeTop;
u8 gMeshInstanceIdFreeList[0x80];

f32 *transformObjectColliderCenter(struct MeshInstance *inst, f32 *sphere);
f32 *intersectSegmentWithObjectSphere(struct MeshInstance *inst, f32 *sphere, f32 *start, f32 *dir);

#include "rs64_test.h"

static void setup(struct MeshInstance *inst) {
    memset(inst, 0, sizeof(*inst));
    inst->meshdef0[0].mtx[0][0] = 2.0f;
    inst->meshdef0[0].mtx[1][1] = 2.0f;
    inst->meshdef0[0].mtx[2][2] = 2.0f;
    inst->meshdef0[0].mtx[3][0] = 10.0f;
    inst->meshdef0[0].mtx[3][1] = 20.0f;
    inst->meshdef0[0].mtx[3][2] = 30.0f;
    gMeshInstanceIdFreeList[1] = 3;
    gMeshInstanceIdFreeTop = 1;
}

TEST(collider_centers_and_segments) {
    static struct MeshInstance inst;
    f32 sphere[4] = {1.5f, 1.0f, 2.0f, 3.0f};
    f32 *e;
    f32 start[3] = {12.0f, 24.0f, 30.0f};
    f32 hit[3] = {0.0f, 0.0f, 10.0f};
    f32 shortDir[3] = {0.0f, 0.0f, 2.0f};
    f32 away[3] = {0.0f, 0.0f, -10.0f};

    setup(&inst);
    e = transformObjectColliderCenter(&inst, sphere);
    check(e == (f32 *)(D_main_bss_80139C90 + 2 * 16), "entry for id 3");
    check(inst.id == 3 && gMeshInstanceIdFreeTop == 0, "id taken from the free list");
    check(e[0] == 12.0f && e[1] == 24.0f && e[2] == 36.0f, "center transformed");
    check(e[3] == 6.0f, "radius times x-column length squared");
    inst.meshdef0[0].mtx[3][0] = 99.0f;
    check(transformObjectColliderCenter(&inst, sphere) == e && e[0] == 12.0f, "cached entry reused");

    setup(&inst);
    inst.flags = 0x40 | 0x400;
    inst.meshdef0[0].mtx[0][1] = 3.0f;
    e = transformObjectColliderCenter(&inst, sphere);
    check(e[3] == 1.5f * 4.0f * (9.0f + 4.0f), "flags 0x400 use the y column, 0x40 scales by 4");

    setup(&inst);
    gMeshInstanceIdFreeTop = 0xFFFF;
    e = transformObjectColliderCenter(&inst, sphere);
    check(e != NULL && inst.id == 0 && (e < (f32 *)D_main_bss_80139C90 || e >= (f32 *)(D_main_bss_80139C90 + 0x800)),
          "no free id uses scratch");

    setup(&inst);
    check(intersectSegmentWithObjectSphere(&inst, sphere, start, hit) == (f32 *)(D_main_bss_80139C90 + 2 * 16), "segment hits");
    check(intersectSegmentWithObjectSphere(&inst, sphere, start, shortDir) == NULL, "segment too short misses");
    check(intersectSegmentWithObjectSphere(&inst, sphere, start, away) == NULL, "segment pointing away misses");
}
