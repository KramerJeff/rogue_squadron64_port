// DAT trigger zones (targetItem types 0x18 and 0x19): parseDatEventTriggers runs once per level over those items and
// appends each zone index to the u16 zone list of every targetItem its "name|name|ply" target string names ("ply" is the
// player's list). checkDatTriggerZoneCrossings runs per frame for each NPC (and the player craft) over its list and
// calls applyDatObjectiveTriggerEffect on entering (1) or leaving (0) a zone sphere. Zone list entries: bits 0-11
// targetItem index, 0x4000 test in XZ only, 0x8000 currently inside; 0xFFFF ends the list.
#include <stdint.h>
#include "common.h"
#include "PR/ultratypes.h"
#include "main/dat_npc_setup.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/radar_display.h"

typedef struct {
    u16 type;
    u8 pad2[0xE];
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 radius;
} DatObjective;
typedef struct MovingPoint {
    f32 x;
    f32 y;
    f32 z;
    u8 pad0C[0x18];
    f32 vx;
    f32 vy;
    f32 vz;
} MovingPoint;
typedef struct {
    u8 pad[0x3C];
    u32 objs;
} DatObjectList;

/* The reuse of d and s as temporaries fixes the FP register allocation. */
s32 checkDatTriggerZoneCrossings(MovingPoint *mover, f32 dt, u16 *zoneList) {
    u16 *p;
    u16 v;
    f32 x;
    f32 y;
    f32 z;
    f32 d;
    f32 dy;
    f32 dz;
    f32 radiusSq;
    f32 s;
    u32 *objs;
    DatObjective *zone;
    s32 type;

    p = zoneList;
    v = *p;
    if (v == 0xFFFF) {
        return 0;
    }
    x = mover->x + mover->vx * dt;
    y = mover->y + mover->vy * dt;
    z = mover->z + mover->vz * dt;
    objs = (u32 *)RS64_P32(((DatObjectList *)gLevelDat.file)->objs);
    do {
        zone = (DatObjective *)RS64_P32(objs[v & 0xFFF]);
        if (v & 0x4000) {
            d = x - zone->posX;
            s = d * d;
            dz = z - zone->posZ;
            dz = dz * dz;
            d = s + dz;
        } else {
            d = x - zone->posX;
            s = d * d;
            dy = y - zone->posY;
            d = dy * dy;
            s = s + d;
            dz = z - zone->posZ;
            dz = dz * dz;
            d = s + dz;
        }
        radiusSq = zone->radius * zone->radius;
        if (v & 0x8000) {
            if ((f32)(radiusSq + 0.0100000000000000019) < d) {
                *p = v & 0x7FFF;
                type = zone->type;
                if (type < 0x1A) {
                    if (type >= 0x18) {
                        applyDatObjectiveTriggerEffect(zone, 0);
                    }
                }
            }
        } else if (d < radiusSq) {
            *p = v | 0x8000;
            type = zone->type;
            if (type < 0x1A) {
                if (type >= 0x18) {
                    applyDatObjectiveTriggerEffect(zone, 1);
                }
            }
        }
        p++;
        v = *p;
    } while (v != 0xFFFF);
    return 0;
}

typedef struct DatItem {
    u8 pad0[0x34];
    u16 zoneList[11];
    u8 pad4A[2];
    u32 flags;
} DatItem;

extern u16 *getPlayerRecordTargetBuffer(s32);
extern void clearRadarObjectiveMarkers(void);
extern s32 gMissionDifficulty;

void parseDatEventTriggers(u32 *datItems, s32 count) {
    u8 *names;
    u8 *obj;
    s32 planarOnly;
    u16 zoneRef;
    u16 *playerZoneList;
    s32 i;
    s32 type;
    DatItem *targetItem;
    DatItem *linkedItem;
    u8 v;

    clearRadarObjectiveMarkers();
    playerZoneList = getPlayerRecordTargetBuffer(0);
    playerZoneList[0] = 0xFFFF;
    if (count > 0) {
        do {
            obj = (u8 *)(uintptr_t)*datItems;
            type = *(u16 *)obj;
            planarOnly = 0;
            switch (type) {
            case 0x18:
                planarOnly = *(s32 *)(obj + 0x34);
                names = (u8 *)(*(s32 *)(obj + 0x58) + (s32)obj); /* integer add: offset first in the addu */
                break;
            case 0x19:
                planarOnly = *(s32 *)(obj + 0x44);
                names = (u8 *)(*(s32 *)(obj + 0x68) + (s32)obj); /* integer add: offset first in the addu */
                linkedItem = getLevelDatItemByName((char *)(*(s32 *)(obj + 0x80) + (s32)obj)); /* integer add, as above; linkedItem is its own local (v1, not a2) */
                if (linkedItem != NULL) {
                    linkedItem->flags |= 4;
                }
                break;
            case 0x3A:
                registerRadarObjectiveMarker((struct UnkRegisteredObject *)obj);
                names = NULL;
                break;
            default:
                names = NULL;
                break;
            }
            if (names != NULL && getDatItemSpawnMode(obj, gMissionDifficulty) == 1) {
                zoneRef = *(u16 *)(obj + 4);
                if (planarOnly != 0) {
                    zoneRef |= 0x4000;
                }
                if (names[0] != 0) {
                    names++;
                    if (names[0] != 0) {
                        do {
                            obj = names;
                            v = *obj;
                            while (v != 0 && (v = *obj) != 0x7C) {
                                obj++;
                                v = *obj;
                            }
                            if (v == 0) {
                                obj--;
                            } else {
                                *obj = 0;
                            }
                            if (names[0] == 0x70 && names[1] == 0x6C && names[2] == 0x79 && names[3] == 0) {
                                for (i = 0; i < 0x3F; i++) {
                                    if (playerZoneList[i] == 0xFFFF) {
                                        playerZoneList[i] = zoneRef;
                                        i++;
                                        playerZoneList[i] = 0xFFFF;
                                        break;
                                    }
                                }
                            } else {
                                targetItem = getLevelDatItemByName((char *)names);
                                if (targetItem != NULL) {
                                    u16 w;
                                    for (i = 0; i < 0xB; i++) {
                                        w = targetItem->zoneList[i];
                                        if (w == 0xFFFF) {
                                            targetItem->zoneList[i] = zoneRef;
                                            i++;
                                            targetItem->zoneList[i] = w;
                                            break;
                                        }
                                    }
                                }
                            }
                            names = obj + 1;
                        } while (obj[1] != 0);
                    }
                }
            }
            count--;
            datItems++;
        } while (count > 0);
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/dat_event_triggers", fake_func_800AAADC);

const u32 D_mission_overlay_800A51E8[] = { 0x3484FE00, 0x00641024 };
