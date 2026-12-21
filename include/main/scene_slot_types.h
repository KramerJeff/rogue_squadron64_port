#ifndef MAIN_SCENE_SLOT_TYPES_H
#define MAIN_SCENE_SLOT_TYPES_H

#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "player.h"

/* A float triple, an array so that the vector helpers may read all three. */
struct Vec3fCopy {
    Vec3f f;
};

/* A vector with an integer view of its bits. */
union Vec3fBits {
    struct Vec3fCopy v;
    s32 bits[3];
};

/* Cleared as a float, but startLevelDatCamera stores its level.dat item name here. */
union CameraItemName {
    f32 f;
    char *name;
};

/* A camera object (main/effect_objects.c). A scene view slot points at the one its view follows
 * (SceneViewSlot.camera). */
struct CameraObject {
    /* 0x00 */ u16 flags; /* 0x10, 0x20, 0x80 tested by the player crafts */
    /* 0x02 */ u16 motionMode;
    /* 0x04 */ u16 viewMode; /* 2, 3 (cockpit), 4 */
    /* 0x06 */ u16 unk06;
    /* 0x08 */ s32 slotIndex;
    /* 0x0C */ s32 playerIndex;
    /* 0x10 */ struct Vec3fCopy pos; /* position */
    /* 0x1C */ struct Vec3fCopy angles;
    /* 0x28 */ struct PlayerMtx mtx; /* orientation and position (row 3, 0x4C) */
    /* 0x58 */ union Vec3fBits anchorOffset;
    /* 0x64 */ struct Vec3fCopy anchorOffsetBase;
    /* 0x70 */ void *anchorMtx;
    /* 0x74 */ void *targetMtx;
    /* 0x78 */ union Vec3fBits targetOffset;
    /* 0x84 */ struct Vec3fCopy targetOffsetBase;
    /* 0x90 */ struct Vec3fCopy *anglesSource;
    /* 0x94 */ f32 followDistance;
    /* 0x98 */ f32 speed;
    /* 0x9C */ f32 maxSpeed;
    /* 0xA0 */ f32 baseSpeed;
    /* 0xA4 */ f32 lastDt;
    /* 0xA8 */ f32 rollBlend;
    /* 0xAC */ f32 rollFollowScale;
    /* 0xB0 */ f32 unkB0;
    /* 0xB4 */ f32 occludedTime;
    /* 0xB8 */ f32 minGroundClearance;
    /* 0xBC */ struct CameraObject *transitionFrom;
    /* 0xC0 */ struct CameraObject *transitionTo;
    /* 0xC4 */ f32 transitionTime;
    /* 0xC8 */ f32 transitionDuration;
    /* 0xCC */ f32 transitionDelay;
    /* 0xD0 */ f32 lookYaw;
    /* 0xD4 */ f32 lookYawLimit;
    /* 0xD8 */ f32 orbitYawSpeed;
    /* 0xDC */ f32 followDistanceRate;
    /* 0xE0 */ f32 lookPitch;
    /* 0xE4 */ f32 lookPitchMin;
    /* 0xE8 */ f32 lookPitchMax;
    /* 0xEC */ f32 timer;
    /* 0xF0 */ union CameraItemName itemName;
    /* 0xF4 */ u16 npcSlot;
    /* 0xF6 */ u16 unkF6;
}; // size = 0xF8

/* The camera block that setupCameraMatrices reads (struct CameraSetup in display_list_builder.c). */
struct SceneViewCamera {
    /* 0x00 */ struct meshdef0 *scene; /* the mesh list drawn */
    /* 0x04 */ void *lights;           /* struct LevelLight * */
    /* 0x08 */ void *lateList;         /* subtitle lists drawn after / before the scene, cleared around passes */
    /* 0x0C */ void *earlyList;
    /* 0x10 */ s32 width;              /* viewport, from the boot config screen size */
    /* 0x14 */ s32 height;
    /* 0x18 */ s32 centerX;
    /* 0x1C */ s32 centerY;
    /* 0x20 */ f32 fov;                /* degrees */
    /* 0x24 */ f32 nearPlane;
    /* 0x28 */ f32 farPlane;
    /* 0x2C */ struct PlayerMtx mtx;
}; // size = 0x5C

/* One player view (scene / camera) slot, set up by initSceneViewSlots and rendered by
 * renderSceneViewSlots. The game has one (loops run i < 1; the next symbol is at 0x80138E60). Bytes
 * 0x9C-0x144 are the slot's own mesh node, which runMissionLoop links at the head of the scene list
 * each frame. */
struct SceneViewSlot {
    /* 0x000 */ u8 active; /* nonzero: the slot is rendered; slot 0 holds the mode initSceneViewSlots gets */
    /* 0x001 */ u8 pad001[3];
    /* 0x004 */ struct CameraObject *camera; /* the camera the view follows */
    /* 0x008 */ struct SceneViewCamera cam;
    /* 0x064 */ struct meshdef0 *layers[5]; /* render-pass lists swapped into scene by renderSceneViewSlots */
    /* 0x078 */ u8 *bufCursor;           /* reset to buf each frame */
    /* 0x07C */ u8 buf[0x20];
    /* 0x09C */ struct meshdef0_inner mesh; /* this slot's own scene node (matrix from the camera's frame) */
    /* 0x0E8 */ struct meshdef1 meshdef1;   /* its mesh, pointed to by mesh.meshdef1_pointer */
}; // size = 0x144

/* One entry of gPlayerCraftMatrices: the player matrix at its head (gPlayers[i].inner.craftMatrix, 0x254 bytes into gPlayers[i]); the
 * entries are 0x2A0 bytes apart. */
struct ScenePlayerMtxSlot {
    struct PlayerMtx mtx;
    u8 pad30[sizeof(struct player_struct) - sizeof(struct PlayerMtx)];
};

#endif
