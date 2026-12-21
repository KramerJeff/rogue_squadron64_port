#include "PR/ultratypes.h"
#include "main/npc_slots.h"

u16 gNpcCategoryHeads[0x20];
struct NpcContext rs64t_owner;
void *rs64t_found_node;
char *rs64t_found_name;
void *rs64t_spawn_arg;
npc_update rs64t_spawn_handler;
u8 rs64t_spawn_priority;
u8 rs64t_spawn_copy[0x40];

struct NpcContext *getNpcContextByIndex(u16 idx) {
    (void)idx;
    return &rs64t_owner;
}

void *findMeshInstanceNodeByName(void *owner, char *name, s32 *out) {
    (void)owner;
    (void)out;
    rs64t_found_name = name;
    return rs64t_found_node;
}

u16 createNpcReference(u16 a, u16 b) {
    (void)a;
    return (u16)(b + 0x100);
}

u16 linkNpcIntoChain(u16 head, struct NpcContext *npc) {
    (void)head;
    (void)npc;
    return 1;
}

u16 spawnNpcOfType(npc_update handler, void *arg, u32 type, u8 priority) {
    (void)type;
    rs64t_spawn_handler = handler;
    rs64t_spawn_arg = arg;
    __builtin_memcpy(rs64t_spawn_copy, arg, sizeof(rs64t_spawn_copy));
    rs64t_spawn_priority = priority;
    return 9;
}
