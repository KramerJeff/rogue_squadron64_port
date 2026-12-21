#ifndef CINEMATIC_CUTSCENE_PLAYER_H
#define CINEMATIC_CUTSCENE_PLAYER_H

#include "PR/ultratypes.h"
#include "common_types.h"

#include "hob.h"
#include "hud.h"
#include "npc_common.h"

struct CutsceneEvent {
    u32 sub_type; /* 0x00: event type (0 speech, 1/2 song start/stop, 3 sfx, 4 camera switch, 5 effect, ...) */
    u32 frame;    /* 0x04: frame the event fires at (the list is sorted by it) */
    u32 param0;   /* 0x08: event arguments; the meaning depends on sub_type */
    u32 param1;   /* 0x0C */
    u32 param2;   /* 0x10 */
    u32 param3;   /* 0x14 */
}; // size = 0x18

struct CutsceneCameraTracks {
    u32 tracks[8]; /* 0x00: key track indices: x, y, z, axis x/y/z, angle, view */
}; // size = 0x20

struct CutsceneObjectDef {
    char name[28];  /* 0x00: object or asset name */
    u32 flags;      /* 0x1C: low byte: 0x80 has a HOB, 0x40 animated tracks, low 6 bits parent (0x3F root) */
    u32 tracks[11]; /* 0x20: key track indices (or raw floats): x, y, z, scale, axis x/y/z, angle, offset x/y/z */
}; // size = 0x4C

struct cuts_file_constant {
    char filename[64];                  /* 0x0000 */
    u32 unk0040;                        /* 0x0040 */
    u32 frameCount;                     /* 0x0044: length in frames */
    u16 unk0048;                        /* 0x0048 */
    u16 entryCount;                     /* 0x004A */
    u16 unk004C;                        /* 0x004C */
    u16 eventCount;                     /* 0x004E */
    f32 duration;                       /* 0x0050: seconds */
    f32 framesPerSecond;                /* 0x0054 */
    struct CutsceneEvent events[200];  /* 0x0058 */
    struct CutsceneCameraTracks cameras[6];   /* 0x1318: camera track sets, switched by event 4 */
    struct CutsceneObjectDef entries[60];  /* 0x13D8: scene objects */
    u32 keyCount; /* 0x25A8: number of track keys (CinematicTrackKey) that follow */
}; // size = 0x25AC

enum CutsceneType {
    CUTSCENE_INTRO     /* 0x0 */,
    CUTSCENE_EXTRO     /* 0x1 */,
    CUTSCENE_SPECIAL   /* 0x2 */,
    NUM_CUTSCENE_TYPES /* 0x3 */,
};

// gCutsceneEffectSlots: a timed effect (1 explosion sprites, 2 debris, 3 smoke, 4 falling missile, 5 missile spawner).
struct CutsceneEffectSlot {
    u16   type;               /* 0x00: 0 free */
    u16   param;              /* 0x02: type 1 spawn chance 1/param; type 4 stage */
    Vec3f pos;                /* 0x04 */
    Vec3f spread;             /* 0x10: random position spread (type 3: [0] is the puff timer) */
    f32   size;               /* 0x1C: explosion sprite size */
    f32   sizeSpread;         /* 0x20 */
    f32   timeLeft;           /* 0x24: seconds; the slot frees itself at 0 */
    f32   timer;              /* 0x28 */
    UNIDENTIFIED_TYPE *missile; /* 0x2C: "i_missile" instance (type 4) */
}; // size 0x30

// gCutsceneEntries: runtime state of each CutsceneObjectDef scene object of the loaded cutscene.
struct CutsceneEntry {
    u8  disabled;   /* 0x000: set by event 7, cleared by event 6; not drawn, silent */
    u8  nameEnd;    /* 0x001: index of the last name character before a numeric "_NN" suffix */
    u8  assetIndex; /* 0x002: index into gCutsceneAssetPaths */
    u8  assetFlags; /* 0x003: low byte of gCutsceneAssetPaths[].flags */
    void *nodeNext;   /* 0x004: scene node (CutsceneSceneNode) of an entry without a HOB */
    void *nodePrev;   /* 0x008 */
    void *nodeParent; /* 0x00C */
    void *nodeChild;  /* 0x010 */
    void *unk014;     /* 0x014 */
    f32 unk018[2];    /* 0x018 */
    Mat4x3 matrix;  /* 0x020: local transform of an entry without a HOB */
    UNIDENTIFIED_TYPE *hob;          /* 0x050: the object instance (HOB or named mesh) */
    UNIDENTIFIED_TYPE *meshInstance; /* 0x054: set when the asset is a named mesh instance (flag 0x10) */
    u32 animSlot;   /* 0x058: model animation slot, 0xFFFF for none (lw/sw) */
    u32 animChannel; /* 0x05C */
    UNIDENTIFIED_TYPE *craftModel; /* 0x060: allocAndSetupModelInstance (flag 1), env map and engine flicker */
    f32 scale;      /* 0x064 */
    f32 animSpeed;  /* 0x068: animation cycles per unit of cutscene time (5.0; event 13) */
    UNIDENTIFIED_TYPE *shadow; /* 0x06C: allocateCraftShadow (flag 4) */
    Vec3f  pos;     /* 0x070: world position */
    Vec3f  prevPos; /* 0x07C: last frame's position (sound velocity) */
    Mat4x3 worldMatrix; /* 0x088 */
    u16 emitterSlot; /* 0x0B8: NPC reference to its particle emitter, 0xFFFF for none */
    u16 unk0BA; /* 0x0BA */
    struct SndEmitter emitter; /* 0x0BC */
    u8  soundVolume; /* 0x100 */
    u8  unk101[3];   /* 0x101 */
    struct GlowNode glow; /* 0x104 */
}; // size 0x13C

struct CinematicListNode;

void   cinematicLoopBody(u16, u8, u8);
void   setupCutsceneLevel(u32, u8);
void   renderCutsceneNpcs(struct CinematicListNode**, u8);
void   tickEndingCutscene(u32, f32);
struct cuts_file_constant *load_cutscene(u8, u8);
void   spawnCutsceneObjectsFromList(struct cuts_file_constant*, u8, u8);
void   initCutsceneAudioChannels(struct cuts_file_constant*);
void   initCutsceneScene(struct cuts_file_constant*);
void   tickCutsceneWingMoves(f32);
void   processCutsceneActions(struct cuts_file_constant*, u8);
f32    tickLogoCutscene(u32);
void   playEndingCutscene(u8*, u8);
u8     shouldShowCutsceneForLevelStage(u8, u8);
char  *getAssetNameForNpcType(u8);
Vec3f *getCutsceneCameraPos(void);
void   cuts_0058_bubble_sort(struct cuts_file_constant*);
void   noopHandler_800AEB30(struct cuts_file_constant*);
void   freeCutsceneResources(void);
void   resetCutsceneWingMoves(void);
void   updateCutsceneEntryEmitters(struct cuts_file_constant*, f32);
void   clearCutsceneEffectSlots(void);
void   insertCutsceneEffectSlot(struct CutsceneEffectSlot*);
u16    lookupCutsceneIdMapping(s32);
void   destroyAllNpcsInSlotChain(s32);
void   loadYwingCockpit(u8, u8);
void   cinematicShutdownAudioAndAssets(void);
s32    bytesDiffer(u8 *arg0, u8 *arg1, u32 arg2);
f32    cinematicComputeDt(void);
s32    isCutsceneFadeOutStarted(void);
void   removeCutsceneFadeOut(struct UiLookupTable*, void*);
f32    getCutsceneFadeVolume(void);

#endif