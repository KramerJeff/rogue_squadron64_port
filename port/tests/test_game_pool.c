#include "mission_overlay/object_context_pool.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "rs64_test.h"

static u8 *blocks[8];
static size_t blockSizes[8];
static int blockCount;

void *rs_malloc(u32 size, u16 flags) {
    u8 *p;
    (void)flags;
    p = calloc(1, size);
    blocks[blockCount] = p;
    blockSizes[blockCount] = size;
    blockCount++;
    return p;
}

void rs_free(void *p) {
    (void)p;
}

s32 allocateNpcSlot(struct NpcContext *npc) {
    (void)npc;
    return 7;
}

static struct NpcContext npcs[4];
static void *payloads[4];

static void fill_payload(struct NpcContext *npc, void *payload, struct UnkObjectSpawnData *spawn) {
    (void)spawn;
    payloads[npc - npcs] = payload;
    __builtin_memset(payload, 0x5A, 2 * 0x90);
}

static int inside_a_block(u8 *p, size_t n) {
    int i;
    for (i = 0; i < blockCount; i++) {
        if (p >= blocks[i] && p + n <= blocks[i] + blockSizes[i]) {
            return 1;
        }
    }
    return 0;
}

TEST(pooled_objects_fit_their_block) {
    struct ActorObject *objs[4];
    int i;
    int j;
    for (i = 0; i < 3; i++) {
        npcs[i].slot = (u16)(10 + i);
        check(createAndInitObject(&objs[i], 0x90, &npcs[i], fill_payload, NULL) == 1, "pool object is created");
    }
    check(blockCount == 3, "three two-slot objects take a block each");
    for (i = 0; i < 3; i++) {
        check(inside_a_block((u8 *)payloads[i], 2 * 0x90), "pool payload stays inside its block");
        check(objs[i]->npcSlot == (u16)(10 + i), "pool object keeps its npc slot");
        check(objs[i]->payload == payloads[i], "pool object payload is its data");
        check(npcs[i].object == (u32)(uintptr_t)objs[i], "npc holds its pool object");
        for (j = 0; j < 3; j++) {
            if (i != j) {
                check((u8 *)payloads[i] + 2 * 0x90 <= (u8 *)objs[j] || (u8 *)payloads[i] >= (u8 *)objs[j] + offsetof(struct ActorObject, data) + 2 * 0x90,
                      "pool objects do not overlap");
            }
        }
    }
    {
        struct PoolBlock *b = gObjectPoolOpenBlocks;
        struct PoolBlock *prev = NULL;
        int n = 0;
        while (b != NULL && n < 8) {
            check(inside_a_block((u8 *)b, sizeof(*b)) && b->prev == prev, "pool block links survive its objects");
            prev = b;
            b = b->next;
            n++;
        }
        check(n == 3, "pool keeps every open block on its list");
    }
}

TEST(pooled_object_takes_the_spawn_counters) {
    static s32 destroyed;
    static s32 live;
    void *params[6] = { "name", NULL, NULL, NULL, &destroyed, &live };
    struct ActorObject *obj = NULL;
    npcs[3].slot = 20;
    createAndInitObject(&obj, 0, &npcs[3], NULL, (struct UnkObjectSpawnData *)params);
    check(obj != NULL && obj->destroyedCountPtr == &destroyed && obj->liveCountPtr == &live, "pool object takes the spawn record's counters");
}
