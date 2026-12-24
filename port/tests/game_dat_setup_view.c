#include "main/dat_npc_setup.c"

static u32 lastSpawnFlags;

struct LevelDat gLevelDat;
struct GameSettings gGameSettings;
enum Level gCurrentLevel;
struct NpcContext *rs64t_spawn_into;

u16 spawnNpcOfType(npc_update handler, void *arg, u32 flags, u8 priority) {
    lastSpawnFlags = flags;
    if (rs64t_spawn_into != NULL) {
        handler(rs64t_spawn_into, 1, arg);
    }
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

u8 *rs64t_load_item_of_subtype(u16 subtype) {
    static struct LdDatItem item;
    static u32 items[1];
    static struct LdDatList list;
    __builtin_memset(&item, 0, sizeof(item));
    item.header.subtype = subtype;
    items[0] = RS64_U32(&item);
    list.count = 1;
    list.items = RS64_U32(items);
    gLevelDat.file = (void *)&list;
    load_dat_file_assets();
    return gDatSubtypeAssetsLoaded;
}

u8 *rs64t_loaded_subtypes(void) {
    return gDatSubtypeAssetsLoaded;
}
