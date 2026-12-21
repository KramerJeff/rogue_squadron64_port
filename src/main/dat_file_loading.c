// Level dat file (level.dat) loading and the dat-item spawn grid. loadDatFile turns the file's offsets into pointers,
// sizes a 4-unit grid (gLevelDat) over the items, puts each proximity-spawned type-0 item in its cell list and keeps
// the condition-spawned ones in gConditionalSpawnItems. Each frame lookupActivePlayerCraftGridCell /
// updateActiveGridCellState spawn the items near the active reference point (craft 0, a camera item or the cutscene
// camera). Also: the dat item name hash lookup (getDatItemByName), the range test used by every NPC handler
// (isNpcWithinActiveReferenceRange) and npcStaticPropUpdate, the NPC handler for generic placed props.
#include "common.h"
#include "PR/ultratypes.h"
#include "common_types.h"

struct DatType0Item;
struct LevelDat;
extern struct DatType0Item **gConditionalSpawnItems;
extern s32 gConditionalSpawnCount;
extern struct LevelDat gLevelDat;
extern Vec3f gCameraItemReferencePos;

#include "main/dat_file_loading.h"
#include "main/craft_npc_spawning.h"
#include "main/terrain_grid_raster.h"
#include "common_variables.h"
#include "game_settings.h"
#include "levels.h"
#include "hmp.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/grid_cell_cache.h"
#include "main/mesh_objects.h"
#include "main/lookup_tables_asset_load.h"
#include "main/dat_npc_setup.h"
#include "cinematic_overlay/cutscene_player.h"
#include "main/npc_slots.h"
#include "main/debris_npcs.h"
#include "npc_common.h"
#include "PR/os.h"
#include "rs64_native.h"

struct DatType0Item **gConditionalSpawnItems;
s32 gConditionalSpawnCount;
struct LevelDat gLevelDat;
Vec3f gCameraItemReferencePos;

/* Type 0 dat item (spawn and placement records): the fields this file touches. */
struct DatType0Item {
    struct dat_item_header header; /* 0x00 */
    Vec3f pos;                     /* 0x10 */
    Vec3f rot;                     /* 0x1C */
    Vec3f scale;                   /* 0x28 */
    u16 unk34;                     /* 0x34 */
    u8 pad36[0x16];
    u32 flags;                     /* 0x4C: 2 = no mesh name offset, 4 = not placed in the grid */
    u8 pad50[4];
    s32 unk54;                     /* 0x54 */
    u8 pad58[4];
    u32 meshName;                  /* 0x5C */
};

/* Any dat item seen as header and position (all a type 2 item has that the loader reads). */
struct DatPosItem {
    struct dat_item_header header; /* 0x00 */
    Vec3f pos;                     /* 0x10 */
};

/* Type 3 dat item (spline). */
struct DatType3Item {
    struct dat_item_header header; /* 0x00 */
    u8 pad10[0x10];
    u32 unk20;                     /* 0x20 */
    u8 pad24[4];
    u32 unk28;                     /* 0x28: count for 0x2C */
    u32 unk2C;                     /* 0x2C */
};

/* Type 6 dat item (boxes: LOD regions, music). */
struct DatType6Item {
    struct dat_item_header header; /* 0x00 */
    Vec3f pos;                     /* 0x10 */
    u8 pad1C[0xC];
    f32 sizeX;                     /* 0x28 */
    f32 sizeY;                     /* 0x2C */
    f32 sizeZ;                     /* 0x30 */
    u32 flags;                     /* 0x34: 0x80 = has an NPC handler */
};

/* Type 7 dat item (event triggers). */
struct DatType7Item {
    struct dat_item_header header; /* 0x00 */
    Vec3f pos;                     /* 0x10 */
    u8 pad1C[4];
    u32 flags;                     /* 0x20: 4 = not placed in the grid */
};

extern u16 gDoublyLinkedNodePool12FreeHead;
extern struct hmp_related_linked_list *gDoublyLinkedNodePool12;

void insertDatItemIntoGrid(void *item, f32 *pos) {
    s32 x;
    s32 z;
    s32 cell;
    u16 head;
    struct hmp_related_linked_list *node;

    x = (s32)((pos[0] - gLevelDat.originX) * 0.25f);
    if (x < 0) {
        x = 0;
    } else if (x >= gLevelDat.width) {
        x = gLevelDat.width - 1;
    }
    z = (s32)((pos[2] - gLevelDat.originZ) * 0.25f);
    if (z < 0) {
        z = 0;
    } else if (z >= gLevelDat.depth) {
        z = gLevelDat.depth - 1;
    }
    cell = x + z * gLevelDat.width;
    head = gDoublyLinkedNodePool12FreeHead;
    if (head != 0xFFFF) {
        node = &gDoublyLinkedNodePool12[head];
        gDoublyLinkedNodePool12FreeHead = node->next;
        if (gDoublyLinkedNodePool12FreeHead != 0xFFFF) {
            gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = 0xFFFF;
        }
        node->next = gLevelDat.cellHeads[cell];
        if (node->next != 0xFFFF) {
            gDoublyLinkedNodePool12[node->next].prev = head;
        }
        node->prev = 0xFFFF;
        node->cellIndex = cell;
        node->kind = 3;
        node->payload = (u32)item;
        gLevelDat.cellHeads[cell] = head;
    }
}

extern Vec3f gWorldLightColor;
extern u8 gMenuOverlayActive;
extern u8 gCutsceneIsExtro;
extern s32 gMissionDifficulty;

int sprintf(char *, const char *, ...);
void parseDatEventTriggers(u32 *, s32);                          /* mission_overlay/dat_event_triggers */
struct MeshInstance *instantiateHobObjectByName(char *name);    /* main/mesh_objects */

struct dat_file_header *loadDatFile(char *levelDir) {
    char path[40];
    Vec3f minPos;
    Vec3f maxPos;
    struct dat_file_header *dat;
    s32 i;
    f32 v;

    sprintf(path, "%s/dat", levelDir);
    dat = load_asset(path);
    if (rs64_dat_swap((u8 *)dat, get_asset_size_extra(gDataManifestSlot, path)) != 0) {
        rs64_exit(1);
        return NULL;
    }
    minPos[0] = gLevelTerrain.extentX[0];
    minPos[2] = gLevelTerrain.extentZ[0];
    maxPos[0] = gLevelTerrain.extentX[1];
    maxPos[2] = gLevelTerrain.extentZ[1];
    minPos[1] = maxPos[1] = 0.0f;

    i = 0;
    if (dat->type0_count != 0) {
        u32 *list = (u32 *)((u8 *)dat + dat->type0_ptrs);

        dat->type0_ptrs = RS64_U32(list);
        /* Count tested again after the store, as in the target; a for loop here compiles to sltu against i. */
        if (dat->type0_count != 0) {
            do {
                struct DatType0Item *item;

                item = (struct DatType0Item *)((u8 *)list + list[i]);
                list[i] = RS64_U32(item);
                if (item->header.item_name != 0) {
                    item->header.item_name = RS64_U32((char *)item + item->header.item_name);
                    item->unk34 = 0xFFFF;
                    item->header.npcSlot = 0xFFFF;
                    item->unk54 = 0x80000000;
                }
                if (!(item->flags & 2)) {
                    if (item->meshName != 0) {
                        item->meshName = RS64_U32((char *)item + item->meshName);
                    }
                }
                if (gCinematicActive != 0) {
                    switch (item->header.subtype) {
                        case 0x00:
                        case 0x0D:
                        case 0x14:
                        case 0x21:
                        case 0x28:
                        case 0x2A:
                        case 0x2B:
                        case 0x2E:
                        case 0x33:
                        case 0x41:
                        case 0x42:
                        case 0x44:
                        case 0x4A:
                        case 0x4B:
                            break;
                        case 0x32:
                            if (gCutsceneIsExtro != 0) {
                                item->header.subtype = 0xFFFF;
                            }
                            break;
                        default:
                            item->header.subtype = 0xFFFF;
                            break;
                    }
                } else if (gCurrentLevel == LEVEL_CORELLIA && gGameSettings.expansionPakPresent == 0 &&
                           item->header.subtype == DAT_TYPE_0_TIE_FIGHTER) {
                    item->header.subtype = DAT_TYPE_0_TIE_BOMBER;
                }
                v = item->pos[0];
                if (v < minPos[0]) {
                    minPos[0] = v;
                } else if (maxPos[0] < v) {
                    maxPos[0] = v;
                }
                v = item->pos[1];
                if (v < minPos[1]) {
                    minPos[1] = v;
                } else if (maxPos[1] < v) {
                    maxPos[1] = v;
                }
                v = item->pos[2];
                if (v < minPos[2]) {
                    minPos[2] = v;
                } else if (maxPos[2] < v) {
                    maxPos[2] = v;
                }
                i++;
            } while ((u32)i < dat->type0_count);
        }
    } else {
        dat->type0_ptrs = 0;
    }

    i = 0;
    if (dat->type2_count != 0) {
        u32 *list = (u32 *)((u8 *)dat + dat->type2_ptrs);

        dat->type2_ptrs = RS64_U32(list);
        if (dat->type2_count != 0) {
            do {
                struct DatPosItem *item;

                item = (struct DatPosItem *)((u8 *)list + list[i]);
                list[i] = RS64_U32(item);
                if (item->header.item_name != 0) {
                    item->header.item_name = RS64_U32((char *)item + item->header.item_name);
                }
                v = item->pos[0];
                if (v < minPos[0]) {
                    minPos[0] = v;
                } else if (maxPos[0] < v) {
                    maxPos[0] = v;
                }
                v = item->pos[1];
                if (v < minPos[1]) {
                    minPos[1] = v;
                } else if (maxPos[1] < v) {
                    maxPos[1] = v;
                }
                v = item->pos[2];
                if (v < minPos[2]) {
                    minPos[2] = v;
                } else if (maxPos[2] < v) {
                    maxPos[2] = v;
                }
                i++;
            } while ((u32)i < dat->type2_count);
        }
    } else {
        dat->type2_ptrs = 0;
    }

    i = 0;
    if (dat->type3_count != 0) {
        u32 *list = (u32 *)((u8 *)dat + dat->type3_ptrs);

        dat->type3_ptrs = RS64_U32(list);
        if (dat->type3_count != 0) {
            do {
                struct DatType3Item *item;

                item = (struct DatType3Item *)((u8 *)list + list[i]);
                list[i] = RS64_U32(item);
                if (item->header.item_name != 0) {
                    item->header.item_name = RS64_U32((char *)item + item->header.item_name);
                }
                if (item->unk20 != 0) {
                    item->unk20 = RS64_U32((u8 *)item + item->unk20);
                }
                if (item->unk28 != 0) {
                    item->unk2C = RS64_U32((u8 *)item + item->unk2C);
                }
                i++;
            } while ((u32)i < dat->type3_count);
        }
    } else {
        dat->type3_ptrs = 0;
    }

    i = 0;
    if (dat->type6_count != 0) {
        u32 *list = (u32 *)((u8 *)dat + dat->type6_ptrs);

        dat->type6_ptrs = RS64_U32(list);
        if (dat->type6_count != 0) {
            do {
                struct DatType6Item *item;

                item = (struct DatType6Item *)((u8 *)list + list[i]);
                list[i] = RS64_U32(item);
                if (item->header.item_name != 0) {
                    item->header.item_name = RS64_U32((char *)item + item->header.item_name);
                    item->header.npcSlot = 0xFFFF;
                }
                switch (item->header.subtype) {
                    case DAT_TYPE_6_HIGH_LOD_BOX:
                        markHighLodCellsInGrid(item->pos[0], item->pos[0] + item->sizeX, item->pos[2],
                                               item->pos[2] + item->sizeZ);
                        break;
                    case DAT_TYPE_6_LOW_LOD_BOX:
                        markLowLodCellsInGrid(item->pos[0], item->pos[0] + item->sizeX, item->pos[2],
                                              item->pos[2] + item->sizeZ);
                        break;
                }
                i++;
            } while ((u32)i < dat->type6_count);
        }
    } else {
        dat->type6_ptrs = 0;
    }

    i = 0;
    if (dat->type7_count != 0) {
        u32 *list = (u32 *)((u8 *)dat + dat->type7_ptrs);

        dat->type7_ptrs = RS64_U32(list);
        if (dat->type7_count != 0) {
            do {
                struct DatType7Item *item;

                item = (struct DatType7Item *)((u8 *)list + list[i]);
                list[i] = RS64_U32(item);
                if (item->header.item_name != 0) {
                    item->header.item_name = RS64_U32((char *)item + item->header.item_name);
                    item->header.npcSlot = 0xFFFF;
                }
                i++;
            } while ((u32)i < dat->type7_count);
        }
    } else {
        dat->type7_ptrs = 0;
    }

    if (dat->buckets != 0) {
        u32 *table = (u32 *)((u8 *)dat + dat->buckets);
        dat->buckets = RS64_U32(table);
        for (i = 0; i < 0x100; i++) {
            struct data_hashmap_bucket *b;

            if (table[i] != 0) {
                b = (struct data_hashmap_bucket *)((u8 *)table + table[i]);
                table[i] = RS64_U32(b);
                for (; b->dat_entry != 0xFFFFFFFF; b++) {
                    u32 list;
                    switch (b->dat_entry) {
                        case 0:
                            list = dat->type0_ptrs;
                            break;
                        case 2:
                            list = dat->type2_ptrs;
                            break;
                        case 3:
                            list = dat->type3_ptrs;
                            break;
                        case 6:
                            list = dat->type6_ptrs;
                            break;
                        case 7:
                            list = dat->type7_ptrs;
                            break;
                        default:
                            list = 0;
                            break;
                    }
                    if (list != 0) {
                        b->dat_entry = ((u32 *)RS64_P32(list))[b->entry_name];
                        b->entry_name = ((struct dat_item_header *)RS64_P32(b->dat_entry))->item_name;
                    } else {
                        b->dat_entry = 0;
                        b->entry_name = 0;
                    }
                }
            }
        }
    }

    if (gMenuOverlayActive == 1) {
        return dat;
    }
    gLevelDat.file = dat;

    if (minPos[0] < 0.0f) {
        v = minPos[0] - 4.0f - floatModulo(minPos[0], 4.0f);
    } else {
        v = minPos[0] - floatModulo(minPos[0], 4.0f);
    }
    minPos[0] = v;
    if (minPos[2] < 0.0f) {
        v = minPos[2] - 4.0f - floatModulo(minPos[2], 4.0f);
    } else {
        v = minPos[2] - floatModulo(minPos[2], 4.0f);
    }
    minPos[2] = v;
    if (maxPos[0] < 0.0f) {
        v = maxPos[0] - floatModulo(maxPos[0], 4.0f);
    } else {
        v = maxPos[0] + 4.0f - floatModulo(maxPos[0], 4.0f);
    }
    maxPos[0] = v;
    if (maxPos[2] < 0.0f) {
        v = maxPos[2] - floatModulo(maxPos[2], 4.0f);
    } else {
        v = maxPos[2] + 4.0f - floatModulo(maxPos[2], 4.0f);
    }
    maxPos[2] = v;

    gLevelDat.width = (s32)((maxPos[0] - minPos[0]) * 0.25f);
    if (gLevelDat.width <= 0) {
        gLevelDat.width = 1;
    }
    gLevelDat.depth = (s32)((maxPos[2] - minPos[2]) * 0.25f);
    if (gLevelDat.depth <= 0) {
        gLevelDat.depth = 1;
    }
    gLevelDat.originX = minPos[0];
    gLevelDat.originZ = minPos[2];
    gLevelDat.maxX = maxPos[0];
    gLevelDat.maxZ = maxPos[2];

    if (gCinematicActive == 0) {
        parseDatEventTriggers((u32 *)RS64_P32(dat->type7_ptrs), dat->type7_count);
    }
    load_dat_file_assets();

    if (gCinematicActive != 0) {
        for (i = 0; (u32)i < gLevelDat.file->type0_count; i++) {
            struct DatType0Item *item = (struct DatType0Item *)RS64_DAT_ITEM(gLevelDat.file->type0_ptrs, i);
            u16 subtype = item->header.subtype;

            if (subtype != 0xFFFF && subtype != DAT_TYPE_0_GENERIC_BUILDING && subtype != DAT_TYPE_0_SHIELD &&
                subtype != DAT_TYPE_0_POWER_GENERATOR) {
                if (item->meshName == 0) {
                    item->meshName = RS64_U32(rs64_arena_string(getAssetNameForNpcType(subtype)));
                }
                item->header.subtype = 0;
            }
        }
    }

    gLevelDat.cellHeads = rs_malloc(gLevelDat.width * gLevelDat.depth * 2, 0);
    for (i = 0; i < gLevelDat.width * gLevelDat.depth; i++) {
        gLevelDat.cellHeads[i] = 0xFFFF;
    }

    gConditionalSpawnCount = 0;
    for (i = 0; (u32)i < dat->type0_count; i++) {
        struct DatType0Item *item = (struct DatType0Item *)RS64_DAT_ITEM(dat->type0_ptrs, i);
        s32 spawnMode;

        if (!(item->flags & 4)) {
            if (gCinematicActive == 0) {
                spawnMode = getDatItemSpawnMode((u8 *)item, gMissionDifficulty);
            } else {
                spawnMode = 1;
            }
            if (spawnMode == 1) {
                item = (struct DatType0Item *)RS64_DAT_ITEM(dat->type0_ptrs, i);
                insertDatItemIntoGrid(item, item->pos);
            } else if (spawnMode == 2) {
                gConditionalSpawnCount++;
            }
        }
    }

    if (gConditionalSpawnCount != 0) {
        s32 n;

        gConditionalSpawnItems = rs_malloc(gConditionalSpawnCount * sizeof(*gConditionalSpawnItems), 0);
        n = 0;
        for (i = 0; (u32)i < dat->type0_count; i++) {
            struct DatType0Item *item = (struct DatType0Item *)RS64_DAT_ITEM(dat->type0_ptrs, i);

            if (!(item->flags & 4) && getDatItemSpawnMode((u8 *)item, gMissionDifficulty) == 2) {
                gConditionalSpawnItems[n++] = (struct DatType0Item *)RS64_DAT_ITEM(dat->type0_ptrs, i);
            }
        }
    } else {
        gConditionalSpawnItems = NULL;
    }

    if (gCinematicActive == 0) {
        for (i = 0; (u32)i < dat->type7_count; i++) {
            struct DatType7Item *item = (struct DatType7Item *)RS64_DAT_ITEM(dat->type7_ptrs, i);

            if (!(item->flags & 4)) {
                insertDatItemIntoGrid(item, item->pos);
            }
        }
        for (i = 0; (u32)i < dat->type6_count; i++) {
            struct DatType6Item *item = (struct DatType6Item *)RS64_DAT_ITEM(dat->type6_ptrs, i);

            if (item->flags & 0x80) {
                setupNpcUpdateFunctions((u8 *)item);
            }
        }
    }

    sprintf(path, "%s/opkg", levelDir);
    load_hmt_and_hob(path, gWorldLightColor, 1, 0);
    if (gGameSettings.expansionPakPresent != 0) {
        sprintf(path, "%s/opkg2", levelDir);
        load_hmt_and_hob(path, gWorldLightColor, 1, 0);
    }
    if (gCurrentLevel == LEVEL_TALORAAN) {
        struct MeshInstance *mesh = instantiateHobObjectByName("b_tsp_hi");

        if (mesh != NULL) {
            mesh->object_entry->afloat_list[2] *= 1.5f;
            releaseMeshInstance(mesh);
        }
    }
    return NULL;
}

void updateActiveGridCellState(Vec3f pos) {
    s32 x0;
    s32 x1;
    s32 z;
    s32 z1;
    s32 x;
    s32 cell;
    s32 i;
    f32 fx;
    f32 fz;
    f32 quarter = 0.25f;
    f32 ten = 10.0f;
    u16 node;
    u16 next;
    u16 prev;
    s32 subtype;
    u8 hit;
    struct DatPosItem *item;

    fx = (pos[0] - gLevelDat.originX) * quarter;
    x0 = fx - ten;
    fz = (pos[2] - gLevelDat.originZ) * quarter;
    if (x0 < 0) {
        x0 = 0;
    } else if (x0 >= gLevelDat.width) {
        x0 = gLevelDat.width - 1;
    }
    z = fz - ten;
    if (z < 0) {
        z = 0;
    } else if (z >= gLevelDat.depth) {
        z = gLevelDat.depth - 1;
    }
    x1 = fx + ten;
    if (x1 < 0) {
        x1 = 0;
    } else if (x1 >= gLevelDat.width) {
        x1 = gLevelDat.width - 1;
    }
    z1 = fz + ten;
    if (z1 < 0) {
        z1 = 0;
    } else if (z1 >= gLevelDat.depth) {
        z1 = gLevelDat.depth - 1;
    }
    for (; z < z1; z++) {
        x = x0;
        cell = x + z * gLevelDat.width;
        for (; x < x1; x++, cell++) {
            node = gLevelDat.cellHeads[(u16)cell];
            while (node != 0xFFFF) {
                item = (struct DatPosItem *)gDoublyLinkedNodePool12[node].payload;
                subtype = item->header.subtype;
                if (gCinematicActive == 0) {
                    hit = 0;
                    if (gDoublyLinkedNodePool12[node].kind == 3) {
                        if (isPointXzWithinRangeOfRef(pos, item->pos)) {
                            hit = isDatItemConditionMet((u8 *)gDoublyLinkedNodePool12[node].payload) != 0;
                        }
                    }
                } else {
                    hit = 0;
                    if (gDoublyLinkedNodePool12[node].kind == 3) {
                        hit = isPointXzWithinRangeOfRef(pos, item->pos) != 0;
                    }
                }
                if (hit) {
                    next = gDoublyLinkedNodePool12[node].next;
                    prev = gDoublyLinkedNodePool12[node].prev;
                    if (next != 0xFFFF) {
                        gDoublyLinkedNodePool12[next].prev = prev;
                    }
                    if (prev != 0xFFFF) {
                        gDoublyLinkedNodePool12[prev].next = next;
                    } else {
                        gLevelDat.cellHeads[(u16)cell] = next;
                    }
                    if (subtype != 0xFFFF) {
                        setupNpcUpdateFunctions((u8 *)gDoublyLinkedNodePool12[node].payload);
                    }
                    gDoublyLinkedNodePool12[node].next = gDoublyLinkedNodePool12FreeHead;
                    if (gDoublyLinkedNodePool12FreeHead != 0xFFFF) {
                        gDoublyLinkedNodePool12[gDoublyLinkedNodePool12FreeHead].prev = node;
                    }
                    gDoublyLinkedNodePool12FreeHead = node;
                    gDoublyLinkedNodePool12[node].prev = 0xFFFF;
                    node = next;
                } else {
                    node = gDoublyLinkedNodePool12[node].next;
                }
            }
        }
    }
    for (i = 0; i < gConditionalSpawnCount; i++) {
        if (gConditionalSpawnItems[i] != NULL && isDatItemConditionMet((u8 *)gConditionalSpawnItems[i])) {
            setupNpcUpdateFunctions((u8 *)gConditionalSpawnItems[i]);
            gConditionalSpawnItems[i] = NULL;
        }
    }
}

extern u32 gMissionFlags;

s32 getCutsceneDestroyedModel(char *name, char *out, s32 arg2, u8 arg3); /* cinematic_overlay/cutscene_player */

/* Body of isNpcWithinActiveReferenceRange (defined below), inlined into npcStaticPropUpdate. */
static inline s32 isNpcWithinActiveReferenceRangeInline(Vec3f pos) {
    f32 *ref;

    if (gCinematicActive == 0) {
        if (!(gMissionFlags & 8)) {
            ref = getPlayerPosition(0);
        } else {
            ref = gCameraItemReferencePos;
        }
    } else {
        ref = (f32 *)getCutsceneCameraPos();
    }
    return isPointXzWithinRangeOfRef(ref, pos);
}

/* Context of npcStaticPropUpdate (self->ctx): a static prop placed from a type 0 dat item. */
struct DatPropCtx {
    struct MeshInstance *mesh; /* 0x00 */
    struct DatType0Item *item;             /* 0x04 */
    Vec3f pos;                             /* 0x08 */
    u8 pad14[0x24];
    s32 outOfRange;                        /* 0x38: ticks spent out of range */
    f32 radius;                            /* 0x3C */
    struct GlowNode dat;                    /* 0x40 */
};

/* The message argument of npcStaticPropUpdate. */
union DatPropMsg {
    struct DatType0Item item;    /* 1: spawn */
    f32 dt;                      /* 3: tick */
    struct UnkRenderCtx *render; /* 4: draw */
    u16 slot;                    /* 5: hit, projectile slot */
};

s32 npcStaticPropUpdate(struct NpcContext *self, u16 msg, void *payload) {
    union DatPropMsg *arg = payload;
    struct DatPropCtx *ctx = self->ctx;
    struct DatType0Item *item;
    char *name;
    u8 found;
    f32 maxScale;
    char nameBuf[16];

    switch (msg) {
        case 1:
            item = &arg->item;
            name = RS64_P32(arg->item.meshName);
            if (gCinematicActive == 1) {
                found = getCutsceneDestroyedModel(name, nameBuf, (s32)arg->item.pos, 0);
                if (found) {
                    name = nameBuf;
                }
            }
            ctx->mesh = instantiateHobObjectByName((char *)name);
            if (ctx->mesh == NULL) {
                destroyNpcSlotByIndex(self->slot);
                return 0;
            }
            ctx->mesh->flags |= 0x20;
            ctx->pos[0] = item->pos[0];
            ctx->pos[1] = item->pos[1];
            ctx->pos[2] = item->pos[2];
            buildRotationMatrixX(ctx->mesh->meshdef0[0].mtx, item->rot[0]);
            rotateMat34Y(ctx->mesh->meshdef0[0].mtx, item->rot[1]);
            rotateMat34Z(ctx->mesh->meshdef0[0].mtx, item->rot[2]);
            applyScaleToMat3x4(ctx->mesh->meshdef0[0].mtx, item->scale[0], item->scale[1], item->scale[2]);
            translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->pos[0], ctx->pos[1], ctx->pos[2]);
            self->frame = ctx->pos;
            self->mesh = (u32)ctx->mesh;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            ctx->outOfRange = 0;
            ctx->item = item;
            if (ctx->item->scale[1] > ctx->item->scale[0]) {
                if (ctx->item->scale[2] < ctx->item->scale[1]) {
                    ctx->mesh->flags |= 0x400;
                    maxScale = ctx->item->scale[1];
                } else {
                    ctx->mesh->flags |= 0x800;
                    maxScale = ctx->item->scale[2];
                }
            } else if (ctx->item->scale[0] < ctx->item->scale[2]) {
                ctx->mesh->flags |= 0x800;
                maxScale = ctx->item->scale[2];
            } else {
                maxScale = ctx->item->scale[0];
            }
            ctx->radius = ctx->mesh->object_entry->afloat_list[2] * maxScale;
            createMeshGlows(&ctx->dat, ctx->mesh);
            return 1;
        case 2:
            if (ctx->mesh != NULL) {
                insertDatItemIntoGrid(ctx->item, ctx->item->pos);
                releaseMeshGlows(&ctx->dat, ctx->mesh);
                releaseMeshInstance(ctx->mesh);
            }
            self->slot = 0xFFFF;
            break;
        case 3:
            if (isNpcWithinActiveReferenceRangeInline(ctx->pos) != 0) {
                ctx->outOfRange = 0;
            } else if (++ctx->outOfRange >= 0x15) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            if (ctx->dat.glowType != 0xFF) {
                advanceMeshGlowBlink(&ctx->dat, ctx->mesh, arg->dt);
            }
            return 1;
        case 5:
            if (arg->slot != 0xFFFF) {
                arg->slot = 0xFFFF;
            }
            return 1;
        case 4:
            if (submitMeshInstanceIfVisible(arg->render, ctx->mesh, ctx->pos, ctx->radius) != 0 &&
                ctx->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&ctx->dat, (struct UnkDatAttachOwner *)ctx->mesh,
                                            (struct UnkDatCamera *)arg);
            }
            break;
    }
    return 1;
}

void freeLevelDatBuffers(void) {
    rs_free(gConditionalSpawnItems);
    gConditionalSpawnItems = NULL;
    rs_free(gLevelDat.file);
    rs_free(gLevelDat.cellHeads);
}


void *getLevelDatItemByName(char *name) {
    return getDatItemByName(gLevelDat.file, name);
}

static inline void *getDatItemInline(struct dat_file_header *hdr, char *name) {
    u8 *s;
    u8 *t;
    u32 hash = 0xFFFF;
    struct data_hashmap_bucket *b;

    s = (u8 *)name;
    while (*s != 0) {
        hash = *s++ + (u16)hash * 33;
    }
    b = RS64_P32(((u32 *)RS64_P32(hdr->buckets))[hash & 0xFF]);
    if (b == NULL) {
        return NULL;
    }
    for (; b->dat_entry != 0xFFFFFFFF; b++) {
        s = (u8 *)name;
        t = (u8 *)RS64_P32(b->entry_name);
        while (*s == *t) {
            if (*s == 0) {
                break;
            }
            s++;
            t++;
        }
        if (*s == 0 && *t == 0) {
            return RS64_P32(b->dat_entry);
        }
    }
    return NULL;
}

void *getDatItemByName(struct dat_file_header *hdr, char *name) {
    return getDatItemInline(hdr, name);
}

void *findDatItemInTableByName(struct dat_file_header *hdr, u32 *out, char *name) {
    u8 *item = getDatItemInline(hdr, name);

    if (item != NULL && out != NULL) {
        out[0] = *(u32 *)(item + 0x1C);
        out[1] = *(u32 *)(item + 0x20);
        out[2] = *(u32 *)(item + 0x20) + *(u32 *)(item + 0x1C) * 12;
    }
    return item;
}

s32 isNpcWithinActiveReferenceRange(Vec3f pos) {
    return isNpcWithinActiveReferenceRangeInline(pos);
}

s32 isPointXzWithinRangeOfRef(Vec3f ref, Vec3f pos) {
    f32 xdist;
    f32 zdist;

    xdist = (ref[0] - pos[0]) * 0.25f;
    zdist = (ref[2] - pos[2]) * 0.25f;
    if (144.0f < ((xdist * xdist) + (zdist * zdist))) {
        return 0;
    } else {
        return 1;
    }
}

static const u32 rodata_padding UNUSED = 0x8FA605E8;

void lookupActivePlayerCraftGridCell(void) {
    f32 *pos;

    if (!(gMissionFlags & 8)) {
        pos = getPlayerPosition(0);
    } else {
        pos = gCameraItemReferencePos;
    }
    updateActiveGridCellState(pos);
}
