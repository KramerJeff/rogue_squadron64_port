#include "main/dat_npc_setup.c"

static u32 lastSpawnFlags;

u16 spawnNpcOfType(npc_update handler, void *arg, u32 flags, u8 priority) {
    lastSpawnFlags = flags;
    return 0xFFFF;
}

u32 rs64t_building_spawn_flags(u8 *item) {
    setupNpcUpdateFunctions(item);
    return lastSpawnFlags;
}

u8 gObjectiveBooleans[0x80];
s32 gObjectiveCounts[0x80];

u8 rs64t_trigger_sets_boolean(u8 *item, u8 which, s32 idx) {
    applyDatObjectiveTriggerEffect(item, which);
    return gObjectiveBooleans[idx - 1];
}

static void *lastSubtypeArg;

u16 spawnNpcWithSubtype(npc_update handler, void *arg, u32 flags, u8 priority) {
    lastSubtypeArg = arg;
    return 0x21;
}

u16 rs64t_structure_spawn(void **params, void **spawnedArg) {
    u16 slot = spawnDatStructureNpcByType(params);
    *spawnedArg = lastSubtypeArg;
    return slot;
}
