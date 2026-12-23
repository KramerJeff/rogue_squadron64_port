#ifndef NPC_COMMON_H
#define NPC_COMMON_H

#include "PR/ultratypes.h"
#include "hob.h"

/* Structs shared by the NPC message handlers (each file used to carry its own copy). */

/* The argument block of the level-objective calls. */
struct ObjectiveCallArgs {
    s32 v[6];
};

struct Color4b {
    u8 r, g, b, a;
};

/* A mesh glow node: glow type, blink phase / progress, the matrix slot it follows and its colour. */
struct GlowNode {
    u8 glowType;
    u8 blinkPhase;
    s16 blinkProgress;
    u8 childCountOrEntry;
    u8 attachPoint;
    u8 matrixSlot;
    u8 unk07;
    struct GlowNode *children;
    void *drawLinkPrev;
    s16 relX;
    s16 relY;
    s16 relZ;
    u8 pad16[2];
    u16 spriteFlags;
    u16 textureId;
    u8 pad1C[8];
    f32 spriteAngle;
    f32 scaleX;
    f32 scaleY;
    s16 unk30;
    s16 unk32;
    struct Color4b color;
};

/* Position and the forward / up axes a banking craft is placed from. */
struct BankingBasis {
    f32 pos[3];  /* 0x00 */
    f32 fwd[3];  /* 0x0C */
    f32 up[3];   /* 0x18 */
};

struct CraftShadowQuad {
    u8 pad0[8];
    s32 tex;  /* 0x08 */
    u8 padC[8];
    s16 texT0; /* 0x14 */
    s16 texS0;
    s16 texT1; /* 0x18 */
    s16 texS1;
    s16 texT2; /* 0x1C */
    s16 texS2;
    s16 texT3; /* 0x20 */
    s16 texS3;
    u8 pad24[3];
    u8 alpha; /* 0x27 */
}; // size 0x28

/* The craft context main/craft_npc_spawning allocates for a flying or ground craft NPC. */
/* It is the craft's shadow render object (allocateCraftShadow, updateCraftShadow). */
struct CraftShadow {
    f32 sideOffset;    /* 0x000 */
    f32 forwardOffset; /* 0x004 */
    f32 halfWidth;     /* 0x008 */
    f32 halfLength;    /* 0x00C */
    f32 lightShift;    /* 0x010 */
    f32 fadeHeight;    /* 0x014 */
    f32 alphaScale;    /* 0x018 */
    s16 occlusionTestDelay; /* 0x01C */
    s16 fadeAlpha;     /* 0x01E */
    struct meshdef0_inner node; /* 0x020 */
    struct meshdef1 mesh;       /* 0x06C */
    struct facegroup faceGroup; /* 0x0C8 */
    struct CraftShadowQuad quads[4]; /* 0x0D8 */
    f32 grid[9][3];    /* 0x178 */
}; // size 0x1E4

#endif
