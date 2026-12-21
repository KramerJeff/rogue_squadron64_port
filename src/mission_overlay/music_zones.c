// Music zones. Each DAT item of subtype 0x10
// (DAT_TYPE_6_MUSIC_RNG, items named MUSICRNG_*) spawns a zone NPC, musicZoneNpcHandler, which joins the
// gNpcCategoryHeads[0x1E] chain. Every frame, once the item's objective conditions hold, tickMusicZone checks the
// first player's x/z against the zone box and sends a SongRequest to applyMusicZoneRequest (song_slots_cues.c) on
// entering and on leaving. resetMusicZones (from mission_flow) clears every zone's state with message 12.
// Structs: TcSrc / CmSrc (the DAT item), TcData / CmData (the zone context), struct SongRequest.
#include "common.h"
#include "main/npc_cues_emitters.h"
#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"

#include "mission_overlay/music_zones.h"

#include "mission_overlay/song_slots_cues.h"

/* The zone's DAT item, as tickMusicZone reads it (CmSrc below is the same item). */
typedef struct TcSrc {
    u8 pad0[4];
    u16 h4;
    u8 pad6[0x22];
    f32 sizeX;          /* 0x28: box size along x */
    u8 pad2C[4];
    f32 sizeZ;          /* 0x30: box size along z */
    u8 pad34[8];
    u32 enterSong;
    u32 h42;
    u32 h46;
    u32 exitSong;
    f32 innerScale;     /* 0x4C: the entry box is the box scaled by this, centred */
    f32 f50;
    f32 f54;
    f32 f58;
    f32 f5C;
    f32 f60;
    s32 w64;
    s32 w68;
    s32 exitsLeft;      /* 0x6C: when nonzero, the zone is destroyed on the exit that brings it to 0 */
    f32 cooldown;       /* 0x70: seconds before the zone reacts again after an exit */
    u32 b77;
    f32 f78;
    u8 pad7C[0x18];
    u32 b97;
    u32 b9B;
    u32 b9F;
    s32 wA0;
} TcSrc;

/* The zone context (CmData below is the same struct). */
typedef struct TcData {
    s32 f0;
    TcSrc *src;
    f32 x;              /* 0x08: box corner */
    f32 y;
    f32 z;
    u8 pad14[0x24];
    f32 boxMinX;        /* 0x38: explicit entry box, when hasRefBox */
    f32 boxMinZ;
    f32 boxMaxX;
    f32 boxMaxZ;
    f32 cooldownTimer;  /* 0x48 */
    u8 coolingDown;     /* 0x4C */
    u8 playerInside;    /* 0x4D */
    u8 hasRefBox;       /* 0x4E */
} TcData;

/* Same layout as struct SongRequest in mission_overlay/song_slots_cues.c. */
struct SongRequest {
    f32 f0;
    f32 f4;
    s32 w8;
    s32 wC;
    s32 w10;
    s32 w14;
    s32 w18;
    s32 w1C;
    u16 h20;
    u16 h22;
    u16 h24;
    s16 h26;
    s16 h28;
    s16 h2A;
    u16 h2C;
    u8 b2E;
    u8 b2F;
    u8 b30;
    u8 b31;
    u8 b32;
    u8 b33;
    u8 b34;
    u8 b35;
    s32 w38;
    u8 pad3C[4];
};


u8 tickMusicZone(TcData *zone, f32 dt) {
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 boxMax[3];
    f32 predicted[3];
    struct SongRequest req;
    f32 boxMin[3];
    u8 ret;
    s32 playerIdx;
    f32 *playerPos;
    f32 *corner;
    TcSrc *src;
    f32 scale;
    f32 coord;
    s32 wasInside;

    ret = 0;
    if (zone->coolingDown != 0) {
        zone->cooldownTimer += dt;
        if (!(zone->src->cooldown <= zone->cooldownTimer)) {
            return 0;
        }
        zone->cooldownTimer = 0.0f;
        zone->coolingDown = 0;
    }
    corner = &zone->x;
    boxMax[0] = zone->x + zone->src->sizeX;
    boxMax[2] = corner[2] + zone->src->sizeZ;
    playerIdx = findActiveNpcInSlotChain(gNpcCategoryHeads[1], &iter) & 0xFFFF;
    if (playerIdx == 0xFFFF) {
        return ret;
    }
    playerPos = getNpcFrame(playerIdx);
    predicted[0] = playerPos[0] + playerPos[9] * dt;
    predicted[1] = playerPos[1] + playerPos[10] * dt;
    predicted[2] = playerPos[2] + playerPos[11] * dt;
    if (playerPos[0] < zone->x || boxMax[0] < playerPos[0] || playerPos[2] < corner[2] || boxMax[2] < playerPos[2]) {
        wasInside = zone->playerInside;
        if (wasInside != 1) {
            return ret;
        }
        zone->playerInside = 0;
        if (zone->src->cooldown != 0.0f) {
            zone->coolingDown = wasInside;
            zone->cooldownTimer = 0.0f;
        }
        src = zone->src;
        req.h20 = src->exitSong;
        req.h24 = src->h42;
        req.h26 = wasInside;
        req.h22 = src->h46;
        req.h28 = (u32)(src->f58 * 1000.0f);
        req.h2A = (u32)(src->f5C * 1000.0f);
        req.f0 = 0.0f;
        req.w8 = 1;
        req.wC = 1;
        req.b31 = 0;
        req.b32 = 0;
        req.b2F = 0;
        req.b2E = 0;
        req.h2C = src->h4;
        req.w1C = req.w18 = req.w14 = req.w10 = 0x7FFFFFFF;
        req.f4 = src->f78;
        req.b33 = src->b97;
        req.b34 = src->b9B;
        req.b35 = src->b9F;
        req.w38 = src->wA0;
        req.b30 = 0;
        src = zone->src;
        if (src->exitsLeft != 0) {
            if (--src->exitsLeft == 0) {
                ret = 1;
                req.b2F = 1;
            }
        }
        if ((u8)applyMusicZoneRequest(&req) == 1) {
            ret = 1;
        }
    } else {
        if (zone->hasRefBox == 0) {
            scale = zone->src->innerScale;
            boxMin[0] = zone->x + (zone->src->sizeX - zone->src->sizeX * scale) * 0.5f;
            boxMin[2] = corner[2] + (zone->src->sizeX - zone->src->sizeX * scale) * 0.5f;
            boxMax[0] = zone->x + zone->src->sizeX * scale;
            boxMax[2] = corner[2] + zone->src->sizeZ * scale;
        } else {
            boxMin[0] = zone->boxMinX;
            boxMin[2] = zone->boxMinZ;
            boxMax[0] = zone->boxMaxX;
            boxMax[2] = zone->boxMaxZ;
        }
        coord = playerPos[0];
        if (!(boxMin[0] <= coord) || !(coord <= boxMax[0])) {
            return ret;
        }
        coord = playerPos[2];
        if (!(boxMin[2] <= coord) || !(coord <= boxMax[2])) {
            return ret;
        }
        if (zone->playerInside != 0) {
            return ret;
        }
        src = zone->src;
        zone->playerInside = 1;
        req.h20 = src->enterSong;
        req.h24 = src->h42;
        req.h26 = 1;
        req.h22 = src->h46;
        req.h28 = (u32)(src->f50 * 1000.0f);
        req.h2A = (u32)(src->f54 * 1000.0f);
        req.f0 = src->f60;
        req.w8 = src->w64;
        req.wC = src->w68;
        req.b31 = src->b77;
        req.b32 = 0;
        req.b2F = 0;
        req.b2E = 1;
        req.h2C = src->h4;
        req.f4 = src->f78;
        req.b33 = src->b97;
        req.b34 = src->b9B;
        req.b35 = src->b9F;
        req.w38 = src->wA0;
        req.b30 = 1;
        if ((u8)applyMusicZoneRequest(&req) == 1) {
            ret = 1;
        }
    }
    return ret;
}

#include "level_objectives.h"

/* The zone's DAT item, as musicZoneNpcHandler reads it. */
typedef struct CmSrc {
    f32 dt;
    u8 pad4[0xC];
    f32 x;
    f32 y;
    f32 z;
    u8 pad1C[0x68];
    s32 bool_idx;
    s32 bool_val;
    s32 cnt_idx;
    s32 cnt_val;
    u8 pad94[0x10];
    s32 hasRef;
    s32 refOff;
} CmSrc;

typedef struct CmRef {
    u8 pad0[0x10];
    f32 x;
    u8 pad14[4];
    f32 z;
    u8 pad1C[0xC];
    f32 dx;
    u8 pad2C[4];
    f32 dz;
} CmRef;

typedef struct CmData {
    s32 f0;
    CmSrc *src;
    f32 x;
    f32 y;
    f32 z;
    u8 pad14[0x24];
    f32 boxMinX;
    f32 boxMinZ;
    f32 boxMaxX;
    f32 boxMaxZ;
    s32 cooldownTimer;
    u8 coolingDown;
    u8 playerInside;
    u8 hasRefBox;
} CmData;

typedef struct CmNpc {
    npc_update update;
    CmData *data;
    void *self;
    u32 mesh;
    u32 object;
    u16 flags;
    u16 slot;
} CmNpc;

typedef struct CmTable {
    u8 pad[0x34];
    u32 refs;
} CmTable;


s32 musicZoneNpcHandler(struct NpcContext *self, u16 msgArg, void *arg) {
    CmData *zone = ((CmNpc *)self)->data;
    s32 msg = msgArg;
    msg &= 0xFFFF;

    switch (msg) {
    case 1: {
        CmSrc *src;
        ((CmNpc *)self)->self = (void *)&zone->x;
        zone->src = (CmSrc *)arg;
        zone->x = ((CmSrc *)arg)->x;
        zone->y = ((CmSrc *)arg)->y;
        zone->z = ((CmSrc *)arg)->z;
        zone->playerInside = 0;
        zone->cooldownTimer = 0;
        zone->coolingDown = 0;
        zone->f0 = 0;
        src = zone->src;
        if (src->hasRef != 0) {
            s32 refIdx = (u16)*(u32 *)((u8 *)src + src->refOff + 0xA4);
            CmRef *ref = (CmRef *)RS64_DAT_ITEM(((CmTable *)gLevelDat.file)->refs, refIdx);
            zone->boxMinX = ref->x;
            zone->boxMinZ = ref->z;
            zone->boxMaxX = zone->boxMinX + ref->dx;
            zone->boxMaxZ = zone->boxMinZ + ref->dz;
            zone->hasRefBox = msg;
        } else {
            zone->hasRefBox = 0;
        }
        linkNpcIntoChain(gNpcCategoryHeads[0x1E], self);
        return 1;
    }
    case 3: {
        CmSrc *src = zone->src;
        s32 boolIdx = src->bool_idx;
        f32 dt = ((CmSrc *)arg)->dt;
        s32 countIdx;
        if (boolIdx == 0 || gObjectiveBooleans[boolIdx - 1] == src->bool_val) {
            countIdx = src->cnt_idx;
            if (countIdx == 0 || gObjectiveCounts[countIdx - 1] >= src->cnt_val) {
                if (tickMusicZone((TcData *)zone, dt) == 1) {
                    destroyNpcSlotByIndex(((CmNpc *)self)->slot);
                }
            }
        }
        return 1;
    }
    case 12:
        zone->playerInside = 0;
        zone->cooldownTimer = 0;
        zone->coolingDown = 0;
    case 2:
        break;
    default:
        return 1;
    }
    return 1;
}


void resetMusicZones(void) {
    slotDispatcherIter(gNpcCategoryHeads[0x1E], 12, NULL);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/music_zones", fake_func_800ECE04);

/* garbage words in the rodata alignment padding after the last literal */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x1043000B\n"
        ".word 0x00000000\n"
        ".word 0x0802A3CF\n"
        ".section .text\n");
#endif
