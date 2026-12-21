#ifndef MISSION_NPC_WINGMAN_H
#define MISSION_NPC_WINGMAN_H

#include "PR/ultratypes.h"
#include "factor5_list.h"
#include "player.h"

struct NpcContext;
struct MeshInstance;
struct CraftShadow;

/* The wingman's speech timers (npc + 0x68). Mode 0: hit by a non-player shot; mode 2: flying; mode 4: downed. */
typedef struct {
    f32 hitLineTime;
    f32 hitLineDelay;
    u8 pad8[4];
    u8 saidHurtLine;
    u8 padD[3];
    f32 flyingLineTime;
    u8 saidFlyingLine;
    u8 pad15[3];
    f32 downedLineTime;
    u8 saidDownedLine;
    u8 pad1D[0x13];
} WingSpeech;

typedef struct {
    union PlayerFrame frame;
    struct MeshInstance *mesh;
    u8 *rec;
    void *obj;
    struct CraftShadow *ctx;
    f32 radius;
    f32 scale;
    u16 slot48;
    u16 slot4A;
    u16 slot4C;
    u16 slot4E;
    u16 slot50;
    s8 outCount;
    u8 weaponMode;
    f32 crashTime;
    f32 groundOffset;
    u8 mode;
    u8 type;
    u8 barrel;
    u8 barrelB;
    f32 sparkTimer;
    f32 crashGroundY;
    WingSpeech speech;
    void *wingNodeA;
    void *wingNodeB;
    struct SndEmitter audio;
    f32 wingAngle;
    f32 wingPos;
    f32 wingRate;
    u8 audioOn;
    u8 audioVolume;
    u8 padF2[2];
    u8 skipHitSound;
} WmObj;

typedef struct {
    union PlayerFrame frame;              /* 0x00: pos, fwd, up, vel */
    struct MeshInstance *mesh;
    u8 *def;
    void *obj;
    struct CraftShadow *ctx;
    struct SndEmitter audio;
    u16 pitchBend;
    u8 audioOn;
    u8 state;
    u16 pad88;
    s16 kind;
    f32 radius;
    u16 slot90;
    u16 slot92;
    u16 slot94;
    u16 slot96;
    f32 spinAxis[3];
    f32 spinSpeed;
    /* Message 9 sub-kind 0 (tie_bomber only) starts a run of cue-type-9 drops from attach point "c",
       counted down in npcTieVariantTickAttachmentEffect. */
    f32 dropTimer;
    f32 dropInterval;
    f32 dropIntensity;
    f32 dropCueValue;
    s16 dropsLeft;
    u8 dropActive;
    u8 dropFixedVelocity;
    u8 crashDebris;
    s8 outCount;
} TvObj;

s32 npcWingmanUpdate(struct NpcContext *self, s32 action, void *arg);
struct UnkWingmanOwner;
s32 npcWingmanState2(struct UnkWingmanOwner *self);
s32 npcWingmanState3(struct UnkWingmanOwner *self);
s32 npcWingmanState4(struct UnkWingmanOwner *self);
s32 npcWingmanState5(struct UnkWingmanOwner *self);
s32 npcWingmanState6(struct UnkWingmanOwner *self);
s32 npcTieVariantUpdate(struct NpcContext *self, s32 action, void *arg);

#endif
