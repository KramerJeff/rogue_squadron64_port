#ifndef PLAYER_H
#define PLAYER_H

#include "PR/ultratypes.h"
#include "common_types.h"

#include "crafts.h"
#include "factor5_list.h"
#include "hob.h"

struct MeshInstance;

// A 4x3 transform: rows 0-2 are the basis, row 3 the position.
struct PlayerMtx {
    f32 m[4][3];
};

/* The craft's frame, 0x30 bytes: its position, forward and up axes and velocity. Functions that take a Mat4x3
 * (orthonormalizeFrame, buildMat34FromFrame, submitMeshInstanceIfVisible...) read it as four rows through m;
 * the HUD aim functions and the frame pointer that weapon NPCs keep read it as 12 floats through f. */
union PlayerFrame {
    struct PlayerFrameRows {
        Vec3f pos; /* 0x00 */
        Vec3f fwd; /* 0x0C */
        Vec3f up;  /* 0x18 */
        Vec3f vel; /* 0x24 */
    } v;
    Mat4x3 m;
    f32 f[12];
};

struct inner_player_struct {
    struct MeshInstance *object; /* 0x000 the craft's mesh instance */
    union PlayerFrame frame;          /* 0x004 */
    u16 triggerZoneList[0x40];        /* 0x034: 0xFFFF-terminated DAT trigger zone refs that target "ply" (parseDatEventTriggers) */
    u16 craftType;                    /* 0x0B4 */
    u16 npcSlot;                      /* 0x0B6 */
    s32 playerIndex;                  /* 0x0B8 */
    void *craftShadow;                /* 0x0BC */
    f32 currentHealth;                /* 0x0C0 */
    f32 maxHealth;                    /* 0x0C4 */
    f32 advancedShieldTimer;          /* 0x0C8 */
    f32 flightParams[0x23];           /* 0x0CC: [0..2] pitch/yaw/roll, [3]/[4] turn rates, [7] current speed, [8] target speed, [9]/[10] speed step up/down */
    u16 blaster_to_fire;              /* 0x158 */
    u16 pad15A;                       /* 0x15A */
    u32 fire_mode;                    /* 0x15C */
    f32 blasterTimers[0x03];          /* 0x160 */
    f32 blasterDamageMultiplier;      /* 0x16C */
    f32 unk170[0x02];                 /* 0x170 */
    u32 secondaryWeaponHud;           /* 0x178: secondary weapon */
    u32 unk17C;                       /* 0x17C */
    union PlayerFlagWord {            /* 0x180 */
        u32 word;
        struct {
            u16 flagsLow;
            u16 flags;
        };
    } stateFlags;
    f32 stateTimer;                   /* 0x184: timer */
    u32 unk188;                       /* 0x188 */
    f32 deathSpiralTimer;             /* 0x18C */
    u32 unk190;                       /* 0x190 */
    u32 unk194;                       /* 0x194 */
    f32 pushVelocity[3];              /* 0x198: pushback velocity */
    u32 groundNormals[(0x1BC - 0x1A4) / 4]; /* 0x1A4 */
    u8  groundNormalsValid;           /* 0x1BC */
    u8  unk1BD[3];                    /* 0x1BD */
    s32 rumbleHandle;                 /* 0x1C0 */
    s32 rumblePatternId;              /* 0x1C4 */
    s32 viewIndex;                    /* 0x1C8 */
    u16 npcChain;                     /* 0x1CC */
    u16 unk1CE;                       /* 0x1CE */
    u32 unk1D0[(0x208 - 0x1D0) / 4];  /* 0x1D0 */
    struct SndEmitter groundSoundNode;     /* 0x208 */
    u8  groundSoundActive;            /* 0x24C */
    u8  unk24D;                       /* 0x24D */
    u8  unk24E;                       /* 0x24E */
    u8  unk24F;                       /* 0x24F */
    struct PlayerMtx craftMatrix;     /* 0x250 */
    struct Struct3f craftAngles;      /* 0x280 */
    u16 unk28C;                       /* 0x28C */
    u16 cockpitNpcSlot;               /* 0x28E: NPC slot of the cockpit model (cockpitModelNpcHandler) */
    enum PlayerCraft vehicleId;       /* 0x290 */
    u32 unk294;                       /* 0x294 */
    u32 unk298;                       /* 0x298 */
}; // size 0x29C

struct player_struct {
    u8 isPresent;                     /* 0x000 */
    u8 unk001;                        /* 0x001 */
    u16 npcSlot;                      /* 0x002 */
    struct inner_player_struct inner; /* 0x004 */
}; // size 0x2A0

extern struct player_struct gPlayers[]; // 0x80137DB8

#endif
