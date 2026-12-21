#ifndef MISSION_NPC_TANK_DROID_H
#define MISSION_NPC_TANK_DROID_H

#include "PR/ultratypes.h"
#include "factor5_list.h"
#include "player.h"

struct MeshInstance;
struct ActorObject;
struct meshdef0_inner;

struct TankDroid {
    union PlayerFrame frame;
    struct MeshInstance *mesh;
    u8 *tmpl;
    struct ActorObject *obj;
    struct meshdef0_inner *topNode;
    struct meshdef0_inner *barrelNode;
    u8 *topBone;
    u8 *barrelBone;
    f32 radius;
    f32 scale;
    f32 yaw;
    f32 pitch;
    f32 height;
    u16 slot60;
    u16 slot62;
    u16 slot64;
    u16 slot66;
    struct SndEmitter turretAudioNode;
    struct SndEmitter engineAudioNode;
    u8 turretAudio;
    u8 engineAudio;
    s8 outOfRange;
    u8 state;
    f32 turnSpeed;
    f32 recoilTimer;
    f32 recoilOffset;
};

s32 npcTankDroidUpdate(u8 *self, u16 action, u8 *data);

#endif
