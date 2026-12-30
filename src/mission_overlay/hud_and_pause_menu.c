// The in-mission HUD and the pause menu. spawnHudNpc creates one NPC whose handler, handleHUD, owns a 0xF80-byte
// context (local view struct HudState; hud.h's HudContext): the lives count, health indicator, secondary
// weapon count/symbol/ring, radar outline and player id elements, the cockpit display parts, the screen-wipe fade
// and the pause screen. Messages: 1 build, 2 free, 3 update (updatePauseMenu runs the pause state machine and
// input), 4 link into the render lists (drawPauseMenu lays out the menu and the rotating medal), 5 start the fade
// (startHudScreenFade), 12 reset the lives display (resetHudLivesAndRadar).
#include "common.h"

#include "PR/gu.h"

#include "game_settings.h"
#include "levels.h"
#include "mission_state.h"
#include "player.h"
#include "main/scene_slots.h"
#include "secondary_weapons.h"

#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"

#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/asset_dma_manifest.h"
#include "main/string_utils.h"
#include "main/display_list_builder.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/resource_tracking.h"
#include "main/asset_subchunk_loading.h"
#include "main/text_files.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/speech_playback.h"
#include "main/level_config.h"
#include "main/craft_npc_spawning.h"
#include "main/game_settings_save.h"
#include "main/musyx_synth.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/mission_flow.h"
#include "mission_overlay/hud_and_pause_menu.h"
#include "mission_overlay/radar_display.h"
#include "mission_overlay/hud_targeting.h"

u16 gHudNpcSlot;
u16 bss_pad0_0C0390;
u32 bss_pad1_0C0390;
struct rgba gHudFadeColor;
f32 gHudOpacity;

struct PauseMenuEntry {
    /* 0x0 */ u16 flags;
    /* 0x2 */ s16 action;
    /* 0x4 */ s16 arg;
}; // size = 0x6

struct PauseLightNode {
    struct PauseLightNode *next;
    struct PauseLightNode *prev;
    u8 type;
    u8 pad09[3];
    u32 pad0C[3];
    Vec3f dir;
    Vec3f color;
    f32 range;
    u32 pad34[9];
};

struct PauseLight {
    struct PauseLightNode first;
    struct PauseLightNode second;
};

char *gPlayerCraftAssetPaths[9] = {
    "ov/ov_xwing",
    "ov/ov_ywing",
    "ov/ov_awing",
    "ov/ov_vwing",
    "ov/ov_spdr",
    "ov/ov_falcon",
    "ov/ov_intercept",
    "ov/ov_t16",
    "ov/ov_koelsch",
};
char *gSecondaryWeaponAssetPaths[4] = {
    "missl",
    "clust",
    "torp",
    "bomb",
};
struct rgba secondaryWeaponRingColors[3] = { { 0x23, 0xBA, 0x1F, 0xFF }, { 0xD1, 0xB8, 0x07, 0xFF }, { 0xF3, 0x20, 0x01, 0xFF } };
struct rgba secondaryWeaponSymbolColors[3] = { { 0x3C, 0xDE, 0x1F, 0xFF }, { 0xFF, 0xFF, 0x4A, 0xFF }, { 0xFE, 0x47, 0x3D, 0xFF } };
// One table of 6 entries at 0x80109CFC; updateHudHealthIndicator blends entry [n] into [n + 1]:
//   [0]     advanced shield (blends into [1], full-health green)
//   [1..3]  standard health, indexed by (1 - health) * 4, so [1 + 0..2] (reads up to [4])
//   [3]     critical health (health < 0.25; reads [3] and [4])
struct healthIndicatorColors advancedShieldColors[6] = {
    { { 0x50, 0x5A, 0xFE, 0xFF }, { 0x50, 0x5A, 0xFE, 0xFF } },
    { { 0x4F, 0xD9, 0x26, 0xFF }, { 0x4F, 0xD9, 0x26, 0xFF } },
    { { 0xFF, 0xFF, 0x00, 0xFF }, { 0x4F, 0xD9, 0x26, 0xFF } },
    { { 0xFF, 0x80, 0x00, 0xFF }, { 0xFF, 0xFF, 0x00, 0xFF } },
    { { 0xEA, 0x00, 0x00, 0xFF }, { 0xFF, 0x80, 0x00, 0xFF } },
    { { 0xEA, 0x00, 0x00, 0xFF }, { 0xEA, 0x00, 0x00, 0xFF } },
};
u8 missionObjectiveTextIds[0x15][4] = {
    { 0x43, 0x44, 0x45, 0x46 },
    { 0x47, 0x00, 0x00, 0x00 },
    { 0x48, 0x49, 0x00, 0x00 },
    { 0x4A, 0x4B, 0x4C, 0x4D },
    { 0x4E, 0x4F, 0x50, 0x00 },
    { 0x51, 0x52, 0x53, 0x00 },
    { 0x54, 0x55, 0x56, 0x00 },
    { 0x57, 0x58, 0x59, 0x00 },
    { 0x5A, 0x5B, 0x00, 0x00 },
    { 0x5C, 0x5D, 0x00, 0x00 },
    { 0x5E, 0x5F, 0x00, 0x00 },
    { 0x60, 0x61, 0x62, 0x63 },
    { 0x64, 0x65, 0x00, 0x00 },
    { 0x67, 0x66, 0x00, 0x00 },
    { 0x68, 0x69, 0x6A, 0x6B },
    { 0x6C, 0x6D, 0x00, 0x00 },
    { 0x6E, 0x00, 0x00, 0x00 },
    { 0x6F, 0x70, 0x00, 0x00 },
    { 0x72, 0x73, 0x74, 0x00 },
    { 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x00 },
};
u32 D_mission_overlay_80109D7C = 0x00000000;
u8 missionObjectiveSpeechIds[84] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0xFF, 0xFF, 0xFF,
    0x05, 0x06, 0xFF, 0xFF, 0x07, 0x08, 0x09, 0x0A,
    0x0B, 0x0C, 0x0D, 0xFF, 0x0E, 0x0F, 0x10, 0xFF,
    0x11, 0x12, 0x13, 0xFF, 0x14, 0x15, 0x16, 0xFF,
    0x17, 0x18, 0xFF, 0xFF, 0x19, 0x1A, 0xFF, 0xFF,
    0x1B, 0x1C, 0xFF, 0xFF, 0x1D, 0x1E, 0x1F, 0x20,
    0x21, 0x22, 0xFF, 0xFF, 0x24, 0x23, 0xFF, 0xFF,
    0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF,
};
#define PAUSE_ENHANCEMENTS 4
struct PauseMenuEntry pauseMenuMissionObjectives[14] = {
    { 0x2000, 36, 0 },
    { 0x1000, 2, 0 },
    { 0x2010, 0, 0 },
    { 0x2010, 1, 0 },
    { 0x2010, 2, 0 },
    { 0x2010, 3, 0 },
    { 0x8000, 32, 0 },
    { 0x1000, 2, 0 },
    { 0x4041, 33, 0 },
    { 0x4021, 34, 3 },
    { 0x4021, 46, 1 },
    { 0x4021, 47, 2 },
    { 0x4021, 0, PAUSE_ENHANCEMENTS },
    { 0xFFFF, 0, 0 },
};
struct PauseMenuEntry pauseMenuGameSettings[11] = {
    { 0x2000, 46, 0 },
    { 0x1000, 2, 0 },
    { 0x4005, 37, 1 },
    { 0x4005, 38, 0 },
    { 0x4105, 40, 5 },
    { 0x4005, 39, 7 },
    { 0x4005, 43, 3 },
    { 0x4005, 42, 4 },
    { 0x1000, 1, 0 },
    { 0x4021, 57, 0 },
    { 0xFFFF, 0, 0 },
};
struct PauseMenuEntry pauseMenuAudioSettings[22] = {
    { 0x2000, 47, 0 },
    { 0x1000, 2, 0 },
    { 0x4201, 51, 0 },
    { 0x4400, 0, 0 },
    { 0x4800, 0, 0 },
    { 0x4800, 0, 1 },
    { 0x1000, 1, 0 },
    { 0x4201, 52, 1 },
    { 0x4400, 1, 0 },
    { 0x4800, 1, 0 },
    { 0x4800, 1, 1 },
    { 0x1000, 1, 0 },
    { 0x4201, 53, 2 },
    { 0x4400, 2, 0 },
    { 0x4800, 2, 0 },
    { 0x4800, 2, 1 },
    { 0x1000, 1, 0 },
    { 0x4109, 41, 4 },
    { 0x4109, 56, 7 },
    { 0x1000, 1, 0 },
    { 0x4021, 57, 0 },
    { 0xFFFF, 0, 0 },
};
struct PauseMenuEntry pauseMenuAbortLevel[9] = {
    { 0x1000, 12, 0 },
    { 0x8000, 34, 0 },
    { 0x1000, 4, 0 },
    { 0x2000, 48, 0 },
    { 0x1000, 2, 0 },
    { 0x4081, 49, 0 },
    { 0x1000, -2, 0 },
    { 0x4021, 50, 0 },
    { 0xFFFF, 0, 0 },
};
struct PauseLight gPauseMedalLights = {
    { &gPauseMedalLights.second, 0, 1, { 0 }, { 0, 0, 0 }, { 0.0f, 0.0f, 1.0f }, { 0.25f, 0.25f, 0.25f }, 0.0f, { 0 } },
    { 0, &gPauseMedalLights.first, 1, { 0 }, { 0, 0, 0 }, { -0.5f, 0.5f, 4.0f }, { 1.0f, 1.0f, 1.0f }, 10.0f, { 0 } },
};
u32 D_mission_overlay_80109FD4[3] = { 0x00403021, 0x0C008DB5, 0x00000000 };


typedef struct {
    s16 x;
    s16 y;
    s16 z;
    s16 w;
} HudPt;

void initCockpitPartFace(u8 *part, u8 **nodePtr, s32 flag) {
    HudPt *verts;
    u32 corner;
    u32 i;
    s32 flags;

    ((struct meshdef1 *)*nodePtr)->flags &= ~8;
    ((struct meshdef1 *)*nodePtr)->flags |= 0x20000;
    *(s32 *)(part + 0x20) = 0xC;
    *(s32 *)(part + 0x24) = 0x0A0C9005;
    *(s32 *)(part + 0x28) = 0;
    verts = (HudPt *)((struct meshdef1 *)*nodePtr)->vertex_pointers[0];

    corner = 0;
    for (i = 1; i < 4; i++) {
        if (verts[i].x <= verts[corner].x && verts[i].y <= verts[corner].y) {
            corner = i;
        }
    }
    *(u16 *)(part + 0x2C) = corner;

    corner = 0;
    for (i = 1; i < 4; i++) {
        if (verts[i].x >= verts[corner].x && verts[i].y <= verts[corner].y) {
            corner = i;
        }
    }
    *(u16 *)(part + 0x2E) = corner;

    corner = 0;
    for (i = 1; i < 4; i++) {
        if (verts[i].x >= verts[corner].x && verts[i].y >= verts[corner].y) {
            corner = i;
        }
    }
    *(u16 *)(part + 0x30) = corner;

    corner = 0;
    for (i = 1; i < 4; i++) {
        if (verts[i].x <= verts[corner].x && verts[i].y >= verts[corner].y) {
            corner = i;
        }
    }
    flags = *(s32 *)(part + 0x20);
    *(u16 *)(part + 0x32) = corner;
    *(u16 *)(part + 0x34) = 0;
    *(u16 *)(part + 0x36) = 0;
    *(u16 *)(part + 0x38) = 0;
    *(u16 *)(part + 0x3A) = 0x1000;
    *(u16 *)(part + 0x3C) = 0x1000;
    *(u16 *)(part + 0x3E) = 0x1000;
    *(u16 *)(part + 0x40) = 0x1000;
    *(u16 *)(part + 0x42) = 0;
    *(s32 *)(part + 0x20) = flags | 0x180;
    if (flag & 0xFF) {
        *(s32 *)(part + 0x20) = flags | 0x182;
    }
    ((struct meshdef1 *)*nodePtr)->facegroup_pointer->face_offset = (struct face *)(part + 0x20);
}


/*
 * A HUD text/sprite element (hud.h's struct ui_element, 0x30 bytes). The menu code links them through 0x00 as the
 * forward link and 0x04 as the back link, the reverse of hud.h's prev/next names, so this view names them by use.
 */
struct PauseMenuElem {
    /* 0x00 */ struct PauseMenuElem *next;
    /* 0x04 */ struct PauseMenuElem *prev;
    /* 0x08 */ u16 count;
    /* 0x0A */ u16 unk0A;
    /* 0x0C */ u16 *texIds;
    /* 0x10 */ struct xy_offset *xy;
    /* 0x14 */ u32 flags;
    /* 0x18 */ f32 xpos;
    /* 0x1C */ f32 ypos;
    /* 0x20 */ f32 zpos;
    /* 0x24 */ f32 xscale;
    /* 0x28 */ f32 yscale;
    /* 0x2C */ struct rgba rgba;
}; // size = 0x30

/* Render context handed to handleHUD (message 4) and on to the pause menu. */
struct PauseRenderTarget {
    /* 0x00 */ void *pad00;
    /* 0x04 */ void *unk04;
    /* 0x08 */ struct PauseMenuElem *uiHead;
    /* 0x0C */ void *pad0C;
    /* 0x10 */ s32 width;
    /* 0x14 */ s32 height;
    /* 0x18 */ u8 pad18[0xC];
    /* 0x24 */ f32 depth;
};

struct PauseRenderCtx {
    /* 0x00 */ struct PauseRenderTarget *ui;
    void *pad04[2];
    /* 0x0C */ struct meshdef0_inner **meshList;
    /* 0x10 */ struct meshdef0_inner **overlayList;
};

/* One of the seven cockpit display parts (HUD + 0xD84, stride 0x48); see initCockpitPartFace. */
struct CockpitPartView {
    u8 pad00[0x20];
    u32 faceFlags;
    u8 pad24[4];
    s32 materialIndex;
    u8 pad2C[0x18];
    struct rgba color;
};

/*
 * The HUD object (hud.h's struct HudContext, 0xF80 bytes), as handleHUD uses it. Several hud.h fields have
 * the wrong type or are buried in rest01/rest02, so this is a local view with hud.h's names where they agree.
 */
#define HUD_STATE_HEAD \
    u16 texIds[0xC]; \
    u16 fontTexIds[0x10]; \
    u16 barTexIds[2]; \
    struct PauseMenuElem elems[9]; \
    struct xy_offset countXy[2]; \
    struct xy_offset radarXy[4]; \
    struct rgba colors[9]; \
    u16 livesCountTimer; \
    u16 unk22A; \
    struct meshdef0_inner *radarMesh; \
    struct Radar *radar; \
    s32 player; \
    f32 lowHealthFlashPhase; \
    f32 damageFlashTimer; \
    f32 playerHealthPercentage; \
    f32 unk244; \
    f32 fadeRate; \
    f32 fade; \
    struct MeshInstance *medal; \
    void *medalModel; \
    u8 dimState;

struct HudStateHead {
    HUD_STATE_HEAD
};

/* The rotating medal model shown on the pause screen (HUD + 0x250). */
struct PauseMedalObj {
    /* 0x00 */ u8 pad00[offsetof(struct MeshInstance, meshdef0)];
    /* 0x0C */ struct meshdef0_inner mesh;
};

/* HUD + 0x254 points at this model's pointer; +0x10 is its light. */
struct PauseMedalModel {
    /* 0x00 */ u8 pad00[offsetof(struct meshdef1, unk10)];
    /* 0x10 */ void *light;
};

struct PauseScreenHud {
    /* 0x000 */ u8 pad000[0x38];
    /* 0x038 */ u16 barTexId; // hud_texture_ids[0x1C]
    /* 0x03A */ u8 pad03A[offsetof(struct HudStateHead, player) - 0x3A];
    /* 0x234 */ s32 player;
    /* 0x238 */ u8 pad238[offsetof(struct HudStateHead, medal) - offsetof(struct HudStateHead, player) - sizeof(s32)];
    /* 0x250 */ struct PauseMedalObj *medal;
    /* 0x254 */ struct PauseMedalModel **medalModel;
    /* 0x258 */ u8 dimState;
    /* 0x25C */ f32 dimFade;
    /* 0x260 */ f32 dimPhase;
    /* 0x264 */ struct PauseMenuElem menu_elements[16];
    /* 0x564 */ u16 menu_texture_ids[0x12C];
    /* 0x7BC */ u16 savedPressOnlyMasks[4];
    /* 0x7C4 */ u8 objectiveSpeechIdx;
    /* 0x7C5 */ u8 objectiveSpoken;
    /* 0x7C6 */ struct xy_offset menu_xy[0x12C];
    /* 0xC76 */ u8 padC76[2];
    struct {
        /* 0xC78 */ struct meshdef0_inner *next_meshdef0_pointer;
        /* 0xC7C */ struct meshdef0_inner *prev_meshdef0_pointer;
        /* 0xC80 */ void *unknown_meshdef0_pointer0;
        /* 0xC84 */ void *unknown_meshdef0_pointer1;
        /* 0xC88 */ struct meshdef1 *meshdef1_pointer;
        /* 0xC8C */ u32 unk14;
        /* 0xC90 */ u32 unk18;
        /* 0xC94 */ Mat4x3 mtx;
    } mini_meshdef0;
    /* 0xCC4 */ struct meshdef1 mini_meshdef1;
    struct {
        /* 0xD20 */ void *next_facegroup;
        /* 0xD24 */ void *prev_facegroup;
        /* 0xD28 */ void *face_offset;
        /* 0xD2C */ u32 face_count;
    } facegroup;
    struct {
        /* 0xD30 */ u32 flags;
        /* 0xD34 */ u32 stuffed_data;
        /* 0xD38 */ u32 material_index;
        /* 0xD3C */ u16 vertex_indices[4];
        /* 0xD44 */ struct rgba vertex_colors;
    } face;
    /* 0xD48 */ struct {
        s16 x;
        s16 y;
        s16 z;
        s16 padding;
    } vertices[4];
    /* 0xD68 */ s16 current_entry;
    /* 0xD6A */ u8 current_menu;
    /* 0xD6B */ u8 inputLatch;
    /* 0xD6C */ u8 saveDelay;
    /* 0xD70 */ f32 text_highlight_timer;
    /* 0xD74 */ f32 medal_timer;
    /* 0xD78 */ f32 repeatTimer;
    /* 0xD7C */ f32 unkD7C;
    /* 0xD80 */ f32 objective_highlight_countdown;
};


struct HudState {
    HUD_STATE_HEAD
    u8 pad259[offsetof(struct PauseScreenHud, objective_highlight_countdown) + sizeof(f32) - offsetof(struct HudStateHead, dimState) - 1];
    /* 0xD84 */ struct CockpitPartView cockpit[7];
    /* 0xF7C */ u8 hasCockpit;
    /* 0xF7D */ u8 secondaryWeaponType;
    /* 0xF7E */ u8 secondaryWeaponLevel;
    /* 0xF7F */ u8 unkF7F;
}; // size = 0xF80


void updateHudHealthIndicator(struct HudContext *hudContext, f32 dt) {
    struct HudState *hud = (struct HudState *)hudContext;
    f32 pulse;
    f32 health;
    f32 shieldTimer;
    f32 blend;
    f32 flashPhase;
    f32 flashPulse;
    s32 band;
    struct healthIndicatorColors *colors;

    health = getPlayerHealthPercentage(hud->player);
    if (health < 0.25f) {
        blend = (0.25f - health) * 4.0f;
        colors = &advancedShieldColors[3];
    } else {
        shieldTimer = gPlayers[hud->player].inner.advancedShieldTimer;
        if (shieldTimer > 0.0f) {
            colors = &advancedShieldColors[0];
            hud->playerHealthPercentage = health;
            blend = 1.0f - shieldTimer;
        } else {
            blend = (1.0f - health) * 4.0f;
            band = (s32) blend;
            colors = &advancedShieldColors[1 + band];
            blend -= (f32) band;
        }
    }
    if (health < hud->playerHealthPercentage) {
        hud->damageFlashTimer = 1.0f;
    }
    hud->playerHealthPercentage = health;
    hud->colors[2].r = colors->upper.r + ((colors[1].upper.r - colors->upper.r) * blend);
    hud->colors[2].g = colors->upper.g + ((colors[1].upper.g - colors->upper.g) * blend);
    hud->colors[2].b = colors->upper.b + ((colors[1].upper.b - colors->upper.b) * blend);
    hud->colors[2].a = 0xB9;
    hud->colors[3].r = colors->lower.r + ((colors[1].lower.r - colors->lower.r) * blend);
    hud->colors[3].g = colors->lower.g + ((colors[1].lower.g - colors->lower.g) * blend);
    hud->colors[3].b = colors->lower.b + ((colors[1].lower.b - colors->lower.b) * blend);
    hud->colors[3].a = 0x5C;
    if (health < 0.25f) {
        pulse = (cosf(2.0f * (hud->lowHealthFlashPhase * 3.1415927f)) + 1.0f) * 0.5f;
        hud->colors[2].a *= pulse;
        blend = (2.0f * blend) * dt;
        hud->lowHealthFlashPhase += (blend) + dt;
    }
    if (hud->damageFlashTimer > 0.0f) {
        blend = (sinf((2.0f * (2.0f * hud->damageFlashTimer * 3.1415927f)) - 1.5707964f) + 1.0f) * 0.5f;
        hud->colors[2].r += (0xFF - hud->colors[2].r) * blend;
        hud->colors[2].g += (0xFF - hud->colors[2].g) * blend;
        hud->colors[2].b += (0xFF - hud->colors[2].b) * blend;
        flashPhase = (2.0f * hud->damageFlashTimer);
        flashPulse = (cosf(2.0f * (flashPhase * 3.1415927f)) + 1.0f);
        hud->colors[2].a *= (flashPulse * 0.5f);
        hud->damageFlashTimer -= dt;
        if (hud->damageFlashTimer < 0.0f) {
            hud->damageFlashTimer = 0.0f;
        }
    }
}

void setHudSecondaryWeaponInfo(struct HudContext *hudContext) {
    struct HudState *hud = (struct HudState *)hudContext;
    u8 secondaryWeaponLevel;
    u8 secondaryWeaponType;

    switch (gMissionState.secondaryWeapon) {
    case SECONDARY_WEAPON_MISSLES:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_MISSLE;
        secondaryWeaponLevel = (gGameSettings.unlockAndSettingsFlags[0] >> GAME_SETTINGS_ADVANCED_MISSILES) & 1;
        break;
    case SECONDARY_WEAPON_SEEKER_MISSILES:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_MISSLE;
        secondaryWeaponLevel = SECONDARY_WEAPON_LEVEL_SEEKER;
        break;
    case SECONDARY_WEAPON_CLUSTER_MISSILES:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_CLUSTER_MISSLE;
        secondaryWeaponLevel = (gGameSettings.unlockAndSettingsFlags[0] >> GAME_SETTINGS_SEEKER_CLUSTER_MISSILES) & 1;
        break;
    case SECONDARY_WEAPON_SEEKER_CLUSTER_MISSILES:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_CLUSTER_MISSLE;
        secondaryWeaponLevel = SECONDARY_WEAPON_LEVEL_SEEKER;
        break;
    case SECONDARY_WEAPON_PROTON_TORPEDOS:
        secondaryWeaponType = SECONDARY_WEAPON_TYPE_TORPEDO;
        if (!ADVANCED_TORPEDOS_UNLOCKED) {
            secondaryWeaponLevel = ((gGameSettings.unlockAndSettingsFlags[0] & GAME_SETTING_MASK(GAME_SETTINGS_SEEKER_TORPEDOS)) != 0) * 2;
        } else {
            secondaryWeaponLevel = SECONDARY_WEAPON_LEVEL_ADVANCED;
        }
        break;
    case SECONDARY_WEAPON_SEEKER_TORPEDOS:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_TORPEDO;
        secondaryWeaponLevel = SECONDARY_WEAPON_LEVEL_SEEKER;
        break;
    case SECONDARY_WEAPON_BOMBS:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_BOMB;
        secondaryWeaponLevel = (gGameSettings.unlockAndSettingsFlags[0] >> GAME_SETTINGS_ADVANCED_BOMBS) & 1;
        break;
    default:
        secondaryWeaponType  = SECONDARY_WEAPON_TYPE_MISSLE;
        secondaryWeaponLevel = SECONDARY_WEAPON_LEVEL_NORMAL;
        break;
    }
    hud->secondaryWeaponType  = secondaryWeaponType;
    hud->secondaryWeaponLevel = secondaryWeaponLevel;
}

extern s16 gHudHighResVariant;
// gNpcCategoryHeads[11] (the NPC slot pool, see symbol_files). Read as an array element: as a plain scalar the
// load is scheduled above the preceding texture-id store.
void *findCockpitModelNode(char *);
struct MeshInstance *instantiateHobObjectByName(char *);
struct Radar *initializeRadar(struct meshdef0_inner **outMesh, Mat4x3 **outMtx);
void renderRadarMinimap(struct Radar *radar);
void loadSpriteSheetTextureFrames(char *assetName, char *prefix, u16 frameHeight, u16 *out, s32 maxFrames, s32 flags);
struct PauseScreenHud;
void updatePauseMenu(struct PauseScreenHud *s, f32 dt);
void drawPauseMenu(struct PauseRenderCtx *ctx, struct PauseScreenHud *s);
int sprintf(char *, const char *, ...);

/*
 * handleHUD expands setCockpitPartTexture and probeNumberedAssetFilename (defined at the end of the file)
 * inline. These are the same bodies as static inline copies, since gcc can only inline a function defined before
 * the call. (Making the originals `inline` here instead would move their out-of-line copies after
 * fake_func_800C41AC.)
 */
static inline void setRenderObjectTargetOrClearInline(struct CockpitPartView *part, u16 texId,
                                                      struct rgba *color) {
    if (texId != 0xFFFF) {
        part->materialIndex = texId << 16;
        part->faceFlags &= ~0x100;
        part->color = *color;
    } else {
        part->faceFlags |= 0x100;
    }
}

static inline s32 probeNumberedAssetFilenameInline(char *path, char *basePath, s32 variant) {
    s32 i;
    char *fileName;
    char savedChar;

    if (basePath != NULL) {
        rs_strcpy(path, basePath);
    }
    i = 0;
    fileName = path;
    for (; path[i] != '\0'; i++) {
        if (path[i] == '/') fileName = &path[i + 1];
    }
    savedChar = *fileName;
    *fileName = variant + '0';
    if (get_manifest_entry_type(gDataManifestSlot, path) != 1) {
        *fileName = savedChar;
        return 0;
    }
    return 1;
}

/*
 * Sets up one HUD element at (x, y) in 320x224 screen units; fl & 1 keeps the scale, fl & 2 keeps the position.
 * x and y are s16: with f32 parameters a 0.0 argument is substituted into the stores (sw zero) and the scaling
 * reloads it, where the target keeps 0.0 in a register (elems[0]). The comparison has its own statement so it stays
 * an sltu instead of a branch. e is computed before the two calls: for the elements with a variable fl the target
 * keeps it in a saved register.
 */
static inline void initHudElement(struct HudState *hud, s32 idx, u16 *tex, struct xy_offset *xy, s16 x, s16 y,
                                  f32 scale, s32 fl) {
    struct PauseMenuElem *e = &hud->elems[idx];
    f32 sx = getScreenWidth() / 320.0f;
    f32 sy = getScreenHeight() / 224.0f;
    s32 hasXy;

    e->next = e->prev = NULL;
    e->count = e->unk0A = 1;
    e->texIds = tex;
    e->xy = xy;
    hasXy = xy != NULL;
    e->flags = hasXy << 4;
    e->xpos = x;
    e->ypos = y;
    e->zpos = 0.0f;
    e->xscale = e->yscale = scale;
    if (!(fl & 1)) {
        e->xscale *= sx;
        e->yscale *= sy;
    }
    if (!(fl & 2)) {
        e->xpos *= sx;
        e->ypos *= sy;
    }
    hud->colors[idx].r = hud->colors[idx].g = hud->colors[idx].b = hud->colors[idx].a = 0xFF;
}

/*
 * The HUD NPC handler. msg 1 builds the HUD object, 2 frees it, 3 updates it (arg2 = &dt), 4 links its elements
 * into the render lists (arg2 = render context), 5 starts the fade (arg2 = &rate), 12 resets the lives display.
 * hud_and_pause_menu.h declares msg as s32 while npc_update passes a u16; the (u16) cast gives the target's andi.
 */
static Mat4x3 *sRs64RadarMtx;

static void rs64WidenHud(struct HudState *hud) {
    s32 sw = getScreenWidth();
    s32 k;
    s32 dx;
    f32 half;

    for (k = 1; k <= 8; k++) {
        rs64_widescreen_shift_set(&hud->elems[k], rs64_widescreen_hud_shift((s32)hud->elems[k].xpos + sw / 2, sw));
    }
    if (sRs64RadarMtx != NULL) {
        dx = rs64_widescreen_shift_for(&hud->elems[7]);
        half = gSceneViewSlots[0].cam.fov * 0.008726646f;
        (*sRs64RadarMtx)[3][0] = 0.55f + (f32)dx * 0.9f * (1.3333334f * (f32)gDisplayFullHeight / (f32)gScreenHeight) *
                                       sinf(half) / ((f32)(sw / 2) * cosf(half));
    }
}

static int rs64_hud_elem_on_top(s32 i) {
    switch (i) {
    case 1:
        return rs64_hud_on_top(RS64_HUD_LIVES);
    case 2:
    case 3:
        return rs64_hud_on_top(RS64_HUD_SHIELDS);
    case 4:
    case 5:
    case 6:
        return rs64_hud_on_top(RS64_HUD_WEAPON);
    case 7:
    case 8:
        return rs64_hud_on_top(RS64_HUD_RADAR);
    }
    return 1;
}

static u32 rs64_rgba_word(struct rgba c) {
    return RS64_RGBA(c.r, c.g, c.b, c.a);
}

void rs64_bottom_read_game(void *hudPtr, void *radarPtr, Rs64BottomState *out) {
    struct HudState *hud = hudPtr;
    struct Radar *radar = radarPtr;
    s32 vehicle = getPlayerVehicleId(0);
    s32 i;

    out->in_mission = gCurrentLevel != 0x14;
    out->paused = hud->dimState != 0;
    out->hud_opacity = gHudOpacity;
    out->mission_time = gMissionElapsedTime;
    out->pause_time = out->paused ? ((struct PauseScreenHud *)hud)->dimFade : 0.0f;
    out->cutscene = (gMissionFlags & 4) != 0;
    out->hud_hidden = (gMissionFlags & 0x180) != 0;
    if (hud->fade > 0.0f && gHudFadeColor.a != 0) {
        out->exit_fade = hud->fade > 0.001f ? 1.0f - hud->fade : 1.0f;
    }
    out->has_radar = gCurrentLevel != 0x14 && radar != NULL;
    if (out->has_radar) {
        const u8 *pal = radar->texture.plte_offset;
        f32 *craft = getPlayerCraftPosition(0);
        f32 speed = __builtin_sqrtf(craft[3] * craft[3] + craft[5] * craft[5]);
        f32 bearing = radar->arcBearingDeg * 0.017453292f;
        u32 tc = radar->faces[8].texture_coordinates[0];

        __builtin_memcpy(out->map, radar->colorIndexes, sizeof(out->map));
        for (i = 0; i < 16; i++) {
            out->palette[i] = RS64_RGBA(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2], 210);
        }
        out->cone_dir_x = sinf(bearing);
        out->cone_dir_z = cosf(bearing);
        out->cone_alpha = radar->arcAlpha > 0.0f ? radar->arcAlpha : 0.0f;
        if (speed > 0.0f) {
            out->heading_x = craft[3] / speed;
            out->heading_z = craft[5] / speed;
        } else {
            out->heading_x = 0.0f;
            out->heading_z = 1.0f;
        }
        out->map_u = ((tc >> 16) & 0xFFF) / 64.0f;
        out->map_v = (tc & 0xFFF) / 64.0f;
    }
    if (gCurrentLevel < 0x14) {
        for (i = 0; i < 4; i++) {
            u8 text = missionObjectiveTextIds[gCurrentLevel][i];
            const char *words;
            s32 j;

            if (text == 0) {
                continue;
            }
            words = getGameOrFrontText(text);
            for (j = 0; words != NULL && j < 127 && words[j] != '\0'; j++) {
                out->objective_text[out->objective_count][j] = words[j];
            }
            out->objective_text[out->objective_count][j] = '\0';
            out->objectives[out->objective_count].text_id = text;
            out->objectives[out->objective_count].done = (gMissionState.completedObjectiveFlags >> i) & 1;
            out->objectives[out->objective_count].hidden = (gMissionState.hiddenObjectiveFlags >> i) & 1;
            out->objective_count++;
        }
    }
    out->shield_upper = rs64_rgba_word(hud->colors[2]);
    out->shield_lower = rs64_rgba_word(hud->colors[3]);
    out->lives = gMissionState.numLives[0];
    out->has_weapon = !(vehicle == 0 && gMissionState.secondaryWeapon == 1) && vehicle != 4 &&
                      gMissionState.secondaryWeapon != 0xFF;
    if (out->has_weapon) {
        u8 ammo = getHudSecondaryWeaponCount();

        out->weapon_id = hud->secondaryWeaponType;
        out->weapon_level = hud->secondaryWeaponLevel;
        out->weapon_ammo = ammo == 0xFF ? -1 : ammo;
        out->weapon_ring = rs64_rgba_word(hud->colors[6]);
    }
    out->image_ids[RS64_IMAGE_CRAFT] = hud->texIds[7];
    out->image_ids[RS64_IMAGE_WEAPON] = out->has_weapon ? hud->texIds[8] : 0xFFFF;
    out->image_ids[RS64_IMAGE_RING] = out->has_weapon ? hud->texIds[9] : 0xFFFF;
    for (i = 0; i < 10; i++) {
        out->image_ids[RS64_IMAGE_DIGIT0 + i] = hud->fontTexIds[i];
    }
}

s32 handleHUD(struct NpcContext *self, u16 msg, void *payload) {
    char buf[24];
    struct HudState *hud = (struct HudState *)self->ctx;
    char *name UNUSED;
    s32 i; // one variable for every probe result, the radar loop, the weapon count and the draw loop (s3)

    switch (msg) {
    case 1: {
        Mat4x3 *mtx;
        s32 y;

        hud = rs_malloc(sizeof(*hud), 0);
        self->ctx = (UNIDENTIFIED_TYPE *)hud;
        initHudElement(hud, 0, &hud->barTexIds[1], NULL, 0, 0, 1.0f, 0);
        hud->elems[0].flags |= 0x2400003;
        gHudFadeColor.r = gHudFadeColor.g = gHudFadeColor.b =
            gHudFadeColor.a = 0;
        hud->fadeRate = hud->fade = 0.0f;
        i = probeNumberedAssetFilenameInline(buf, "ov/radar", gHudHighResVariant);
        loadAssetAndIterateSubchunks(buf, NULL, hud->texIds, 0, 0);
        if (i) {
            initHudElement(hud, 7, &hud->texIds[0], hud->radarXy, 76, -104, 1.0f, 1);
            hud->elems[7].unk0A = 4;
        } else {
            initHudElement(hud, 7, &hud->texIds[0], NULL, 76, -104, 1.0f, 0);
        }
        for (i = 0; i < 4; i++) {
            hud->radarXy[i].x = 0;
            hud->radarXy[i].y = i * 32;
        }
        hud->colors[7].r = 0xBE;
        hud->colors[7].g = 5;
        hud->colors[7].b = 0;
        hud->elems[7].flags |= 0x2400003;
        initHudElement(hud, 8, &hud->texIds[4], NULL, 106, -73, 1.0f, 0);
        if (gGameSettings.unlockAndSettingsFlags[1] & 1) {
            hud->elems[8].xpos = 177.0f;
        }
        hud->texIds[4] = loadAndRelocateAsset("ov/ov_player_id", NULL, 0);
        hud->colors[8].r = 0x1F;
        hud->colors[8].g = 0xA5;
        hud->colors[8].b = 0xC;
        hud->elems[8].flags |= 0x2400003;
        hud->radar = initializeRadar(&hud->radarMesh, &mtx);
        buildScaleMat34(*mtx, 0.13f, 0.13f, 0.2f);
        translateMat34(*mtx, 0.55f, -0.372f, 0.9f);
        sRs64RadarMtx = mtx;
        rs64_widescreen_shift_clear();
        rs_strcpy((char *)buf, (char *)gPlayerCraftAssetPaths[getPlayerVehicleId(0)]);
        i = probeNumberedAssetFilenameInline(buf, NULL, gHudHighResVariant);
        hud->texIds[7] = loadAndRelocateAsset(buf, NULL, 0);
        initHudElement(hud, 2, &hud->texIds[7], NULL, -140, -100, 1.0f, i != 0);
        hud->elems[2].flags |= 0x2400003;
        initHudElement(hud, 3, &hud->texIds[7], NULL, -142, -102, 1.125f, i != 0);
        hud->elems[3].flags |= 0x2400003;
        i = probeNumberedAssetFilenameInline(buf, "ov/ov_font", gHudHighResVariant);
        loadSpriteSheetTextureFrames(buf, "o_fn", i ? 20 : 10, hud->fontTexIds, 1000, 0);
        initHudElement(hud, 1, hud->fontTexIds, NULL, -128, -88, 1.0f, i != 0);
        hud->colors[1].a = 0x64;
        hud->elems[1].flags |= 0x2400003;
        y = 81;
        if (i) {
            y = 80;
        }
        initHudElement(hud, 4, &hud->texIds[0xA], hud->countXy, -127, y, 1.0f, i != 0);
        hud->countXy[0].x = 0;
        hud->countXy[1].x = 8;
        hud->countXy[1].y = 0;
        hud->countXy[0].y = 0;
        hud->elems[4].flags |= 0x2400003;
        initHudElement(hud, 5, &hud->texIds[8], NULL, -140, 70, 1.0f, 0);
        setHudSecondaryWeaponInfo((struct HudContext *)hud);
        sprintf(buf, "ov/ov_2_%s", gSecondaryWeaponAssetPaths[hud->secondaryWeaponType]);
        if (probeNumberedAssetFilenameInline(buf, NULL, gHudHighResVariant)) {
            hud->elems[5].xscale = hud->elems[5].yscale = 1.0f;
        }
        hud->texIds[8] = loadAndRelocateAsset(buf, NULL, 0);
        hud->elems[5].flags |= 0x2400003;
        hud->colors[5] = secondaryWeaponSymbolColors[hud->secondaryWeaponLevel];
        initHudElement(hud, 6, &hud->texIds[9], NULL, -140, 70, 1.0f, 0);
        sprintf(buf, "ov/ov_2_lv%c", hud->secondaryWeaponLevel + '1');
        if (probeNumberedAssetFilenameInline(buf, NULL, gHudHighResVariant)) {
            hud->elems[6].xscale = hud->elems[6].yscale = 1.0f;
        }
        hud->texIds[9] = loadAndRelocateAsset(buf, NULL, 0);
        hud->elems[6].flags |= 0x2400003;
        hud->colors[6] = secondaryWeaponRingColors[hud->secondaryWeaponLevel];
        hud->livesCountTimer = 0;
        hud->lowHealthFlashPhase = 0.0f;
        hud->unk244 = 1.0f;
        {
            void *p = findCockpitModelNode("ckp_sy");

            if (p != NULL) {
                initCockpitPartFace((u8 *)&hud->cockpit[0], p, 1);
                p = findCockpitModelNode("ckp_kr");
                if (p != NULL) {
                    initCockpitPartFace((u8 *)&hud->cockpit[6], p, 1);
                    initCockpitPartFace((u8 *)&hud->cockpit[1], findCockpitModelNode("ckp_n0"), 1);
                    initCockpitPartFace((u8 *)&hud->cockpit[2], findCockpitModelNode("ckp_n1"), 1);
                    initCockpitPartFace((u8 *)&hud->cockpit[3], findCockpitModelNode("ckp_n3"), 1);
                    initCockpitPartFace((u8 *)&hud->cockpit[4], findCockpitModelNode("ckp_li"), 1);
                    initCockpitPartFace((u8 *)&hud->cockpit[5], findCockpitModelNode("ckp_sh"), 1);
                    hud->hasCockpit = 1;
                }
            } else {
                hud->hasCockpit = 0;
            }
        }
        load_hmt_and_hob("gnrc_stuff/r_logo_ref", NULL, 0, 0);
        hud->medal = instantiateHobObjectByName("r_logo_ref");
        name = "gnrc_stuff/r_logo"; // dead store: its string is in the target's .rodata here
        setMeshInstanceFlags(hud->medal, NULL, 0x30440000, 0x100008);
        if (gGameSettings.unlockAndSettingsFlags[1] & 1) {
            setMeshInstanceFlags(hud->medal, NULL, 0x10420000, 0x31C00000);
        }
        hud->medalModel = findModelChildNodeByName(hud->medal, (u8 *)"wnd_a");
        hud->dimState = 0;
        hud->barTexIds[0] = loadAndRelocateAsset("ov/ov_wb", NULL, 0);
        hud->barTexIds[1] = loadAndRelocateAsset("ov/ov_wp", NULL, 0);
        name = ""; // dead store: its string is in the target's .rodata here
        gHudOpacity = 1.0f;
        linkNpcIntoChain(gNpcCategoryHeads[0xB], self);
        hud->player = 0;
        break;
    }
    case 12:
        hud->elems[1].texIds = &hud->fontTexIds[((s8 *)gMissionState.numLives)[0]];
        hud->livesCountTimer = 0;
        hud->lowHealthFlashPhase = 0.0f;
        hud->damageFlashTimer = 0.0f;
        hud->playerHealthPercentage = 0.0f;
        break;
    case 5:
        hud->fade = 1.0f;
        hud->fadeRate = *(f32 *)payload;
        hud->unkF7F = rand() & 1;
        break;
    case 2:
        releaseMeshInstance(hud->medal);
        rs_free(hud->radar);
        sRs64RadarMtx = NULL;
        rs64_widescreen_shift_clear();
        break;
    case 3: {
        f32 *dt = (f32 *)payload;
        u16 step = *dt * 256.0f; // u16: the target converts into v1 and copies to a1

        if (gMissionFlags & 0x180) {
            gHudOpacity -= *dt * 2.0f;
            if (gHudOpacity < 0.0f) {
                gHudOpacity = 0.0f;
            }
        } else {
            gHudOpacity += *dt * 2.0f;
            if (gHudOpacity > 1.0f) {
                gHudOpacity = 1.0f;
            }
        }
        if (hud->livesCountTimer < 0xFFFF) {
            hud->livesCountTimer += step;
            if (hud->livesCountTimer < 0x100) {
                hud->colors[1].a = 0;
            } else if (hud->livesCountTimer < 0x180) {
                hud->colors[1].a = (hud->livesCountTimer - 0x100) * 255 / 128;
            } else {
                hud->livesCountTimer += step;
                if (hud->livesCountTimer < 0x680) {
                    hud->colors[1].a = 0xFF;
                } else if (hud->livesCountTimer < 0x780) {
                    hud->colors[1].a = (0x780 - hud->livesCountTimer) * 255 / 256;
                } else {
                    hud->colors[1].a = 0;
                    hud->livesCountTimer = 0xFFFF;
                }
            }
        }
        updateHudHealthIndicator((struct HudContext *)hud, *dt);
        updatePauseMenu((struct PauseScreenHud *)hud, *dt);
        rs64_bottom_tick(*dt);
        i = getHudSecondaryWeaponCount();
        if (i >= 100) {
            i = 99;
        }
        hud->texIds[0xA] = hud->fontTexIds[i / 10];
        hud->texIds[0xB] = hud->fontTexIds[i % 10];
        hud->elems[4].texIds = (i < 10) ? &hud->texIds[0xB] : &hud->texIds[0xA];
        // the assignment inside the test gives the target's reload plus andi
        if ((hud->elems[4].count = (i < 10) ? 1 : 2) == 1) {
            hud->elems[4].xpos = getScreenWidth() * -127.0f / 320.0f;
        } else if (gGameSettings.unlockAndSettingsFlags[1] & 1) {
            hud->elems[4].xpos = getScreenWidth() * -129.0f / 320.0f;
        } else {
            hud->elems[4].xpos = getScreenWidth() * -131.0f / 320.0f;
        }
        advanceRadarArcFadeTimer(hud->radar, *dt);
        if (hud->fade > 0.0f) {
            f32 rs64Before = hud->fade;

            hud->fade -= hud->fadeRate * *dt;
            if (rs64Before > 0.5f && hud->fade <= 0.5f) {
                rs64_milestone("swipe_half");
            }
            if (hud->fade <= 0.0f) {
                hud->fade = (gHudFadeColor.a != 0) ? 0.001f : 0.0f;
            }
        }
        break;
    }
    case 4: {
        struct PauseRenderCtx *ctx = (struct PauseRenderCtx *)payload;
        s32 drawn = 0;
        s32 idx;

        if (gCurrentLevel != 0x14) {
            rs64WidenHud(hud);
            renderRadarMinimap(hud->radar);
            if (gSceneViewSlots[0].camera->viewMode == 3 && (gGameSettings.unlockAndSettingsFlags[0] & 0x10) && hasCockpitRadarPanel(hud->radar)) {
                struct meshdef0_inner *m = hud->radarMesh;

                if ((m->next_meshdef0_pointer = (struct meshdef0 *)*ctx->meshList) != NULL) {
                    m->next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)m;
                }
                m->prev_meshdef0_pointer = NULL;
                drawn = 1;
                *ctx->meshList = m;
            }
            if (!(gMissionFlags & 0x180) || !(gHudOpacity <= 0.0f) ||
                gSceneViewSlots[0].camera->viewMode == 3) {
                if (!drawn && rs64_hud_on_top(RS64_HUD_RADAR)) {
                    struct meshdef0_inner *m = hud->radarMesh;

                    if ((m->next_meshdef0_pointer = (struct meshdef0 *)*ctx->overlayList) != NULL) {
                        m->next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)m;
                    }
                    m->prev_meshdef0_pointer = NULL;
                    *ctx->overlayList = m;
                }
                for (i = 8; i >= 0; i--) {
                    switch (i) {
                    case 1:
                        idx = -1;
                        if (!drawn && hud->livesCountTimer < 0xFFFF) {
                            idx = i;
                        }
                        break;
                    case 4:
                    case 5:
                    case 6:
                        if (getPlayerVehicleId(0) == 0 && gMissionState.secondaryWeapon == 1) {
                            idx = -1;
                        } else if (getPlayerVehicleId(0) == 4 || gMissionState.secondaryWeapon == 0xFF) {
                            idx = -1;
                        } else {
                            idx = i;
                            // needed to match: the target branches to case 0's code here, which jump2 would
                            // otherwise merge into this arm (an if/else or ?: here gives a different layout)
                            if (!drawn) {
                                break;
                            }
                            goto noDraw;
                        }
                        break;
                    case 2:
                    case 3:
                    case 7:
                    case 8:
                        idx = -1;
                        if (!drawn) {
                            idx = i;
                        }
                        break;
                    case 0:
                    noDraw:
                        idx = -1;
                        break;
                    default:
                        idx = i;
                        break;
                    }
                    if (idx >= 0 && !rs64_hud_elem_on_top(idx)) {
                        idx = -1;
                    }
                    if (idx >= 0) {
                        struct PauseMenuElem *head;

                        hud->elems[i].rgba.r = hud->colors[i].r;
                        hud->elems[i].rgba.g = hud->colors[i].g;
                        hud->elems[i].rgba.b = hud->colors[i].b;
                        hud->elems[i].rgba.a = hud->colors[i].a * gHudOpacity;
                        head = ctx->ui->uiHead;
                        hud->elems[idx].next = head;
                        if (head != NULL) {
                            head->prev = &hud->elems[idx];
                        }
                        hud->elems[idx].prev = NULL;
                        ctx->ui->uiHead = &hud->elems[idx];
                    }
                    if (hud->hasCockpit && gSceneViewSlots[0].camera->viewMode == 3) {
                        switch (i) {
                        case 5:
                            if (getPlayerVehicleId(0) != 4 && gMissionState.secondaryWeapon != 0xFF) {
                                setRenderObjectTargetOrClearInline(&hud->cockpit[0], hud->elems[i].texIds[0],
                                                                   &hud->colors[i]);
                            } else {
                                setRenderObjectTargetOrClearInline(&hud->cockpit[0], 0xFFFF, NULL);
                            }
                            break;
                        case 4:
                            if (getPlayerVehicleId(0) != 4 && gMissionState.secondaryWeapon != 0xFF) {
                                if (hud->elems[i].count >= 2) {
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[1], hud->elems[i].texIds[0],
                                                                       &hud->colors[i]);
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[2], hud->elems[i].texIds[1],
                                                                       &hud->colors[i]);
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[3], 0xFFFF, NULL);
                                } else {
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[1], 0xFFFF, NULL);
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[2], 0xFFFF, NULL);
                                    setRenderObjectTargetOrClearInline(&hud->cockpit[3], hud->elems[i].texIds[0],
                                                                       &hud->colors[i]);
                                }
                            } else {
                                setRenderObjectTargetOrClearInline(&hud->cockpit[1], 0xFFFF, NULL);
                                setRenderObjectTargetOrClearInline(&hud->cockpit[2], 0xFFFF, NULL);
                                setRenderObjectTargetOrClearInline(&hud->cockpit[3], 0xFFFF, NULL);
                            }
                            break;
                        case 6:
                            if (getPlayerVehicleId(0) != 4 && gMissionState.secondaryWeapon != 0xFF) {
                                setRenderObjectTargetOrClearInline(&hud->cockpit[6], hud->elems[i].texIds[0],
                                                                   &hud->colors[i]);
                            } else {
                                setRenderObjectTargetOrClearInline(&hud->cockpit[6], 0xFFFF, NULL);
                            }
                            break;
                        case 1:
                            setRenderObjectTargetOrClearInline(&hud->cockpit[4], hud->elems[i].texIds[0],
                                                               &hud->colors[i]);
                            break;
                        case 2:
                            setRenderObjectTargetOrClearInline(&hud->cockpit[5], hud->elems[i].texIds[0],
                                                               &hud->colors[i]);
                            break;
                        }
                    }
                }
            }
        }
        rs64_bottom_capture(hud, hud->radar);
        if (hud->dimState != 0) {
            drawPauseMenu(ctx, (struct PauseScreenHud *)hud);
        }
        if (hud->fade > 0.0f) {
            struct PauseMenuElem *head;
            s32 w;

            hud->elems[0].rgba = gHudFadeColor;
            hud->elems[0].rgba.a = 0xFF;
            hud->elems[0].xpos = -ctx->ui->width / 2;
            hud->elems[0].ypos = -ctx->ui->height / 2;
            w = ctx->ui->width;
            hud->elems[0].xpos =
                w / 2 - w * ((gHudFadeColor.a == 0) ? hud->fade : 1.0f - hud->fade);
            hud->elems[0].texIds = (hud->elems[0].xpos <= -ctx->ui->width / 2 + 1) ? &hud->barTexIds[0]
                                                                                     : &hud->barTexIds[1];
            hud->elems[0].xscale = ctx->ui->width / 14.0f;
            hud->elems[0].yscale = ctx->ui->height / 5.0f;
            rs64_widescreen_stretch_set(&hud->elems[0], 1);
            head = ctx->ui->uiHead;
            hud->elems[0].next = head;
            if (head != NULL) {
                head->prev = &hud->elems[0];
            }
            hud->elems[0].prev = NULL;
            ctx->ui->uiHead = &hud->elems[0];
        }
        break;
    }
    }
    return 1;
}

// Matching this function needed a fix in tools/modern-asn64.py: a cop1 compare followed by a branch label and then a
// bc1t/bc1f needs the asn64 hazard nop, which gcc does not emit there (commit 05c9860). The C itself is plain.
s32 evalPauseMenuInputMode(s32 controller, s32 input) {
    s32 pressed;

    pressed = 0;
    switch (input) {
    case 0:
        pressed = (gPolledControllerPads[controller].button & U_JPAD) | (gStickNormalized[controller][1] > 0.4f);
        break;
    case 1:
        pressed = (gPolledControllerPads[controller].button & D_JPAD) | (gStickNormalized[controller][1] < -0.4f);
        break;
    case 2:
        pressed = (gPolledControllerPads[controller].button & L_JPAD) | (gStickNormalized[controller][0] < -0.4f);
        break;
    case 3:
        pressed = (gPolledControllerPads[controller].button & R_JPAD) | (gStickNormalized[controller][0] > 0.4f);
        break;
    case 4:
        pressed = gPolledControllerPads[controller].button & B_BUTTON;
        break;
    case 5:
        pressed = gPolledControllerPads[controller].button & START_BUTTON;
        break;
    case 6:
        pressed = gPolledControllerPads[controller].button & A_BUTTON;
        break;
    }
    return pressed != 0;
}

/*
 * The pause screen state lives in the HUD object, struct HudContext (include/hud.h). Several of that
 * header's fields used here have the wrong width or type (0x258..0x260 are inside rest01, 0x7BC..0x7C5 inside
 * rest02, current_entry is signed, saveDelay is a u8, repeatTimer/unkD7C are floats), so this function uses a local view
 * of the same object, with the hud.h names where they agree.
 */


extern u8 gPauseRaisedMissionFlag100;
extern s32 gSceneViSetFlags;
extern s32 gSceneViClearFlags;
extern u8 gDebugFreeCameraActive;
extern u8 D_main_bss_80138926;
s32 getSpeechPlaybackElapsedTime(f32 *arg0);

void updatePauseMenu(struct PauseScreenHud *s, f32 dt) {
    struct PauseMenuEntry *cur;
    struct PauseMenuEntry *p;
    s32 cnt;
    s32 i;

    if (s->dimState == 0) {
        struct meshdef1 *mesh1;
        f32 zero;

        if (gMissionMode != 5) {
            return;
        }
        mesh1 = &s->mini_meshdef1;
        s->dimState = 1;
        s->current_entry = 0;
        s->current_menu = 0;
        s->inputLatch = 1;
        s->saveDelay = 0;
        s->mini_meshdef0.unknown_meshdef0_pointer1 = NULL;
        s->mini_meshdef0.unknown_meshdef0_pointer0 = NULL;
        s->mini_meshdef0.prev_meshdef0_pointer = NULL;
        s->mini_meshdef0.next_meshdef0_pointer = NULL;
        s->mini_meshdef0.meshdef1_pointer = mesh1;
        s->mini_meshdef0.unk14 = 0;
        zero = 0.0f;
        s->dimFade = zero;
        s->dimPhase = zero;
        s->text_highlight_timer = zero;
        s->medal_timer = zero;
        s->repeatTimer = zero;
        s->unkD7C = zero;
        buildTranslationMat34(s->mini_meshdef0.mtx, zero, zero, 1.0f);
        s->mini_meshdef1.flags = 0x02560000;
        s->mini_meshdef1.vertex_counts[0] = 4;
        s->mini_meshdef1.facegroup_pointer = (struct facegroup *)&s->facegroup;
        s->mini_meshdef1.prev_meshdef1_pointer = NULL;
        s->mini_meshdef1.next_meshdef1_pointer = NULL;
        s->mini_meshdef1.sourceMesh = 0;
        s->mini_meshdef1.some_float = zero;
        s->mini_meshdef1.unk10 = 0;
        s->mini_meshdef1.vertex_counts[1] = 0;
        s->mini_meshdef1.vertex_pointers[0] = (struct vertex *)s->vertices;
        s->mini_meshdef1.vertex_pointers[1] = NULL;
        resetMeshFrameStamp(mesh1);
        s->facegroup.face_offset = &s->face;
        s->facegroup.face_count = 1;
        s->face.flags = 8;
        s->face.vertex_indices[2] = 1;
        s->face.vertex_indices[0] = 3;
        s->face.vertex_indices[1] = 2;
        s->vertices[3].x = -0x100;
        s->vertices[1].y = -0x100;
        s->vertices[0].y = -0x100;
        s->vertices[0].x = -0x100;
        s->facegroup.prev_facegroup = NULL;
        s->facegroup.next_facegroup = NULL;
        s->face.stuffed_data = 0x060C5140;
        s->face.material_index = 0;
        s->face.vertex_indices[3] = 0;
        s->face.vertex_colors.r = 0;
        s->face.vertex_colors.g = 0;
        s->face.vertex_colors.b = 0;
        s->face.vertex_colors.a = 0;
        s->vertices[3].y = 0x100;
        s->vertices[2].y = 0x100;
        s->vertices[2].x = 0x100;
        s->vertices[1].x = 0x100;
        s->vertices[3].z = 0;
        s->vertices[2].z = 0;
        s->vertices[1].z = 0;
        s->vertices[0].z = 0;
        s->face.flags |= 2;
        sndFXAssignVolGroup2FXId(0x18, 0xA);
        sndFXAssignVolGroup2FXId(0x17, 0xA);
        sndVolume(0x7F, 0, 0xA);
        s->objectiveSpeechIdx = 0;
        s->objective_highlight_countdown = 8.0f;
        for (i = 0; i < 4; i++) {
            s->savedPressOnlyMasks[i] = gPressOnlyButtonMask[i];
            gPressOnlyButtonMask[i] = 0;
        }
        if (!(gGameSettings.unlockAndSettingsFlags[1] & 1)) {
            gSceneViSetFlags = (gSceneViSetFlags & ~0x11) | 4;
            gSceneViClearFlags = (gSceneViClearFlags | 0x11) & ~4;
        } else {
            gSceneViSetFlags |= 0xC;
            gSceneViClearFlags |= ~0xC;
        }
    }
    s->dimPhase = s->dimPhase + dt * 0.25f * 3.1415927f;
    if (s->dimState == 1) {
        f32 f = s->dimFade + dt;
        s->dimFade = f;
        if (f >= 1.0f) {
            s->dimState = 3;
            s->dimFade = 1.0f;
            rs64_milestone("pause_menu");
        }
        return;
    }
    if (s->dimState == 2) {
        f32 f = s->dimFade - dt;
        s->dimFade = f;
        if (f <= 0.0f) {
            s->dimState = 0;
            gMissionEventRequests |= 0x20;
            sndFXAssignVolGroup2FXId(0x18, 0xFE);
            sndFXAssignVolGroup2FXId(0x17, 0xFE);
            for (i = 0; i < 4; i++) {
                gPressOnlyButtonMask[i] = s->savedPressOnlyMasks[i];
            }
            if (!(gGameSettings.unlockAndSettingsFlags[1] & 1)) {
                gSceneViSetFlags &= ~0x15;
                gSceneViClearFlags |= 0x15;
            } else {
                gSceneViSetFlags &= ~0xC;
                gSceneViClearFlags |= 0xC;
            }
        }
        if (gPauseRaisedMissionFlag100 != 0 && (gMissionFlags & 0x100) && s->dimFade < 0.5f) {
            gMissionFlags &= ~0x100;
        }
        return;
    }
    if (s->dimState != 3) {
        return;
    }
    if (s->current_menu != 0) {
        if (s->current_menu != 1) {
            if (s->current_menu == 2) {
                cur = pauseMenuAudioSettings;
            } else {
                cur = pauseMenuAbortLevel;
            }
        } else {
            cur = pauseMenuGameSettings;
        }
    } else {
        cur = pauseMenuMissionObjectives;
    }
    p = cur;
    if (s->current_menu == 0) {
        if (s->saveDelay != 0) {
            if (--s->saveDelay == 0) {
                serializeSettingsToSaveAndPersist();
            }
        }
    }
    cnt = 0;
    for (i = 0; p[i].flags != 0xFFFF; i++) {
        if (p[i].flags & 1) {
            if (cnt++ == s->current_entry) {
                cur = &p[i];
            }
        }
    }
    if (!(gGameSettings.unlockAndSettingsFlags[1] & 8) && s->current_menu == 0 && getSpeechPlaybackElapsedTime(NULL) < 0) {
        f32 f = s->objective_highlight_countdown - dt;
        s->objective_highlight_countdown = f;
        if (f <= 0.0f) {
            s32 idx = s->objectiveSpeechIdx;
            u8 *tb = missionObjectiveSpeechIds;
            u8 *e = &tb[idx + gCurrentLevel * 4];
            if (*e != 0xFF && !((gMissionState.hiddenObjectiveFlags >> idx) & 1) &&
                !((gMissionState.completedObjectiveFlags >> idx) & 1)) {
                queueSpeechClipWithPriority(*e + 0x2C0, 0x73, 0.0f, 0x80);
                s->objectiveSpoken = s->objectiveSpeechIdx;
                s->objectiveSpeechIdx = (s->objectiveSpeechIdx + 1) % 4;
                s->objective_highlight_countdown = s->objectiveSpeechIdx == 0 ? 1000.0f : 0.5f;
            } else {
                s->objectiveSpeechIdx = (idx + 1) % 4;
                s->objective_highlight_countdown = s->objectiveSpeechIdx == 0 ? 1000.0f : 0.1f;
                s->objectiveSpoken = 0xFF;
            }
        } else {
            s->objectiveSpoken = 0xFF;
        }
    }
    s->text_highlight_timer = s->text_highlight_timer + dt;
    s->repeatTimer = s->repeatTimer - dt;
    s->unkD7C = s->unkD7C - dt;
    s->medal_timer = s->medal_timer + dt * 0.75f;
    if (gDebugFreeCameraActive != 0) {
        gSceneViSetFlags &= ~0x1D;
        gSceneViClearFlags |= 0x1D;
        if (D_main_bss_80138926 != 0) {
            gMissionFlags &= ~1;
        } else {
            gMissionFlags |= 1;
        }
        return;
    }
    // (u8) on evalPauseMenuInputMode: the original callers saw a u8 return; the definition returns s32.
    if ((u8)evalPauseMenuInputMode(s->player, 4) && s->current_menu != 0 && s->inputLatch == 0) {
        cnt = s->inputLatch = 1; // needed to match: the target keeps 1 in the count register too
        s->current_menu = 0;
        s->current_entry = 0;
        s->objectiveSpeechIdx = 0;
        s->objective_highlight_countdown = 8.0f;
    } else if ((u8)evalPauseMenuInputMode(s->player, 6) || (u8)evalPauseMenuInputMode(s->player, 5)) {
        if (s->inputLatch == 0) {
            u16 fl;

            s->inputLatch = 1;
            fl = cur->flags;
            if ((fl & 0x20) && cur->arg == PAUSE_ENHANCEMENTS) {
                rs64_milestone("enhancements");
                rs64_panel_request_open();
            } else if (fl & 0x20) {
                if (cur->arg != 0) {
                    if (cur->arg != 1) {
                        if (cur->arg == 2) {
                            p = pauseMenuAudioSettings;
                        } else {
                            p = pauseMenuAbortLevel;
                        }
                    } else {
                        p = pauseMenuGameSettings;
                    }
                } else {
                    p = pauseMenuMissionObjectives;
                }
                cnt = 0;
                for (i = 0; p[i].flags != 0xFFFF; i++) {
                    if (p[i].flags & 1) {
                        cnt++;
                        if ((p[i].flags & 0x20) && p[i].arg == s->current_menu) {
                            break;
                        }
                    }
                }
                s->current_menu = cur->arg;
                s->current_entry = cnt - 1;
                s->objectiveSpeechIdx = 0;
                s->objective_highlight_countdown = 8.0f;
            } else if (fl & 0x80) {
                gMissionState.missionResult = 0;
                gMissionEventRequests |= 1;
            } else if (fl & 4) {
                gGameSettings.unlockAndSettingsFlags[s->player] ^= 1 << cur->arg;
                s->saveDelay = 3;
            } else if (fl & 8) {
                gGameSettings.unlockAndSettingsFlags[1] ^= 1 << cur->arg;
                s->saveDelay = 3;
                if (cur->arg == 7) {
                    applyVolumeSettingsToMixer();
                }
            } else if (fl & 2) {
                gMissionFlags ^= 1 << cur->arg;
                s->saveDelay = 3;
            } else if (fl & 0x40) {
                s->dimState = 2;
            }
            sndFXStart(0x18, 0x5F, 0x40);
        }
    } else {
        s->inputLatch = 0;
    }
    if (cur->flags & 0x200) {
        s32 changed = 0;
        f32 vol;
        u8 v;

        if (cur->arg == 0) {
            v = gGameSettings.musicVolume;
        } else if (cur->arg == 1) {
            v = gGameSettings.soundFxVolume;
        } else {
            v = gGameSettings.speechVolume;
        }
        vol = v;
        if ((u8)evalPauseMenuInputMode(s->player, 2)) {
            vol -= dt * 32.0f;
            if (vol < 0.0f) {
                vol = 0.0f;
            }
            changed = 1;
        } else if ((u8)evalPauseMenuInputMode(s->player, 3)) {
            vol += dt * 32.0f;
            if (vol > 127.0f) {
                vol = 127.0f;
            }
            changed = 1;
        }
        if (changed) {
            if (cur->arg == 0) {
                gGameSettings.musicVolume = (u32)vol;
            } else if (cur->arg == 1) {
                gGameSettings.soundFxVolume = (u32)vol;
            } else {
                gGameSettings.speechVolume = (u32)vol;
            }
            s->saveDelay = 3;
            applyVolumeSettingsToMixer();
        }
    }
    if ((u8)evalPauseMenuInputMode(s->player, 0) ||
        (cur->action == 0x32 && (u8)evalPauseMenuInputMode(s->player, 2))) {
        if (s->repeatTimer <= 0.0f) {
            s16 t;

            s->repeatTimer = 0.5f;
            s->text_highlight_timer = 0.25f;
            t = s->current_entry - 1;
            s->current_entry = t;
            if (t < 0) {
                s->current_entry = cnt - 1;
            }
            sndFXStart(0x17, 0x5F, 0x40);
        }
    } else if ((u8)evalPauseMenuInputMode(s->player, 1) ||
               (cur->action == 0x31 && (u8)evalPauseMenuInputMode(s->player, 3))) {
        if (s->repeatTimer <= 0.0f) {
            s16 t;

            s->repeatTimer = 0.5f;
            s->text_highlight_timer = 0.25f;
            t = s->current_entry + 1;
            s->current_entry = t;
            if (t >= cnt) {
                s->current_entry = 0;
            }
            sndFXStart(0x17, 0x5F, 0x40);
        }
    } else {
        s->repeatTimer = 0.0f;
    }
    if (gGameSettings.unlockAndSettingsFlags[s->player] & 8) {
        gMissionFlags &= ~0x80;
    } else {
        gMissionFlags |= 0x80;
    }
    if (gMissionMode != 5) {
        s->dimState = 2;
    }
}


extern u16 gSubtitleFontId;
// Defined in main/font_and_player_anim.c; no header declares it yet.
void layoutFontText(u16, struct ui_element_mk2 *, u16, char *, s16, s16);
int sprintf(char *, const char *, ...);

void drawPauseMenu(struct PauseRenderCtx *ctx, struct PauseScreenHud *s) {
    char buf[80];
    Mat4x3 frame;
    Vec3f rot;
    s32 tmp = 0;
    s32 sel;
    s32 maxw;
    s32 lineH = 0;
    s32 barW = 0;
    s32 onOffW = 0;
    s32 top = 0;
    struct PauseMenuEntry *menu;
    struct PauseMenuElem *elem;
    s32 n;
    s32 y;
    u16 *ids;
    s32 k;
    s32 col;
    s32 wrap = 27; // a variable, not a literal: the target compares against 27 rematerialised in t8
    u16 fl;

    if (gDebugFreeCameraActive != 0) {
        return;
    }
    if (gGameSettings.speechVolume == 0) {
        pauseMenuAudioSettings[17].flags = (pauseMenuAudioSettings[17].flags & 0x1FFE) | 0x4000;
    } else {
        pauseMenuAudioSettings[17].flags = (pauseMenuAudioSettings[17].flags & 0x1FFF) | 0x4001;
    }
    if (s->current_menu != 0) {
        if (s->current_menu != 1) {
            if (s->current_menu == 2) {
                menu = pauseMenuAudioSettings;
            } else {
                menu = pauseMenuAbortLevel;
            }
        } else {
            menu = pauseMenuGameSettings;
        }
    } else {
        menu = pauseMenuMissionObjectives;
    }
    y = 0;
    maxw = 0;
    sel = 0;
    n = 0;
    for (; menu->flags != 0xFFFF; n++, menu++) {
        elem = &s->menu_elements[n];
        if (n != 0) {
            elem->prev = &s->menu_elements[n - 1];
        } else {
            elem->prev = NULL;
        }
        elem->next = &s->menu_elements[n + 1];
        elem->count = elem->unk0A = 1;
        elem->texIds = (n == 0) ? s->menu_texture_ids : elem->prev->texIds + elem->prev->count;
        elem->xy = (n == 0) ? s->menu_xy : elem->prev->xy + elem->prev->count;
        elem->flags = 0x32;
        elem->zpos = ctx->ui->depth;
        elem->rgba.r = 0xE1;
        elem->yscale = 1.0f;
        elem->xscale = 1.0f;
        elem->rgba.g = 0xAF;
        elem->rgba.b = 0;
        elem->rgba.a = 0xFF;
        if (lineH == 0) {
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, "A\nA", 0, 0);
            lineH = elem->xy[elem->count - 1].y;
        }
        if (onOffW == 0) {
            sprintf(buf, "%sA", getGameOrFrontText(0x2C));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            onOffW = elem->xy[elem->count - 1].x;
            sprintf(buf, "%sA", getGameOrFrontText(0x2D));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            if (onOffW < elem->xy[elem->count - 1].x) {
                onOffW = elem->xy[elem->count - 1].x;
            }
        }
        if (barW == 0) {
            barW = 100;
        }
        if (menu->flags & 0x4000) {
            elem->rgba.r = 0xA0;
            elem->rgba.g = 0x7D;
            elem->rgba.b = 0;
        }
        if (menu->flags & 0x8000) {
            elem->rgba.r = 0xFF;
            elem->rgba.g = 0xFF;
            elem->rgba.b = 0xFF;
        }
        if (menu->flags & 1) {
            if (s->current_entry == sel) {
                // One block-local temporary per channel: the call must come before the byte load, and a shared
                // temporary allocates the sum the other way round.
                {
                    f32 w = sinf(2.0f * (s->text_highlight_timer * 3.1415927f)) * 40.0f;
                    elem->rgba.r = elem->rgba.r + w;
                }
                {
                    f32 w = sinf(2.0f * (s->text_highlight_timer * 3.1415927f)) * 40.0f;
                    elem->rgba.g = elem->rgba.g + w;
                }
            }
            sel++;
        }
        fl = menu->flags;
        if (fl & 0x10) {
            if (missionObjectiveTextIds[gCurrentLevel][menu->action] == 0 ||
                ((gMissionState.hiddenObjectiveFlags >> menu->action) & 1)) {
                n--;
                continue;
            }
            if (s->objectiveSpoken == menu->action) {
                elem->rgba.r = cosf(2.0f * (s->text_highlight_timer * 3.1415927f)) * 30.0f + 160.0f;
                elem->rgba.g = cosf(2.0f * (s->text_highlight_timer * 3.1415927f)) * 30.0f + 125.0f;
            }
            sprintf(buf, "# %s", getGameOrFrontText(missionObjectiveTextIds[gCurrentLevel][menu->action]));
            k = 2;
            for (col = 0; buf[k] != '\0'; k++, col++) {
                if (col > wrap) {
                    for (col = k; col > 0; col--) {
                        if (buf[col] == ' ') {
                            // Starting the scan at the space (known non-zero) lets cse drop the loop's
                            // first test; the duplicated test also keeps its buf address out of s3.
                            for (tmp = col; buf[tmp] != '\0'; tmp++) {
                            }
                            while (col < tmp) {
                                buf[tmp + 3] = buf[tmp];
                                tmp--;
                            }
                            buf[col++] = '\n';
                            buf[col++] = ' ';
                            buf[col++] = ' ';
                            buf[col] = ' ';
                            k += 3;
                            col = k - col;
                            break;
                        }
                    }
                }
            }
            buf[k++] = 'A';
            buf[k++] = '\n';
            buf[k] = 'A';
            buf[k + 1] = '\0';
            if ((gMissionState.completedObjectiveFlags >> menu->action) & 1) {
                buf[0] = '$';
                elem->rgba.r = 0x46;
                elem->rgba.g = 0xE1;
                elem->rgba.b = 0x46;
            }
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            elem->ypos = y;
            elem->count -= 2;
            for (k = 0; k <= elem->count; k++) {
                if (maxw < elem->xy[k].x) {
                    maxw = elem->xy[k].x;
                }
            }
            top = y + elem->xy[elem->count + 1].y;
            y += lineH / 3;
        } else if (fl & 0x1000) {
            n--;
            y += menu->action * lineH / 2;
            continue;
        } else if (fl & 0xE) {
            if (fl & 4) {
                tmp = gGameSettings.unlockAndSettingsFlags[s->player] & (1 << menu->arg);
            } else if (fl & 8) {
                tmp = gGameSettings.unlockAndSettingsFlags[1] & (1 << menu->arg);
            } else if (fl & 2) {
                tmp = gMissionFlags & (1 << menu->arg);
            } else {
                tmp = 1;
            }
            if (menu->flags & 0x100) {
                tmp = !tmp;
            }
            if ((menu->flags & 8) && menu->arg == 4 && gGameSettings.speechVolume == 0) {
                tmp = 0;
            }
            sprintf(buf, "%s  A", getGameOrFrontText(menu->action));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            if (maxw < elem->xy[elem->count - 1].x + onOffW) {
                maxw = elem->xy[elem->count - 1].x + onOffW;
            }
            sprintf(buf, "%s\n%sAAA", getGameOrFrontText(menu->action), getGameOrFrontText(tmp ? 0x2C : 0x2D));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            elem->ypos = y;
            elem->count -= 2;
        } else if (fl & 0x400) {
            sprintf(buf, "%sAA\nA%sAA", getGameOrFrontText(0x36), getGameOrFrontText(0x37));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            elem->ypos = y;
            elem->count -= 2;
            y -= elem->xy[elem->count + 1].y;
        } else if (fl & 0x800) {
            sprintf(buf, "O\nAA");
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            *elem->texIds = s->barTexId;
            elem->ypos = y;
            if (menu->arg == 0) {
                if (menu->action == 0) {
                    tmp = gGameSettings.musicVolume;
                } else if (menu->action == 1) {
                    tmp = gGameSettings.soundFxVolume;
                } else {
                    tmp = gGameSettings.speechVolume;
                }
                elem->rgba.a = 0xFF;
                elem->xscale = barW * 0.0625f / 127.0f * tmp;
                if (elem->xscale < 0.01f) {
                    elem->xscale = 1.0f;
                    elem->rgba.a = 0;
                }
                elem->xpos = -barW / 2;
                elem->yscale = 0.8f;
                elem->flags |= 1;
                elem->ypos += 1.0f;
                y -= elem->xy[elem->count - 1].y;
            } else {
                elem->yscale = 1.0f;
                elem->rgba.b = 0;
                elem->rgba.g = 0;
                elem->rgba.r = 0;
                elem->rgba.a = 0x7F;
                elem->xscale = (barW + 2.0f) * 0.0625f;
                elem->xpos = -(barW + 2) / 2;
                elem->flags |= 1;
            }
            elem->count -= 2;
        } else {
            sprintf(buf, "%sA\nA", (fl & 0x20) && menu->arg == PAUSE_ENHANCEMENTS ? "ENHANCEMENTS"
                                                                               : (char *)getGameOrFrontText(menu->action));
            layoutFontText(gSubtitleFontId, (struct ui_element_mk2 *)elem, 0x50, buf, 0, 0);
            elem->count -= 2;
            if (menu->action == 0x31) {
                elem->xpos = -(getScreenWidth() * 50) / 320;
            } else if (menu->action == 0x32) {
                elem->xpos = getScreenWidth() * 50 / 320 - elem->xy[elem->count].x;
            } else {
                elem->xpos = -elem->xy[elem->count].x / 2;
            }
            elem->ypos = y;
        }
        y += elem->xy[elem->count + 1].y;
    }
    if (s->current_menu == 0 && top == 0) {
        top = s->menu_elements[1].ypos;
    }
    if (top > 0) {
        y -= top;
        tmp = (ctx->ui->height / 2 - top) / 2 + ctx->ui->height / 10;
        if (tmp < 16) {
            tmp = 16;
        }
        tmp -= ctx->ui->height / 2;
    }
    if (s->current_menu != 0) {
        if (s->current_menu != 1) {
            if (s->current_menu == 2) {
                menu = pauseMenuAudioSettings;
            } else {
                menu = pauseMenuAbortLevel;
            }
        } else {
            menu = pauseMenuGameSettings;
        }
    } else {
        menu = pauseMenuMissionObjectives;
    }
    for (n = 0; menu->flags != 0xFFFF; n++, menu++) {
        elem = &s->menu_elements[n];
        if (menu->flags & 0x1000) {
            n--;
            continue;
        }
        if (menu->flags & 0x10) {
            if (missionObjectiveTextIds[gCurrentLevel][menu->action] == 0 ||
                ((gMissionState.hiddenObjectiveFlags >> menu->action) & 1)) {
                n--;
                continue;
            }
            elem->xpos = -maxw / 2;
        } else if (menu->flags & 0xE) {
            elem->count--;
            for (k = 0; k < elem->count; k++) {
                if (elem->xy[0].y < elem->xy[k].y) {
                    break;
                }
            }
            for (; k < elem->count; k++) {
                elem->xy[k].x = maxw - (elem->xy[elem->count].x - elem->xy[k].x);
                elem->xy[k].y = elem->xy[0].y;
            }
            elem->xpos = -maxw / 2;
        } else if (menu->flags & 0x400) {
            for (k = 0; k < elem->count; k++) {
                if (elem->xy[0].y < elem->xy[k].y) {
                    break;
                }
            }
            ids = elem->texIds;
            ids[k] = 0xFFFF;
            ids[k - 1] = 0xFFFF;
            ids[k - 2] = 0xFFFF;
            elem->xpos = -barW / 2 - elem->xy[k - 1].x;
            tmp = elem->xy[k - 1].x + barW;
            for (; k < elem->count; k++) {
                elem->xy[k].x += tmp;
                elem->xy[k].y = elem->xy[0].y;
            }
        }
        if (top > 0) {
            if (elem->ypos < top) {
                elem->ypos = tmp + elem->ypos;
            } else {
                elem->ypos = ((ctx->ui->height / 2 - y) / 2 - top) + elem->ypos;
            }
        } else {
            elem->ypos += -y / 2;
        }
    }
    if (n > 0 && s->dimState == 3) {
        if ((s->menu_elements[n - 1].next = ctx->ui->uiHead) != NULL) {
            s->menu_elements[n - 1].next->prev = &s->menu_elements[n - 1];
        }
        s->menu_elements[0].prev = NULL;
        ctx->ui->uiHead = s->menu_elements;
    }
    {
        f32 f1;
        f32 f2;
        f32 s1;
        f32 s2;
        f32 s3;
        f32 s4;
        f32 (*m)[3];
        struct meshdef0_inner *mesh;

        extractFrameFromMat34(frame, gSceneViewSlots[0].camera->mtx.m);
        frame[0][0] += frame[1][0];
        frame[0][1] += frame[1][1];
        frame[0][2] += frame[1][2];
        buildMat34FromFrame(s->mini_meshdef0.mtx, frame, 1.0f);
        zmemcpy(s->mini_meshdef0.mtx, gSceneViewSlots[0].camera->mtx.m, 0x30);
        translateMat34(s->mini_meshdef0.mtx, s->mini_meshdef0.mtx[0][2], s->mini_meshdef0.mtx[1][2],
                      s->mini_meshdef0.mtx[2][2]);
        f1 = 2.0f * s->dimFade;
        if (f1 > 1.0f) {
            f1 = 1.0f;
        }
        s->vertices[1].x = s->vertices[2].x = 0x100 * rs64_widescreen_wide_scale();
        s->vertices[0].x = s->vertices[3].x = -s->vertices[1].x;
        s->face.vertex_colors.a = f1 * 128.0f;
        s->mini_meshdef0.next_meshdef0_pointer = *ctx->meshList;
        if (s->mini_meshdef0.next_meshdef0_pointer != NULL) {
            s->mini_meshdef0.next_meshdef0_pointer->prev_meshdef0_pointer =
                (struct meshdef0 *)&s->mini_meshdef0;
        }
        s->mini_meshdef0.prev_meshdef0_pointer = NULL;
        *ctx->meshList = (struct meshdef0_inner *)&s->mini_meshdef0;
        f1 = (1.0f - (cosf(s->dimFade * 3.1415927f) + 1.0f) * 0.5f) * 0.18f;
        f2 = (1.0f - (cosf(s->dimFade * 3.1415927f) + 1.0f) * 0.5f) * 360.0f;
        if (f1 > 0.01f) {
            // needed to match: through a temporary, the light's lui lands in sinf's delay slot, not bc1f's
            {
                f32 t = sinf(s->dimPhase);
                gPauseMedalLights.second.dir[0] = t;
            }
            n = 0; // n doubles as the flip flag (the target keeps it in n's register, s6)
            gPauseMedalLights.second.dir[1] = cosf(s->dimPhase);
            gPauseMedalLights.second.dir[2] = 0.0f;
            normalize_vector(gPauseMedalLights.second.dir);
            if (f2 > 90.0f && f2 < 270.0f) {
                n = 1;
            }
            // Both sines of each pair are taken before the products (separate temporaries match the registers).
            s1 = sinf(s->medal_timer * 30.0f / 39.0f);
            s2 = sinf(s->medal_timer * 30.0f / 67.0f);
            rot[0] = (s1 * 2.5f + s2 * 1.2f) * 0.8f;
            s3 = sinf(s->medal_timer * 30.0f / 47.0f);
            s4 = sinf(s->medal_timer * 30.0f / 53.0f);
            rot[1] = f2 + (s3 * 2.5f + s4 * 1.1f) * 0.8f;
            rot[2] = 0.0f;
            m = s->medal->mesh.mtx;
            mesh = &s->medal->mesh;
            buildScaleMat34(m, f1, f1, f1);
            rotateMat34X(m, rot[0]);
            // needed to match: mesh->mtx (not m) loads a0 before the conditional, as the target does
            rotateMat34Y(mesh->mtx, rot[1] + (n ? 0.0f : 180.0f));
            translateMat34(mesh->mtx, 0.0f, 0.0f, 1.0f);
            if ((s->medal->mesh.next_meshdef0_pointer = (struct meshdef0 *)*ctx->overlayList) != NULL) {
                s->medal->mesh.next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)&s->medal->mesh;
            }
            *ctx->overlayList = &s->medal->mesh;
            s->medal->mesh.prev_meshdef0_pointer = NULL;
            if (s->medalModel != NULL) {
                (*s->medalModel)->light = &gPauseMedalLights;
                rot[0] = cosf(s->medal_timer * 30.0f * 1.1f * 3.1415927f / 180.0f) * 0.1f;
                rot[1] = sinf(s->medal_timer * 30.0f * 1.3f * 3.1415927f / 180.0f) * 0.1f;
                rot[2] = sinf(s->medal_timer * 30.0f * 3.1415927f / 180.0f) * 0.1f - 0.0f; // target subtracts 0.0f
                computeEnvMapUvs((struct OverlayMeshModel *)*s->medalModel,
                                                   (f32 *)s->medal->mesh.mtx, rot);
            }
            ctx->ui->unk04 = NULL;
        }
    }
}

void spawnHudNpc(void) {
    s32 i;
    u32 objectiveCount;

    objectiveCount = 0;
    for (i = 0; i < 4; i++) {
        if (missionObjectiveTextIds[gCurrentLevel][i] != 0) objectiveCount++;
    }
    gMissionState.numMissionObjectives = objectiveCount;
    gHudNpcSlot = spawnNpcOfType(handleHUD, NULL, 4U, 0x64U);
}

void resetHudLivesAndRadar(void) {
    slotDispatcherIter(gHudNpcSlot, 0xC, NULL);
    recenterRadarOnPlayerCraft();
}

void startHudScreenFade(struct rgba *color, f32 rate) {
    gHudFadeColor = *color;
    slotDispatcherIter(gHudNpcSlot, 5, (UNIDENTIFIED_TYPE *)&rate);
}

void setCockpitPartTexture(struct CockpitPartView *part, u16 texId, struct rgba *color) {
    if (texId != 0xFFFF) {
        part->materialIndex = texId << 16;
        part->faceFlags &= ~0x100;
        part->color = *color;
    } else {
        part->faceFlags |= 0x100;
    }
}

f32 getPlayerHealthPercentage(s32 player) {
    if ((gPlayers[player].inner.currentHealth <= 0.0f)) {
        return 0.0f;
    } else {
        return gPlayers[player].inner.currentHealth / gPlayers[player].inner.maxHealth;
    } 
}

s32 probeNumberedAssetFilename(char *path, char *basePath, s32 variant) {
    s32 i;
    char *fileName;
    char savedChar;

    if (basePath != NULL) {
        rs_strcpy(path, basePath);
    }
    i = 0;
    fileName = path;
    for (; path[i] != '\0'; i++) {
        if (path[i] == '/') fileName = &path[i + 1];
    }
    savedChar = *fileName;
    *fileName = variant + '0';
    if (get_manifest_entry_type(gDataManifestSlot, path) != 1) {
        *fileName = savedChar;
        return 0;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/hud_and_pause_menu", fake_func_800C41AC);

// Garbage words in the .rodata alignment padding after drawPauseMenu's last literal (1.3f).
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0xA3C20000\n"
        ".word 0x93C20000\n"
        ".section .text\n");
#endif
