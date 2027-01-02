#include "cinematic_overlay/cutscene_player.c"

#include "rs64_test.h"

RS64_ZERO_STUB(randomDirectionInCone);
RS64_ZERO_STUB(scaleVec3ByRandomRange);
RS64_ZERO_STUB(spawnDebris1Npc);
RS64_ZERO_STUB(spawnOrientedNpc);

static u8 frame[0x40];
static struct {
    f32 frame[12];
    struct MeshInstance *mesh;
    void *params;
} object;
static const char *model_name = "b_pwrtran_hi";
static int hits;
static char *sent;
static char *read_back;

void rs_memset(void *p, u8 value, u32 size) {
    __builtin_memset(p, value, size);
}

void zmemcpy(void *to, void *from, u32 size) {
    __builtin_memcpy(to, from, size);
}

char *rs_strcpy(char *to, char *from) {
    return __builtin_strcpy(to, from);
}

s32 rs_strcmp(char *a, char *b) {
    return __builtin_strcmp(a, b);
}

u16 findActiveNpcInSlotChain(u16 chain UNUSED, struct findActiveNpcInSlotChain_arg1 *it UNUSED) {
    return 1;
}

u16 revalidateNpcSlotIterator(struct findActiveNpcInSlotChain_arg1 *it UNUSED) {
    return 0xFFFF;
}

struct NpcContext *getNpcContextByIndex(u16 idx UNUSED) {
    static struct NpcContext npc;
    static struct CutsceneDebrisModel *model;

    if (model == NULL) {
        model = rs64_low_alloc(sizeof(*model));
        npc.mesh = (u32)(uintptr_t)model;
        npc.frame = (UNIDENTIFIED_TYPE *)frame;
        npc.ctx = (UNIDENTIFIED_TYPE *)&object;
    }
    model->name = (char *)model_name;
    return &npc;
}

s32 slotDispatcherIter(u16 idx UNUSED, s32 message, UNIDENTIFIED_TYPE *data) {
    struct CutsceneDebrisMsg *msg = (struct CutsceneDebrisMsg *)data;

    if (message == 5) {
        hits++;
        sent = msg->name;
        read_back = (char *)(uintptr_t)*(u32 *)((u8 *)msg->posp + 0x24);
    }
    return 1;
}

TEST(the_generator_is_hit_on_a_coil_it_can_read) {
    struct CutsceneEvent event;

    __builtin_memset(&event, 0, sizeof(event));
    event.param0 = 3;
    spawnCutsceneDebrisField(&event);
    check(hits == 1, "the power generator is hit once");
    if (check(sent != NULL && read_back == sent, "the coil's name survives the generator's 32-bit read")) {
        check(__builtin_strcmp(read_back, "cb_trns8") == 0, "the hit names coil 8");
    }
}

TEST(the_factory_burns_as_big_as_it_is) {
    static struct object_entry entry;
    static struct MeshInstance mesh;
    static f32 params[16];
    struct CutsceneEvent event;
    struct CutsceneEffectSlot *slot = &gCutsceneEffectSlots[0];

    __builtin_memset(&event, 0, sizeof(event));
    __builtin_memset(gCutsceneEffectSlots, 0, sizeof(struct CutsceneEffectSlot));
    entry.afloat_list[3] = 64.0f;
    mesh.object_entry = &entry;
    params[10] = 3.0f;
    object.frame[0] = 10.0f;
    object.frame[1] = 20.0f;
    object.frame[2] = 30.0f;
    object.mesh = &mesh;
    object.params = params;
    model_name = "b_fac_hi";
    spawnCutsceneDebrisField(&event);
    check(slot->type == 1, "the factory gets an explosion effect");
    checkf(slot->size == 2.0f, "its explosions have size %f, want 2", slot->size);
    checkf(slot->pos[0] == 10.0f && slot->pos[1] == 17.0f && slot->pos[2] == 30.0f, "they are at %f %f %f", slot->pos[0],
           slot->pos[1], slot->pos[2]);
}
