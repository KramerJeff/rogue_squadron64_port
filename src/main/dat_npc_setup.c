// Level dat items to NPCs. load_dat_file_assets loads the models and ground-troop animations of every type-0
// subtype the level uses (gDatSubtypeAssetsLoaded, gGroundTroopAnimSlots). setupNpcUpdateFunctions and
// spawnDatStructureNpcByType spawn the NPC handler for an item's subtype. getDatItemSpawnMode says whether an item
// spawns by proximity or on an objective condition; isDatItemConditionMet, datItemSetObjectiveBooleanCount and
// applyDatObjectiveTriggerEffect read and write the objective booleans and counters the items refer to.
#include "common.h"
#include "PR/ultratypes.h"

u8 gDatSubtypeAssetsLoaded[0x53];
u16 gGroundTroopAnimSlots[8];
u8 gTurretFireEnabled[6];

#include "game_settings.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"

#include "level_objectives.h"
#include "levels.h"
#include "dat.h"

#include "main/string_utils.h"
#include "main/animation_phase_pools.h"
#include "main/mesh_objects.h"
#include "main/level_config.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/scripted_actor_effects.h"

#include "main/npc_slots.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/npc_wingman.h"
#include "mission_overlay/music_zones.h"
#include "main/controller_input.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/npc_probe_droid.h"
#include "mission_overlay/npc_tank_droid.h"
#include "mission_overlay/npc_phased_destruction.h"
#include "mission_overlay/npc_static_structure.h"


s32 npcTurretUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcAtAtUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcAtStUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcAtPtUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcDebrisFieldUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcShuttleUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcGroundTroopUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcRadarDishUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcGroundTransportUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 datItemActorNpcHandler(struct NpcContext *self, u16 msg, void *arg);
s32 npcTrainCarUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcShieldUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcWaterCraftUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcWorldDevastatorUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcPowerGeneratorUpdate(struct NpcContext *self, u16 msg, void *arg);
s32 npcPowerUpUpdate(struct NpcContext *self, u16 msg, void *arg);

/* A level dat item as load_dat_file_assets reads it (dat.h `dat_item_header` plus two subtype fields). */
struct LdDatItem {
    struct dat_item_header header; /* 0x00: subtype, type, hi-detail-only flag */
    u8 pad10[0x60];
    s32 useShieldH;                /* 0x70: shield, nonzero for the "shield_h" model */
    u8 pad74[0x18];
    u32 wingmanCraft;              /* 0x8C: wingman craft kind */
};

/* The level's type-0 item list (first two words of `struct dat_file_header`). */
struct LdDatList {
    u32 count;
    u32 items;
};

f32 gConstYardWalkerLightColor[3] = { 0.4196078479f, 0.4509803951f, 0.4823529422f };

void loadShieldPalette(void);
int sprintf(char *, const char *, ...);

s32 load_dat_file_assets(void) {
    char buf[0x28];
    u32 i;
    f32 *lightColor;
    char *name;
    char *prefix;
    u8 copyMesh;
    s32 subtype;
    s32 shadowCraft;
    f32 phase;

    lightColor = NULL;
    rs_memset(gTurretFireEnabled, 1, 6);
    rs_memset(gDatSubtypeAssetsLoaded, 0, 0x53);
    rs_memset(gGroundTroopAnimSlots, 0xFF, 0x10);
    name = NULL;
    for (i = 0; i < ((struct LdDatList *)gLevelDat.file)->count; i++) {
        if (((struct LdDatItem *)RS64_DAT_ITEM(((struct LdDatList *)gLevelDat.file)->items, i))->header.expansionPakOnly == 0 || gGameSettings.expansionPakPresent != 0) {
            lightColor = NULL;
            subtype = ((struct LdDatItem *)RS64_DAT_ITEM(((struct LdDatList *)gLevelDat.file)->items, i))->header.subtype;
            prefix = "";
            copyMesh = 1;
            if (subtype < (s32)sizeof(gDatSubtypeAssetsLoaded) && gDatSubtypeAssetsLoaded[subtype] == 0) {
                gDatSubtypeAssetsLoaded[subtype] = 1;
                switch (subtype) {
                    case 0xC:
                        prefix = "imp_stuff/";
                        name = "tiefighter";
                        break;
                    case 0x12:
                        prefix = "imp_stuff/";
                        name = "tieinter";
                        break;
                    case 0x13:
                        loadCraftShadowTextures(0xD);
                        prefix = "imp_stuff/";
                        name = "tiebomber";
                        break;
                    case 0x29:
                        prefix = "imp_stuff/";
                        if (gGameSettings.expansionPakPresent != 0) {
                            name = "tie_d";
                        } else {
                            name = "tie_dl";
                        }
                        break;
                    case 0xD:
                        prefix = "imp_stuff/";
                        if (isCraftAvailableByIdx(4) != 0) {
                            name = "gun_turretl";
                        } else {
                            name = "gun_turret";
                        }
                        break;
                    case 0xE:
                        prefix = "imp_stuff/";
                        name = "prbdroid";
                        break;
                    case 0x1E:
                        prefix = "imp_stuff/";
                        if (isCraftAvailableByIdx(4) != 0) {
                            name = "mis_turret";
                        } else {
                            name = "mis_turretl";
                        }
                        break;
                    case 0x14:
                        prefix = "gnrc_stuff/";
                        name = "destbuild";
                        break;
                    case 0x2A:
                        prefix = "gnrc_stuff/";
                        name = "radardish";
                        break;
                    case 0x24:
                        prefix = "imp_stuff/";
                        name = "shuttle";
                        break;
                    case 0x25:
                        prefix = "imp_stuff/";
                        name = "tankdroid";
                        break;
                    case 0x2B:
                        prefix = "reb_stuff/";
                        name = "r_transp";
                        break;
                    case 0x2D:
                        prefix = "imp_stuff/";
                        name = "cargo01";
                        break;
                    case 0x3E:
                        prefix = "imp_stuff/";
                        name = "assboat";
                        break;
                    case 0x40:
                        prefix = "imp_stuff/";
                        name = "wskimmer";
                        break;
                    case 0x2E:
                        prefix = "reb_stuff/";
                        name = "r_combat";
                        break;
                    case 0x32:
                        prefix = "gnrc_stuff/";
                        if (((struct LdDatItem *)RS64_DAT_ITEM(((struct LdDatList *)gLevelDat.file)->items, i))->useShieldH != 0) {
                            name = "shield_h";
                        } else {
                            name = "shield";
                        }
                        copyMesh = 0;
                        break;
                    case 0x37:
                        load_hmt_and_hob("imp_stuff/wrld_dvfx", lightColor, 0, 0);
                        prefix = "imp_stuff/";
                        name = "wrld_dvstr";
                        break;
                    case 0x3B:
                        prefix = "imp_stuff/";
                        name = "trooper";
                        break;
                    case 0x50:
                        prefix = "imp_stuff/";
                        name = "bsoldier";
                        break;
                    case 0x3C:
                        prefix = "reb_stuff/";
                        name = "r_pilot";
                        break;
                    case 0x3D:
                        prefix = "gnrc_stuff/";
                        name = "civilian";
                        break;
                    case 0x41:
                        prefix = "reb_stuff/";
                        name = "r_turret";
                        break;
                    case 0x42:
                        prefix = "imp_stuff/";
                        name = "tal_turret";
                        break;
                    case 0x43:
                        prefix = "gnrc_stuff/";
                        name = "cloudcar";
                        break;
                    case 0x44:
                        load_hmt_and_hob(isCraftAvailableByIdx(3) != 0 ? "imp_stuff/lplatformlo" : "imp_stuff/lplatform", lightColor, 1, 0x10000);
                        continue;
                    case 0x4A:
                        prefix = "imp_stuff/";
                        name = "pwrgen";
                        break;
                    case 0x4C:
                        prefix = "gnrc_stuff/";
                        name = "powerup";
                        copyMesh = 0;
                        break;
                    case 0x4D:
                        prefix = "imp_stuff/";
                        name = "raptor";
                        break;
                    case 0x2C:
                        prefix = "imp_stuff/";
                        name = "hvyshut";
                        break;
                    case 0x48:
                        prefix = "imp_stuff/";
                        name = "bosshut";
                        break;
                    case 0xF:
                        prefix = "imp_stuff/";
                        if (gGameSettings.expansionPakPresent != 0) {
                            name = "atat";
                        } else {
                            name = "atat_lo";
                        }
                        if (gCurrentLevel == LEVEL_CONST_YARD) {
                            lightColor = gConstYardWalkerLightColor;
                        }
                        load_model_animation("imp_stuff/atat_walk");
                        load_model_animation("imp_stuff/atat_die");
                        break;
                    case 0x1F:
                        prefix = "imp_stuff/";
                        if (isCraftAvailableByIdx(1) != 0) {
                            name = "atst_hi";
                        } else {
                            name = "atst";
                        }
                        if (gCurrentLevel == LEVEL_CONST_YARD) {
                            lightColor = gConstYardWalkerLightColor;
                        }
                        load_model_animation("imp_stuff/atst_walk");
                        load_model_animation("imp_stuff/atst_start");
                        load_model_animation("imp_stuff/atst_stop");
                        break;
                    case 0x47:
                        prefix = "reb_stuff/";
                        if (gGameSettings.expansionPakPresent != 0) {
                            name = "atpt_i_hi";
                        } else {
                            name = "atpt_i";
                        }
                        load_model_animation("reb_stuff/atpt_walk");
                        load_model_animation("reb_stuff/atpt_start");
                        load_model_animation("reb_stuff/atpt_stop");
                        break;
                    case 0x28:
                        prefix = "imp_stuff/";
                        switch (gCurrentLevel) {
                            case LEVEL_GERRARDV:
                                name = "g5turret";
                                break;
                            case LEVEL_TRENCH_RUN:
                                name = "dsturret";
                                break;
                            default:
                                name = "megaturret";
                                break;
                        }
                        break;
                    case 0x2F:
                    case 0x30:
                    case 0x31:
                        prefix = "imp_stuff/";
                        name = "train";
                        gDatSubtypeAssetsLoaded[0x31] = 1;
                        gDatSubtypeAssetsLoaded[0x30] = 1;
                        gDatSubtypeAssetsLoaded[0x2F] = 1;
                        break;
                    case 0x33:
                        prefix = "imp_stuff/";
                        name = "train_pil";
                        break;
                    case 0x34:
                    case 0x35:
                        prefix = "reb_stuff/";
                        name = "r_train";
                        gDatSubtypeAssetsLoaded[0x35] = 1;
                        gDatSubtypeAssetsLoaded[0x34] = 1;
                        break;
                    case 0x36:
                        prefix = "reb_stuff/";
                        name = "r_tr_pil";
                        break;
                    case 0x27:
                        gDatSubtypeAssetsLoaded[subtype] = 0;
                        switch (((struct LdDatItem *)RS64_DAT_ITEM(((struct LdDatList *)gLevelDat.file)->items, i))->wingmanCraft) {
                            default:
                            case 0:
                                name = "wmxwng";
                                shadowCraft = 2;
                                break;
                            case 1:
                                name = "wmywng";
                                shadowCraft = 3;
                                break;
                            case 2:
                                name = "wmawng";
                                shadowCraft = 0;
                                break;
                            case 3:
                                name = "wmvwng";
                                shadowCraft = 1;
                                break;
                            case 4:
                                name = "wmspdr";
                                shadowCraft = 4;
                                break;
                            case 5:
                                name = "wmfalc";
                                shadowCraft = 5;
                                break;
                            case 6:
                                name = "tie";
                                shadowCraft = 7;
                                break;
                            case 7:
                                name = "t16";
                                shadowCraft = 6;
                                break;
                        }
                        if (!isHobObjectLoaded(name)) {
                            sprintf(buf, "pl_crafts/%s", name);
                            load_hmt_and_hob(buf, lightColor, 1, 0);
                        }
                        loadCraftShadowTextures(shadowCraft);
                        continue;
                    case 0x45:
                        break;
                    default:
                        name = NULL;
                        break;
                }
                if (name != NULL) {
                    sprintf(buf, "%s%s", prefix, name);
                    if (copyMesh) {
                        load_hmt_and_hob(buf, lightColor, 1, 0);
                    } else {
                        load_hmt_and_hob(buf, lightColor, 0, 0);
                    }
                }
            }
        }
    }
    switch (gCurrentLevel) {
        case LEVEL_JADEMOON:
        case LEVEL_CONST_YARD:
        case LEVEL_KESSEL_PRISON:
        case LEVEL_FEST:
        case LEVEL_SULLUST:
        case LEVEL_THYFERRA:
            load_hmt_and_hob("gnrc_stuff/lamps", lightColor, 1, 0x10000);
            break;
        default:
            break;
    }
    name = NULL; // needed to match: keeps name live past lightColor, so CSE ties the loop-entry zero to name
    if (gDatSubtypeAssetsLoaded[0x32] != 0 || gCurrentLevel == LEVEL_CALAMARI) {
        loadShieldPalette();
    }
    if (gDatSubtypeAssetsLoaded[0x3B] != 0) {
        prefix = "imp_stuff/";
        if (gGameSettings.expansionPakPresent != 0) {
            sprintf(buf, "%strp_anm_run", prefix);
            gGroundTroopAnimSlots[0] = loadAnimatedTextureFrames("st_run", buf);
            sprintf(buf, "%strp_anm_sht", prefix);
            gGroundTroopAnimSlots[1] = loadAnimatedTextureFrames("st_sht", buf);
            phase = 12.0f;
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[0], phase, 0);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[1], phase, 0);
        } else {
            sprintf(buf, "%strp_anm_run_lo", prefix);
            gGroundTroopAnimSlots[0] = loadAnimatedTextureFrames("st_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[0], 2.4f, 0);
            gGroundTroopAnimSlots[1] = 0xFFFF;
        }
    }
    if (gDatSubtypeAssetsLoaded[0x3C] != 0) {
        prefix = "reb_stuff/";
        if (gGameSettings.expansionPakPresent != 0) {
            sprintf(buf, "%sr_pilot_anm", prefix);
            gGroundTroopAnimSlots[2] = loadAnimatedTextureFrames("rp_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[2], 12.0f, 0);
        } else {
            sprintf(buf, "%sr_pilot_anm_lo", prefix);
            gGroundTroopAnimSlots[2] = loadAnimatedTextureFrames("rp_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[2], 2.4f, 0);
        }
    }
    if (gDatSubtypeAssetsLoaded[0x3D] != 0) {
        prefix = "gnrc_stuff/";
        if (gGameSettings.expansionPakPresent != 0) {
            sprintf(buf, "%sciv_anm_run", prefix);
            gGroundTroopAnimSlots[4] = loadAnimatedTextureFrames("civ_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[4], 12.0f, 0);
        } else {
            sprintf(buf, "%sciv_anm_run_lo", prefix);
            gGroundTroopAnimSlots[4] = loadAnimatedTextureFrames("civ_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[4], 2.4f, 0);
        }
    }
    if (gDatSubtypeAssetsLoaded[0x50] != 0) {
        prefix = "imp_stuff/";
        if (gGameSettings.expansionPakPresent != 0) {
            sprintf(buf, "%sblk_anm_run", prefix);
            gGroundTroopAnimSlots[6] = loadAnimatedTextureFrames("ibu_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[6], 12.0f, 0);
        } else {
            sprintf(buf, "%sblk_anm_run_lo", prefix);
            gGroundTroopAnimSlots[6] = loadAnimatedTextureFrames("ibu_run", buf);
            setPoolEntryPhaseAndMarkActive(gGroundTroopAnimSlots[6], 2.4f, 0);
        }
    }
    return 1;
}

u16 setupNpcUpdateFunctions(u8 *item) {
    u16 slot;
    u16 id;
    f32 dt;

    switch (*(u16 *)item) {
    case 20:
        slot = spawnNpcOfType(updateDestructionDebrisNpc, item, (((3 - (u16)*(s32 *)(item + 0x88)) << 6) | 1) & 0xFFC1, 0x28);
        break;
    case 12: case 18: case 19: case 41: case 67:
        slot = spawnNpcOfType((npc_update)npcTieVariantUpdate, item, 2, 0x55);
        break;
    case 13: case 30: case 40: case 65: case 66:
        slot = spawnNpcOfType(npcTurretUpdate, item, 2, 0x50);
        break;
    case 14:
        slot = spawnNpcOfType(npcProbeDroid, item, 4, 0x55);
        break;
    case 15:
        slot = spawnNpcOfType(npcAtAtUpdate, item, 2, 0x55);
        break;
    case 31:
        slot = spawnNpcOfType(npcAtStUpdate, item, 2, 0x55);
        break;
    case 71:
        slot = spawnNpcOfType(npcAtPtUpdate, item, 2, 0x55);
        break;
    case 33:
        slot = spawnNpcOfType(npcDebrisFieldUpdate, item, 4, 0x55);
        break;
    case 36: case 44: case 72: case 77:
        slot = spawnNpcOfType(npcShuttleUpdate, item, 2, 0x55);
        break;
    case 37:
        slot = spawnNpcOfType((npc_update)npcTankDroidUpdate, item, 2, 0x55);
        break;
    case 59: case 60: case 61: case 80:
        slot = spawnNpcOfType(npcGroundTroopUpdate, item, 2, 0x55);
        break;
    case 39:
        slot = spawnNpcOfType((npc_update)npcWingmanUpdate, item, 2, 0x5A);
        break;
    case 42:
        slot = spawnNpcOfType(npcRadarDishUpdate, item, 2, 0x5A);
        break;
    case 43: case 45: case 46:
        slot = spawnNpcOfType(npcGroundTransportUpdate, item, 2, 0x5A);
        break;
    case 16:
        slot = spawnNpcOfType(musicZoneNpcHandler, item, 1, 0x64);
        break;
    case 25:
        slot = spawnNpcOfType(datItemActorNpcHandler, item, 1, 0x64);
        break;
    case 47: case 48: case 49: case 52: case 53:
        slot = spawnNpcOfType(npcTrainCarUpdate, item, 2, 0x64);
        break;
    case 50:
        slot = spawnNpcOfType(npcShieldUpdate, item, 4, 0x64);
        break;
    case 51: case 54: case 68: case 75: case 79:
        slot = spawnNpcOfType(npcStaticStructureUpdate, item, 1, 0x28);
        break;
    case 62:
        slot = spawnNpcOfType(npcWaterCraftUpdate, item, 4, 0x55);
        break;
    case 64:
        slot = spawnNpcOfType(npcWaterCraftUpdate, item, 4, 0x5A);
        break;
    case 55:
        slot = spawnNpcOfType(npcWorldDevastatorUpdate, item, 4, 0x55);
        break;
    case 70:
        slot = spawnNpcOfType((npc_update)npcPhasedCraftUpdate, item, 2, 0x28);
        break;
    case 74:
        slot = spawnNpcOfType(npcPowerGeneratorUpdate, item, 4, 0x64);
        break;
    case 76:
        slot = spawnNpcOfType(npcPowerUpUpdate, item, 1, 0x64);
        break;
    case 81: case 82:
    default:
        slot = spawnNpcOfType(npcStaticPropUpdate, item, 1, 0x28);
        break;
    }
    id = slot;
    dt = 1.0f / 30.0f;
    if (id != 0xFFFF) {
        *(u16 *)(item + 6) = slot;
        slotDispatcherIter(id, 3, &dt);
    }
    return id;
}

struct DatStructureSpawn {
    char *name;
    void *item;
    void *pos;
    u16 *target;
};

u16 spawnDatStructureNpcByType(void *datItem) {
    u8 *item = datItem;
    u16 slot;
    u16 id;
    f32 dt;

    slot = 0xFFFF;
    switch (*((struct DatStructureSpawn *)item)->target) {
        case 0xC:
        case 0x12:
        case 0x13:
        case 0x29:
        case 0x43:
            slot = spawnNpcWithSubtype((npc_update)npcTieVariantUpdate, item, 0x22, 0x55);
            break;
        case 0x24:
        case 0x2C:
        case 0x48:
        case 0x4D:
            slot = spawnNpcWithSubtype(npcShuttleUpdate, item, 0x22, 0x55);
            break;
        case 0x21:
            slot = spawnNpcWithSubtype(npcDebrisFieldUpdate, item, 0x22, 0x55);
            break;
        case 0x1F:
            slot = spawnNpcWithSubtype(npcAtStUpdate, item, 0x22, 0x55);
            break;
        case 0x3B:
        case 0x3C:
        case 0x3D:
        case 0x50:
            slot = spawnNpcWithSubtype(npcGroundTroopUpdate, item, 0x22, 0x55);
            break;
    }
    id = slot;
    dt = 1.0f / 30.0f;
    if (id != 0xFFFF) {
        ((struct DatStructureSpawn *)item)->target[3] = slot;
        slotDispatcherIter(id, 3, &dt);
    }
    return id;
}

s32 getDatItemSpawnMode(u8 *item, s32 difficulty UNUSED) {
    if (gGameSettings.expansionPakPresent == 0 && item[3] != 0) {
        return 0;
    }
    switch (*(u16 *)item) {
        case 0x0: case 0x14: case 0x18: case 0x4C: case 0x52:
            return 1;
        case 0xC: case 0xD: case 0xE: case 0xF: case 0x12: case 0x13: case 0x1E: case 0x1F: case 0x21: case 0x24: case 0x25: case 0x27: case 0x28: case 0x29: case 0x2A: case 0x2B: case 0x2C: case 0x2D: case 0x2E: case 0x2F: case 0x30: case 0x31: case 0x34: case 0x35: case 0x37: case 0x3B: case 0x3C: case 0x3D: case 0x3E: case 0x40: case 0x41: case 0x42: case 0x43: case 0x46: case 0x47: case 0x48: case 0x4A: case 0x4D: case 0x50:
            return (*(s32 *)(item + 0x88) != 0) ? 1 : 2;
        case 0x33: case 0x36: case 0x44: case 0x4B: case 0x4F:
            return (*(s32 *)(item + 0x6C) != 0) ? 1 : 2;
        case 0x32:
            return (*(s32 *)(item + 0x6C) != 0) ? 1 : 2;
        case 0x19:
            return (*(s32 *)(item + 0x40) != 0) ? 1 : 2;
        default:
            return 0;
    }
}

s32 isDatItemConditionMet(u8 *item) {
    switch (*(u16 *)item) {
        case 0xC:
        case 0xD:
        case 0xE:
        case 0xF:
        case 0x12:
        case 0x13:
        case 0x14:
        case 0x1E:
        case 0x1F:
        case 0x21:
        case 0x24:
        case 0x25:
        case 0x27:
        case 0x28:
        case 0x29:
        case 0x2A:
        case 0x2B:
        case 0x2C:
        case 0x2D:
        case 0x2E:
        case 0x2F:
        case 0x30:
        case 0x31:
        case 0x32:
        case 0x33:
        case 0x34:
        case 0x35:
        case 0x36:
        case 0x37:
        case 0x3B:
        case 0x3C:
        case 0x3D:
        case 0x3E:
        case 0x40:
        case 0x41:
        case 0x42:
        case 0x43:
        case 0x44:
        case 0x46:
        case 0x47:
        case 0x48:
        case 0x4A:
        case 0x4B:
        case 0x4C:
        case 0x4D:
        case 0x4F:
        case 0x50:
        case 0x52:
            if (*(s32 *)(item + 0x60) != 0 && gObjectiveBooleans[*(s32 *)(item + 0x60) - 1] == 0) {
                return 0;
            }
            if (*(s32 *)(item + 0x64) != 0 && gObjectiveCounts[*(s32 *)(item + 0x64) - 1] < *(s32 *)(item + 0x68)) {
                return 0;
            }
            return 1;
        case 0x19:
            if (*(s32 *)(item + 0x34) != 0 && gObjectiveBooleans[*(s32 *)(item + 0x34) - 1] == 0) {
                return 0;
            }
            if (*(s32 *)(item + 0x38) != 0 && gObjectiveCounts[*(s32 *)(item + 0x38) - 1] < *(s32 *)(item + 0x3C)) {
                return 0;
            }
            return 1;
        default:
            return 1;
    }
}

s32 missionCleanupNoopHook(void) {
    return 1;
}

void datItemSetObjectiveBooleanCount(s32 booleanIndex, s32 booleanValue, s32 count1Index, s32 count1Value, s32 count2Index, s32 count2Value) {
    if (booleanIndex != 0) {
        gObjectiveBooleans[booleanIndex - 1] = booleanValue;
    }
    if (count1Index != 0) {
        gObjectiveCounts[count1Index - 1] += count1Value;
    }
    if (count2Index != 0) {
        gObjectiveCounts[count2Index - 1] += count2Value;
    }
}

typedef struct {
    s32 countIdx;
    s32 delta;
    s32 boolIdx;
    u32 value;
} DatTriggerEffect;

void applyDatObjectiveTriggerEffect(void *datItem, u8 which) {
    u8 *item = datItem;
    DatTriggerEffect *e;

    switch (*(u16 *)item) {
        case 0x18:
            e = (DatTriggerEffect *)(item + 0x38);
            if (*(s32 *)(item + 0x28) != 0 && gObjectiveBooleans[*(s32 *)(item + 0x28) - 1] == 0) {
                return;
            }
            if (*(s32 *)(item + 0x2C) != 0 && gObjectiveCounts[*(s32 *)(item + 0x2C) - 1] < *(s32 *)(item + 0x30)) {
                return;
            }
            break;
        case 0x19:
            e = (DatTriggerEffect *)(item + 0x48);
            break;
        default:
            return;
    }
    if (which != 1) {
        e++;
    }
    if (e->countIdx != 0) {
        gObjectiveCounts[e->countIdx - 1] += e->delta;
    }
    if (e->boolIdx != 0) {
        gObjectiveBooleans[e->boolIdx - 1] = e->value;
    }
}

INCLUDE_ASM("asm/nonmatchings/main/dat_npc_setup", fake_func_80065A5C);

INCLUDE_RODATA("asm/nonmatchings/main/dat_npc_setup", D_main_8003C25C);
