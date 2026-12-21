#include <setjmp.h>
#include <stddef.h>

#define instantiateHobObjectByName rs64t_train_instantiate
#define setFrameFromEulerAngles rs64t_train_frame
#define createAndInitObject rs64t_train_create
#include "mission_overlay/npc_train_car.c"

static struct MeshInstance trainMesh;
static struct object_entry trainObject;
static jmp_buf trainJump;
static s32 trainRequested;

struct MeshInstance *rs64t_train_instantiate(char *name) {
    (void)name;
    return &trainMesh;
}

s32 rs64t_train_create(struct ActorObject **out, s32 extra, struct NpcContext *npc,
                       void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *),
                       struct UnkObjectSpawnData *data) {
    (void)out;
    (void)npc;
    (void)init;
    (void)data;
    trainRequested = extra;
    longjmp(trainJump, 1);
}

int rs64t_train_link_index(void) {
    static u32 word = 0x00070123;
    return datLinkIndex((struct DatLink *)&word) == 0x0123;
}

int rs64t_train_car_template(void) {
    static struct dat_file_header dat;
    static u32 items[3];
    static u32 list[3];
    int i;

    for (i = 0; i < 3; i++) {
        list[i] = (u32)(uintptr_t)&items[i];
    }
    dat.type0_count = 3;
    dat.type0_ptrs = (u32)(uintptr_t)list;
    dat.type1_count = 0x55;
    dat.type1_ptrs = 0x66;
    return (void *)trainCarTemplate(&dat, 2) == (void *)&items[2] && (void *)trainCarTemplate(&dat, 0) == (void *)&items[0];
}

int rs64t_train_guided_gun_fits(void) {
    static struct AttachActor actor;
    static struct CraftTemplate tmpl;
    struct NpcContext self;

    __builtin_memset(&actor, 0, sizeof(actor));
    __builtin_memset(&tmpl, 0, sizeof(tmpl));
    __builtin_memset(&self, 0, sizeof(self));
    __builtin_memset(&trainMesh, 0, sizeof(trainMesh));
    trainObject.afloat = 1.0f;
    trainMesh.object_entry = &trainObject;
    tmpl.type = 0x31;
    tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 1.0f;
    self.ctx = (void *)&actor;
    trainRequested = 0;
    if (setjmp(trainJump) == 0) {
        npcTrainCarUpdate(&self, 1, &tmpl);
        return 0;
    }
    return trainRequested >= (s32)(offsetof(struct AttachState, guidedGun) + sizeof(struct ActorGun));
}
