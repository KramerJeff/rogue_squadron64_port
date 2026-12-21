// Resets the player structs at mission start: identity craft matrix (gPlayers[i].inner.craftMatrix, aliased by
// gPlayerCraftMatrices), cleared flags, player 0 marked present, and a set of mission-state bytes cleared.
// Entry point: initPlayerStructs.
#include "common.h"
#include "PR/ultratypes.h"
#include "PR/os_thread.h"
#include "common_types.h"

u8 gMissionFirstAttempt;
s32 gMissionDifficulty;
Vec3f gLevelCenter;
u8 gMissionPaused;
u32 D_main_bss_80137CF8;
s32 gDataManifestSlot;
s16 gHudHighResVariant;
u8 D_main_bss_80137D08[0xB0];

#include "player.h"

struct player_struct gPlayers[1];
u8 D_main_bss_80138058[4];
s16 gHighResTextureVariant;
s32 gObjectiveCounts[0x80];
s32 gUseActiveViewSlot;

#include "main/scene_slot_types.h"

struct CameraObject gPlayerViewCameras[1][6];
u8 gDebugFreeCameraActive;
u8 D_main_bss_80138839;
char gDebugPositionText[0x50];
u8 D_main_bss_80138890;
struct SceneViewSlot *gActiveViewSlot;
s32 gSceneViSetFlags;
u32 gFrameCounter;
u8 gObjectiveBooleans[0x80];
OSId gMainLoopWorkerId;
u8 D_main_bss_80138924;
u8 gPauseRequested;
u8 D_main_bss_80138926;
u8 D_main_bss_80138927;
s32 gSceneViClearFlags;
struct CameraObject gPlayerAuxCameras[1][4];
s32 gMissionLoopFrameCount;
struct SceneViewSlot gSceneViewSlots[1];

#include "main/player_struct_init.h"
#include "main/math_vec_trig.h"


void initPlayerStructs(void) {
    s32 i;

    for (i = 0; i < 1; i++) {
        setMat34Identity((void *)&gPlayers[i].inner.craftMatrix);
        gPlayers[i].isPresent = 0;
        gPlayers[i].inner.unk294 = 0;
        gPlayers[i].inner.unk298 = 0;
    }
    gPlayers[0].isPresent = 1;
    gMissionPaused = 0;
    D_main_bss_80138890 = 0;
    gPauseRequested = 0;
    gDebugFreeCameraActive = 0;
    D_main_bss_80138839 = 0;
    D_main_bss_80138927 = 0;
    D_main_bss_80138924 = 0;
}

INCLUDE_ASM("asm/nonmatchings/main/player_struct_init", fake_func_80055698);
