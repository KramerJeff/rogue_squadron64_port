#include "cinematic_overlay/cutscene_player.c"

#include "rs64_test.h"

RS64_ZERO_STUB(randomDirectionInCone);
RS64_ZERO_STUB(scaleVec3ByRandomRange);
RS64_ZERO_STUB(spawnDebris1Npc);
RS64_ZERO_STUB(spawnOrientedNpc);

static u8 frame[0x40];
static u8 object[0x40];
static int hits;
static char *sent;
static char *read_back;

void rs_memset(void *p, u8 value, u32 size) {
    __builtin_memset(p, value, size);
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
        model->name = "b_pwrtran_hi";
        npc.mesh = (u32)(uintptr_t)model;
        npc.frame = (UNIDENTIFIED_TYPE *)frame;
        npc.ctx = (UNIDENTIFIED_TYPE *)object;
    }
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
