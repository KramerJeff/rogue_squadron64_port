// The cutscene player (cinematic overlay). cinematicLoopBody(level, type, controller) loads "cuts/id<level>_<type>"
// (cuts_file_constant: scene objects, sorted events, camera track sets, key tracks), builds a CutsceneEntry per
// object, then each frame samples the camera and object tracks, fires due events (speech, songs, sfx, effects,
// camera switches), ticks the effect slots (CutsceneEffectSlot) and draws, until the end or a skip starts the fade.
// Special cutscenes: level 0x13 is the boot logo sequence (tickLogoCutscene), level 3 the ending with the medal
// (playEndingCutscene / tickEndingCutscene). Other entry points: getCutsceneDestroyedModel, getCutsceneCameraPos.
#include "common.h"
#include "main/streamed_voices_3d_audio.h"
#include "common_types.h"

#include "PR/os.h"
#include "compiler/gcc/string.h"

#include "cheat_codes.h"
#include "dat.h"
#include "game_settings.h"
#include "levels.h"

#include "PR/ultratypes.h"
#include "hmp.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/main_heap.h"
#include "main/string_utils.h"
#include "main/display_list_builder.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/video_scheduler.h"
#include "main/lookup_tables_asset_load.h"
#include "game_config.h"
#include "main/npc_slots.h"
#include "main/npc_spawn_groups.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/audio_listener_snd_load.h"
#include "main/heavy_mech_effects.h"
#include "cinematic_overlay/cutscene_player.h"
#include "textures.h"
#include "main/random_numbers.h"
#include "main/mesh_objects.h"
#include "main/debris_npcs.h"
#include "main/craft_npc_spawning.h"
#include "main/musyx_synth.h"
#include "main/speech_playback.h"
#include "main/animation_phase_pools.h"
#include "main/model_projection_helpers.h"
#include "main/controller_si_polling.h"
#include "main/scene_bss_clear.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "main/voice_subtitles.h"
struct account_data;
#include "main/game_settings_save.h"
#include "common_variables.h"
#include "main/controller_input.h"
#include "main/random_effect_npcs.h"
#include "main/main_game_loop.h"
#include "main/npc_cues_emitters.h"
#include "main/explosion_effects.h"
#include "main/song_sequencer.h"
#include "main/resource_tracking.h"
#include "main/model_animation.h"
#include "main/boot_threads.h"
#include "main/snd_file_parsing.h"
#include "main/matrix_frame_math.h"
#include "main/world_devastator.h"
#include "main/texture_loader.h"
#include "main/text_files.h"
#include "main/asset_dma_manifest.h"

struct cutsceneIdMapEntry {
    u16 songId;  /* song id used by the events */
    u16 groupId; /* the sound group (snd section) it lives in */
};

struct CutsceneAssetPath {
    char path[0x20]; /* 0x00 */
    char name[0x10]; /* 0x20 */
    f32 lodDistances[3];    /* 0x30 */
    char anim[0x18]; /* 0x3C */
    f32 scale;       /* 0x54 */
    u32 flags;       /* 0x58 */
}; // size = 0x5C

struct CutsceneSlotOffset {
    u16 unk00;   /* 0x00 */
    u16 shadowType; /* 0x02 */
    f32 halfWidth;  /* 0x04 */
    f32 halfLength; /* 0x08 */
    f32 x;       /* 0x0C */
    f32 z;       /* 0x10 */
}; // size = 0x14

struct CinematicVideoMode {
    u16 lutSize;
    u16 textureArenaKb;
    u16 dlPoolKb;
    u16 outBufKb;
};

struct CinematicVec3 {
    f32 x;
    f32 y;
    f32 z;
};

struct CinematicListNode {
    struct CinematicListNode *next; /* 0x00 */
    struct CinematicListNode *prev; /* 0x04 */
    struct CutsceneSceneNode *parent; /* 0x08 */
    struct CutsceneSceneNode *child;  /* 0x0C */
    struct meshdef1 *mesh;          /* 0x10 */
    s32 unk14;                      /* 0x14 */
    s32 unk18;                      /* 0x18 */
    Mat4x3 matrix;                 /* 0x1C */
};
_Static_assert(offsetof(struct CinematicListNode, matrix) == offsetof(struct meshdef0_inner, mtx), "CinematicListNode matrix");
_Static_assert(offsetof(struct CinematicListNode, mesh) == offsetof(struct meshdef0_inner, meshdef1_pointer), "CinematicListNode mesh");

struct CinematicDispatchLink {
    s32 count; /* clear rectangles in use */
    void *rects;
};

struct CinematicDispatchCtx {
    void *sceneHead;                     /* 0x00 */
    void **renderLists[4];              /* 0x04 */
    struct CinematicDispatchLink *clearRects; /* 0x14 */
    Mat4x3 cameraFrame;                   /* 0x18 */
    struct meshdef1 *rootMesh;          /* 0x48 */
};

struct CutsceneWingMove {
    f32 fromAngle;  /* wing angle the move starts at */
    f32 toAngle;
    f32 startTime;  /* cutscene t (0..1) */
    f32 endTime;
    u16 entry;      /* gCutsceneEntries index */
    u8 active;
    u8 pad13;
};

// gCutsceneBurstForceField: an emitter force field (addEmitterForceField), as UnkSparkForceField in explosion_effects.c.
struct CutsceneForceField {
    u8 pad00[0xC];
    s32 forceX; /* 0x0C */
    f32 forceY; /* 0x10 */
    s32 forceZ; /* 0x14 */
    u8 pad18[0x8];
    u8 inactive;  /* 0x20 */
};

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", D_cinematic_overlay_800A5130);

char *cutsceneTypeStrings[] = { "intro", "extro", "special" };
s32 gCutsceneSongFadeTime = 1000;
f32 endingMedalTintColors[][3] = {
    { 1.17f, 0.7f, 0.49f },
    { 1.4f, 1.4f, 1.4f },
    { 1.7f, 1.19f, 0.0f },
};
u8 gBackdropTextureSlot = 0;
u16 cutsceneSfxIds[] = {
    0x2D, 0x2C, 0x2B, 0x2A, 0x29, 0x28, 0x27, 0x26, 0x25, 0x24,
    0x23, 0x22, 0x21, 0x20, 0x1F, 0x1E, 0x1D, 0x1C, 0x1B, 0x1A,
    0x19, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 0x10,
    0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x06,
    0x05, 0x04, 0x03, 0x02, 0x01, 0x66, 0x65, 0x64, 0x63, 0x62,
    0x61, 0x60, 0x5F, 0x5E, 0x5D, 0x5C, 0x5B, 0x5A, 0x59, 0x58,
    0x57, 0x56, 0x55, 0x54, 0x53, 0x52, 0x51, 0x50, 0x4F, 0x4E,
    0x4D, 0x4C, 0x4B, 0x4A, 0x49, 0x48, 0x47, 0x46, 0x45, 0x44,
    0x43, 0x42, 0x41, 0x40, 0x3F, 0x3E, 0x3D, 0x3C, 0x3B, 0x3A,
    0x39, 0x38, 0x37, 0x36, 0x35, 0x34, 0x33, 0x32, 0x31, 0x30,
    0x2F, 0x2E,
};
struct cutsceneIdMapEntry gCutsceneIdMappingTable[] = {
    { 0x5C, 0x1F }, { 0x61, 0x23 }, { 0x35, 0x1D }, { 0x30, 0x18 }, { 0x2E, 0x17 }, { 0x2D, 0x16 },
    { 0x2C, 0x15 }, { 0x21, 0x0F }, { 0x20, 0x0F }, { 0x19, 0x0A }, { 0x18, 0x0A }, { 0x16, 0x09 },
    { 0x15, 0x09 }, { 0x0E, 0x06 }, { 0x0D, 0x06 }, { 0x0C, 0x05 }, { 0x0B, 0x05 }, { 0x07, 0x04 },
    { 0x06, 0x04 }, { 0x05, 0x03 }, { 0x04, 0x03 }, { 0x03, 0x03 }, { 0x02, 0x02 }, { 0x00, 0x00 },
    { 0x23, 0x10 }, { 0x22, 0x10 }, { 0x12, 0x08 }, { 0x11, 0x08 }, { 0x10, 0x07 }, { 0x0F, 0x07 },
    { 0x37, 0x1D }, { 0x36, 0x1D }, { 0x2F, 0x17 }, { 0x24, 0x11 }, { 0x1D, 0x0C }, { 0x1C, 0x0C },
    { 0x14, 0x08 }, { 0x13, 0x08 }, { 0x0A, 0x04 }, { 0x09, 0x04 }, { 0x08, 0x04 }, { 0x4C, 0x1E },
    { 0x43, 0x1E }, { 0x42, 0x1E }, { 0x40, 0x1E }, { 0x3F, 0x1E }, { 0x3E, 0x1E }, { 0x5A, 0x1E },
    { 0x59, 0x1E }, { 0x58, 0x1E }, { 0x57, 0x1E }, { 0x56, 0x1E }, { 0x55, 0x1E }, { 0x54, 0x1E },
    { 0x53, 0x1E }, { 0x52, 0x1E }, { 0x51, 0x1E }, { 0x50, 0x1E }, { 0x4F, 0x1E }, { 0x4E, 0x1E },
    { 0x4D, 0x1E }, { 0x4B, 0x1E }, { 0x4A, 0x1E }, { 0x49, 0x1E }, { 0x48, 0x1E }, { 0x47, 0x1E },
    { 0x46, 0x1E }, { 0x45, 0x1E }, { 0x44, 0x1E }, { 0x41, 0x1E }, { 0x3D, 0x1E }, { 0x5B, 0x1E },
    { 0x5D, 0x20 }, { 0x60, 0x22 }, { 0x5F, 0x21 }, { 0x5E, 0x20 }, { 0x1E, 0x0D }, { 0x25, 0x12 },
    { 0x27, 0x12 }, { 0x01, 0x01 }, { 0x33, 0x1B }, { 0x32, 0x1A }, { 0x34, 0x1C }, { 0x31, 0x19 },
    { 0x1A, 0x0B }, { 0x1B, 0x0B }, { 0x1F, 0x0E }, { 0x29, 0x13 }, { 0x2B, 0x14 }, { 0x38, 0x1D },
    { 0x39, 0x1D }, { 0x3A, 0x1D }, { 0x3B, 0x1D }, { 0x3C, 0x1D },
};
struct CutsceneAssetPath gCutsceneAssetPaths[] = {
    { "", "awing", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "vwing", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "xwing", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "ywing", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "snowspeeder", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "falcon", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "", "koelsch", { 1000.0f, 1000.0f, 1000.0f }, "", 0.0f, 0x67 },
    { "imp_stuff/tiefighter", "tie_fighter", { 8.0f, 22.0f, 1000.0f }, "", 0.0f, 0x46 },
    { "imp_stuff/tiebomber", "tie_bomber", { 8.0f, 22.0f, 1000.0f }, "", 0.0f, 0x46 },
    { "imp_stuff/tieinter", "tie_inter", { 8.0f, 22.0f, 1000.0f }, "", 0.0f, 0x46 },
    { "imp_stuff/tie_d", "tie_d", { 8.0f, 22.0f, 1000.0f }, "", 0.0f, 0x46 },
    { "imp_stuff/atat", "atat", { 8.0f, 22.0f, 1000.0f }, "imp_stuff/atat_walk", 0.0f, 0x44 },
    { "imp_stuff/atst", "atst", { 8.0f, 22.0f, 1000.0f }, "imp_stuff/atst_walk", 432.0f, 0x44 },
    { "reb_stuff/atpt_i_hi", "atpt_imp", { 8.0f, 22.0f, 1000.0f }, "reb_stuff/atpt_walk", 0.0f, 0x44 },
    { "imp_stuff/wrld_dvstr", "wrld_dvstr", { 1000.0f, 1000.0f, 1000.0f }, "", 10.0f, 0x44 },
    { "imp_stuff/shuttle", "imp_shuttle", { 1000.0f, 1000.0f, 1000.0f }, "", 0.8f, 0x46 },
    { "imp_stuff/hvyshut", "v_hls_hi", { 1000.0f, 1000.0f, 1000.0f }, "", 0.0f, 0x46 },
    { "imp_stuff/raptor", "raptor", { 1000.0f, 1000.0f, 1000.0f }, "", 0.7f, 0x46 },
    { "imp_stuff/train", "tr_engine", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "imp_stuff/train", "tr_defense", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "imp_stuff/train", "tr_container", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "reb_stuff/r_train", "r_tr_engine", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "reb_stuff/r_train", "r_tr_dst", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "reb_stuff/r_train", "r_tr_cargo", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x44 },
    { "reb_stuff/r_transp", "reb_transport", { 1000.0f, 1000.0f, 1000.0f }, "", 1.0f, 0x44 },
    { "", "v_spd_hi", { 3.0f, 8.0f, 1000.0f }, "", 0.2f, 0x44 },
    { "gnrc_stuff/cloudcar", "v_tcc_hi", { 1000.0f, 1000.0f, 1000.0f }, "", 1.0f, 0x40 },
    { "frontend/end_medal/end_medal", "end_medal", { 1000.0f, 1000.0f, 1000.0f }, "", 1.2f, 0x18 },
    { "", "t16", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x61 },
    { "frontend/factor/factor", "factor", { 1000.0f, 1000.0f, 1000.0f }, "", 1.0f, 0x8 },
    { "imp_stuff/gun_turret", "i_gtu_hi", { 1000.0f, 1000.0f, 1000.0f }, "", 0.0f, 0x40 },
    { "", "***", { 3.0f, 8.0f, 1000.0f }, "", 0.0f, 0x0 },
};
struct CutsceneSlotOffset cutsceneAssetShadowParams[] = {
    { 0, 0, 0.3f, 0.35f, 0.0f, 0.0f },
    { 0, 1, 0.3f, 0.35f, 0.0f, 0.0f },
    { 0, 2, 0.3f, 0.35f, 0.0f, 0.0f },
    { 0, 3, 0.3f, 0.35f, 0.0f, 0.0f },
    { 0, 4, 0.185f, 0.185f, 0.0f, 0.0f },
    { 0, 5, 0.225f, 0.225f, 0.0f, 0.0f },
    { 0, 8, 0.225f, 0.225f, 0.0f, 0.0f },
    { 0, 9, 0.35f, 0.35f, 0.0f, 0.0f },
    { 0, 9, 0.35f, 0.35f, 0.0f, 0.0f },
    { 0, 7, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 9, 0.35f, 0.35f, 0.0f, 0.0f },
    { 0, 11, 0.45f, 0.8f, 0.0f, 0.0f },
    { 0, 11, 0.5f, 0.85f, 0.0f, 0.1f },
    { 0, 11, 0.2f, 0.35f, 0.0f, 0.0f },
    { 0, 11, 0.125f, 0.125f, 0.0f, 0.0f },
    { 0, 10, 1.0f, 0.9f, 0.0f, 0.0f },
    { 0, 10, 0.5f, 0.5f, 0.0f, 0.0f },
    { 0, 11, 0.3f, 0.8f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.8f, 2.2f, 0.0f, 0.0f },
    { 0, 11, 0.35f, 1.2f, 0.0f, 0.0f },
    { 0, 10, 0.1f, 0.3f, 0.0f, 0.0f },
    { 0, 11, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 10, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 10, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 10, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 10, 0.25f, 0.25f, 0.0f, 0.0f },
    { 0, 10, 0.4f, 0.4f, 0.0f, 0.0f },
};
struct CinematicVideoMode cutsceneViSettings[][20] = {
    {
        { 0x200, 0x244, 0x140, 0x80 },
        { 0x200, 0x244, 0x118, 0x80 },
        { 0x200, 0x212, 0xFA, 0x80 },
        { 0x200, 0x212, 0x122, 0x80 },
        { 0x226, 0x230, 0x17C, 0x80 },
        { 0x200, 0x212, 0x154, 0x80 },
        { 0x200, 0x2C1, 0x186, 0x40 },
        { 0x200, 0x244, 0x172, 0x80 },
        { 0x200, 0x271, 0x172, 0x80 },
        { 0x200, 0x276, 0x140, 0x80 },
        { 0x200, 0x280, 0x17C, 0x80 },
        { 0x200, 0x276, 0x1AE, 0x80 },
        { 0x200, 0x244, 0x140, 0x80 },
        { 0x200, 0x276, 0x17C, 0x80 },
        { 0x200, 0x212, 0x118, 0x80 },
        { 0x200, 0x23A, 0x1A4, 0x40 },
        { 0x200, 0x1F4, 0x12C, 0x80 },
        { 0x200, 0x1F4, 0x12C, 0x80 },
        { 0x200, 0x1F4, 0x12C, 0x80 },
        { 0x200, 0x1F4, 0x12C, 0x80 },
    },
    {
        { 0x200, 0x244, 0x136, 0x80 },
        { 0x200, 0x212, 0xDC, 0x80 },
        { 0x200, 0x212, 0xDC, 0x80 },
        { 0x200, 0x1D6, 0x15E, 0x80 },
        { 0x200, 0x212, 0x168, 0x80 },
        { 0x200, 0x212, 0x12C, 0x80 },
        { 0x200, 0x2C1, 0x1AE, 0x40 },
        { 0x200, 0x212, 0x122, 0x80 },
        { 0x200, 0x212, 0x104, 0x80 },
        { 0x200, 0x212, 0x104, 0x80 },
        { 0x200, 0x280, 0x14A, 0x80 },
        { 0x200, 0x244, 0x122, 0x80 },
        { 0x200, 0x25D, 0x136, 0x80 },
        { 0x200, 0x276, 0x186, 0x80 },
        { 0x200, 0x212, 0x10E, 0x80 },
        { 0x200, 0x212, 0xFA, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
    },
    {
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x212, 0x154, 0x30 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x1F4, 0x190, 0x80 },
        { 0x200, 0x320, 0x14A, 0x30 },
    },
};
u16 cutsceneLevelMaxGridCells[] = {
    0x28A, 0x258, 0x258, 0x258, 0x258, 0x258, 0x230, 0x2BC, 0x1F4, 0x1F4,
    0x258, 0x226, 0x21C, 0x23F, 0x258, 0x258, 0x258, 0x258, 0x258, 0x190,
};
struct CinematicBackdropView *gCutsceneFadeOverlay = NULL;
u8 gCutsceneFadeHoldFrames = 0;
u16 D_cinematic_overlay_800B093A = 0x25C8;

struct CinematicVec3 gCutsceneCameraPos;
struct CinematicVec3 gCutsceneEntryPos;
struct game_config gCutsceneSavedBootConfig;
u8 gCutsceneBlankFrames;
u16 gCutsceneViewWidth;
u16 gCutsceneViewHeight;
u16 gCutsceneScreenHeight;
u16 gCutsceneLetterboxHeight;
void *gCutsceneRenderLists[4];
struct CinematicDispatchLink gCutsceneClearRectList;
u8 D_cinematic_overlay_800B09D8[8];
u8 gCutsceneClearRects[0x20];
struct CinematicDispatchCtx gCutsceneRenderMsg;
struct meshdef1 gCutsceneRootMesh;
struct CinematicListNode gCutsceneRootNode;
struct UiLookupTable *gCutsceneOverlayList;
struct UiLookupTable *gCutsceneBackdropList;
struct CinematicBackdropView *gCutsceneBackdropNin;
struct CinematicBackdropView *gCutsceneBackdropF5;
struct CinematicBackdropView *gCutsceneBackdropFactor;
struct CinematicBackdropView *gCutsceneBackdropBigCor;
u8 gCutsceneYwingCockpitVisible;
u8 *gCutsceneYwingCockpit;
u8 gCutsceneEndRequested;
u8 gCutsceneSkipShadowListHead;
u8 gEndingMedalTier;
u8 gCutsceneDestroyedBuildingCount;
u16 gCutsceneNextEvent;
u16 gCutsceneLinearTracks;
u16 gCutsceneUseDestroyedModels;
s32 gCutsceneFrame;
f32 gCutsceneTime;
f32 gEndingMedalScale;
struct rgba gEndingMedalTint;
u8 D_cinematic_overlay_800B0B38[8];
void *gCutsceneAssetAnims[32];
struct CutsceneWingMove gCutsceneWingMoves[16];
struct CutsceneEffectSlot gCutsceneEffectSlots[0x40];
struct CutsceneEntry *gCutsceneEntries;
struct cuts_file_constant *gCurrentCutsceneFile;
u8 D_cinematic_overlay_800B1908[8];
struct CameraObject gCutsceneCamera;
Vec3f *gCutsceneCameraPosPtr;
s32 gCutsceneSongHandles[4];
s32 gCutsceneSfxHandles[4];
u8 gCutsceneSongVolume;
u8 D_cinematic_overlay_800B1A38[8];
struct CinematicVec3 gCutsceneListenerPrevPos;
u8 gCutsceneAudioListener[0x90];
u8 *gCutsceneSparkPalettes[3];
struct CutsceneForceField gCutsceneBurstForceField;
u8 D_cinematic_overlay_800B1B18[8];
u16 gCutsceneEnvMapNormalCacheIds[64];
Vec3f gCutsceneEnvMapNormalCache[64];
s32 gCutsceneLoadedSongIds[16];
s32 gCutsceneSndSectionCount;
s32 gCutsceneLoadedSongCount;
f32 gCutsceneFadeRate;

struct CutsceneSceneNode;
struct CinematicListNode;
struct CinematicRenderCtx;
struct CinematicViewport;
struct CinematicViewSetup;
struct CinematicVec3;

// The cutscene's per-frame context on cinematicLoopBody's stack: the scene list head first, then the
// view setup, render context and dispatch state the callees read through their own views of it.
struct CinematicViewSetup {
    void *scene;
    void *lights;
    void *lateSubtitles;
    void *earlySubtitles;
    s32 width;
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;
    f32 nearZ;
    f32 farZ;
    Mat4x3 mtx;
};

struct CinematicLoopCtx {
    struct CutsceneSceneNode *head; /* 0x00 */
    u8 pad04[sizeof(struct CinematicViewSetup) - sizeof(void *)];
}; // size = 0x60

extern s32 gMissionDifficulty;
extern u8 gEndingCutsceneActive;
extern u8 gCutsceneIsExtro;

void initCutsceneVideo(struct CinematicViewSetup *view, u8 level, u8 type);
struct CinematicVec3 *updateCutsceneCamera(u8 *ctx, struct cuts_file_constant *cutscene, u8 camera, Mat4x3 matrix, f32 t);
void startCutsceneEntrySounds(struct cuts_file_constant *cutscene, Mat4x3 camera);
s32 advanceCutsceneFadeOut(void *overlayList, void *ctx, f32 dt);
void startCutsceneFadeOut(struct UiLookupTable *overlayList, struct CinematicViewport *viewport, f32 fadeTime);
u8 spawnCutsceneEffectsAndCues(struct cuts_file_constant *file, u32 frame, u8 cue, f32 t, u8 silent);
void initCutsceneRenderMsg(void *sceneHead, Mat4x3 camera);
void buildCutsceneSceneGraph(struct CutsceneSceneNode **head, struct cuts_file_constant *cutscene, f32 t, f32 dt);
void tickCutsceneEffectSlots(struct CutsceneSceneNode **head, f32 dt);
void updateCutsceneAudio(struct cuts_file_constant *cutscene, Mat4x3 camera, f32 dt);
void drawCutsceneFrame(struct CinematicRenderCtx *view, u8 level);

void cinematicLoopBody(u16 level, u8 type, u8 controller) {
    struct CinematicLoopCtx ctx;
    f32 dtArg;
    u8 savedFlag;
    u8 savedMusic;
    u8 savedSfx;
    u8 savedSpeech;
    s8 cue;
    s32 k;
    u8 skip;
    u8 pressed;
    u8 done;
    u32 cutType;
    s32 unlockBit;
    u8 isEnding;
    f32 dt;
    f32 t;
    f32 speed;
    f32 r;
    s32 extroBit;
    struct CinematicVec3 *slots;

    if (!shouldShowCutsceneForLevelStage(level, type)) {
        return;
    }
    if (type == 0) {
        rs64_milestone("level_cutscene");
    } else if (type == 1) {
        rs64_milestone("extro_cutscene");
    }
    savedFlag = gGameSettings.unlockAndSettingsFlags[1] & 1;
    savedMusic = gGameSettings.musicVolume;
    savedSfx = gGameSettings.soundFxVolume;
    savedSpeech = gGameSettings.speechVolume;
    if (type == 2 || (gGameSettings.unlockAndSettingsFlags[1] & 0x20)) {
        gGameSettings.musicVolume = 0x7F;
        gGameSettings.soundFxVolume = 0x7F;
        gGameSettings.speechVolume = 0x7F;
        if (gGameSettings.expansionPakPresent != 0) {
            gGameSettings.unlockAndSettingsFlags[1] |= 1;
        }
        applyVolumeSettingsToMixer();
    }
    gGameSettings.currentLevel = gCurrentLevel = level;
    gMissionDifficulty = 0;
    gCutsceneLinearTracks = 0;
    gCutsceneTime = 0.0f;
    gCutsceneDestroyedBuildingCount = 0;
    gFrameCounter = 0;
    gCutsceneBlankFrames = 3;
    gCinematicActive = 1;
    gCutsceneIsExtro = type == 1;
    isEnding = 0;
    if (type == 2) {
        isEnding = level == 3;
    }
    gEndingCutsceneActive = isEnding;
    gCutsceneEndRequested = 0;
    gCutsceneUseDestroyedModels = 0;
    gCutsceneYwingCockpitVisible = 0;
    gCutsceneSkipShadowListHead = 0;
    gMissionElapsedTime = 0.0f;
    initCutsceneVideo((struct CinematicViewSetup *)&ctx, level, type);
    setupCutsceneLevel(level, type);
    loadYwingCockpit(level, type);
    gCurrentCutsceneFile = load_cutscene(level, type);
    resetCutsceneWingMoves();
    cue = 0;
    clearCutsceneEffectSlots();
    speed = 1.0f;
    t = 0.0f;
    gCutsceneFrame = 0;
    for (; cue < 6; cue++) {
        if (gCurrentCutsceneFile->cameras[cue].tracks[0] != 0) {
            break;
        }
    }
    ctx.head = NULL;
    for (k = 3; k >= 0; k--) {
        gCutsceneRenderLists[k] = 0;
    }
    cutType = type;
    slots = updateCutsceneCamera((u8 *)&ctx, gCurrentCutsceneFile, cue, gCutsceneCamera.mtx.m, 0.0f);
    gCutsceneCameraPosPtr = (Vec3f *)slots;
    startCutsceneEntrySounds(gCurrentCutsceneFile, gCutsceneCamera.mtx.m);
    for (;;) {
        dt = cinematicComputeDt();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gCutsceneTime += dt;
        gMissionElapsedTime += dt;
        if ((u8)advanceCutsceneFadeOut(gCutsceneOverlayList, &ctx, dt)) {
            break;
        }
        r = getCutsceneFadeVolume();
        if (r != 1.0f) {
            applySpeechVolumeScalar(r);
        }
        t += dt * speed / gCurrentCutsceneFile->duration;
        t = (t < 0.99995f) ? t : 0.99995f;
        gCutsceneFrame = t * gCurrentCutsceneFile->framesPerSecond * gCurrentCutsceneFile->duration;
        if (cutType != 2) {
            if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
                skip = 1;
            } else if (cutType == 0) {
                unlockBit = level + 6;
                skip = isUnlockBitSet(unlockBit);
            } else {
                do {
                    extroBit = level + 0x16;
                    skip = isUnlockBitSet(extroBit);
                } while (0);
            }
        } else {
            skip = 0;
            if (level == 0x13 && gCutsceneFrame >= 0x5F) {
                unlockBit = 0;
                skip = isUnlockBitSet(unlockBit);
            }
        }
        if (gEndingCutsceneActive != 0) {
            switch (gEndingMedalTier) {
                case 0:
                    if (gCutsceneFrame >= 0x222) {
                        gCutsceneEndRequested = 1;
                    }
                    break;
                case 1:
                    if (gCutsceneFrame >= 0x222) {
                        gCutsceneEndRequested = 1;
                    }
                    break;
                case 2:
                    if (gCutsceneFrame >= 0x47F) {
                        gCutsceneEndRequested = 1;
                    }
                    break;
            }
        }
        if (gGameSettings.unlockAndSettingsFlags[1] & 0x400) {
            skip = 1;
        }
        if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
            skip = 1;
        }
        pressed = 0;
        if (skip) {
            pressed = (getControllerNewButtonsPressed(controller) & 0x9000) != 0;
        }
        skip = pressed;
        if ((gGameSettings.unlockAndSettingsFlags[1] & 0x420) && skip) {
            gGameSettings.unlockAndSettingsFlags[1] |= 0x800;
        }
        done = 0;
        if (skip || gCutsceneEndRequested) {
            done = 1;
        }
        skip = done;
        if (((u32)gCutsceneFrame >= gCurrentCutsceneFile->frameCount - 10 || skip) && !(u8)isCutsceneFadeOutStarted()) {
            // needed to match: the fade time as a ternary in the argument list (a fadeTime local set by an if
            // leaves %hi(D_800B0AFC) in v0 and swaps the t0/t1 reloads; this way it is reloaded in t1 as in the target)
            startCutsceneFadeOut(gCutsceneOverlayList, (struct CinematicViewport *)&ctx,
                                 gEndingCutsceneActive != 0 ? 6.0f : 16.0f);
            sndVolume(0, gEndingCutsceneActive ? 0x546 : 0x12C, 0xFD);
            sndVolume(0, 0x12C, 0xFE);
        }
        waitForPrevFrameDone();
        cue = spawnCutsceneEffectsAndCues(gCurrentCutsceneFile, gCutsceneFrame, cue, t, 0);
        slots = updateCutsceneCamera((u8 *)&ctx, gCurrentCutsceneFile, cue, gCutsceneCamera.mtx.m, t);
        gCutsceneCameraPosPtr = (Vec3f *)slots;
        initCutsceneRenderMsg(&ctx, gCutsceneCamera.mtx.m);
        buildCutsceneSceneGraph(&ctx.head, gCurrentCutsceneFile, t, dt);
        tickCutsceneWingMoves(t);
        tickCutsceneEffectSlots(&ctx.head, dt);
        updateCutsceneEntryEmitters(gCurrentCutsceneFile, dt);
        dtArg = dt;
        slotDispatcherIter(gNpcCategoryHeads[6], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[8], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[10], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[3], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[4], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[7], 3, &dtArg);
        slotDispatcherIter(gNpcCategoryHeads[27], 3, &dtArg);
        updateWaterWaves(dt);
        tickAnimatedTextures(dt);
        updateTerrainTextureAnims(dt);
        if (cutType == 2) {
            if (level != 3) {
                if (level == 0x13) {
                    speed = tickLogoCutscene(gCutsceneFrame);
                }
            } else {
                tickEndingCutscene(gCutsceneFrame, dt);
            }
        }
        updateActiveGridCellState(*gCutsceneCameraPosPtr);
        renderCutsceneNpcs((struct CinematicListNode **)&ctx, level);
        tickSpeechSubsystem(dt);
        tickVoiceSubtitleDisplay(dt);
        updateCutsceneAudio(gCurrentCutsceneFile, gCutsceneCamera.mtx.m, dt);
        frameStartReset();
        drawCutsceneFrame((struct CinematicRenderCtx *)&ctx, level);
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    bufferArbiterProducerScanWait();
    removeCutsceneFadeOut(gCutsceneOverlayList, &ctx);
    silenceAndFreeSndData();
    noopHandler_800AEB30(gCurrentCutsceneFile);
    cinematicShutdownAudioAndAssets();
    freeCutsceneResources();
    if (type == 2 || (gGameSettings.unlockAndSettingsFlags[1] & 0x20)) {
        gGameSettings.musicVolume = savedMusic;
        gGameSettings.soundFxVolume = savedSfx;
        gGameSettings.speechVolume = savedSpeech;
        applyVolumeSettingsToMixer();
        gGameSettings.unlockAndSettingsFlags[1] &= ~1;
        if (savedFlag) {
            gGameSettings.unlockAndSettingsFlags[1] |= 1;
        }
    }
    gCinematicActive = 0;
    gCutsceneIsExtro = 0;
    gEndingCutsceneActive = 0;
    if (type == 2 && level == 0x13) {
        setUnlockBitAndPersist(0);
    }
    if (!(gGameSettings.unlockAndSettingsFlags[1] & 0x20) && type != 2) {
        if (type == 0) {
            unlockBit = level + 6;
        } else {
            unlockBit = level + 0x16;
        }
        setUnlockBitAndPersist(unlockBit);
    }
    releaseOverlayGapHeap();
}

struct cuts_file_constant *load_cutscene(u8 level_id, u8 cutscene_type) {
    char path[0x20];
    u32 end;
    u32 i;
    struct cuts_file_constant *file;

    sprintf(path, "cuts/id%d_%s", level_id, cutsceneTypeStrings[cutscene_type]);
    file = load_asset_with_malloc_flags(path, 0x10U);
    {
        extern s32 gDataManifestSlot;
        rs64_cuts_swap((u8 *)file, get_asset_size_extra(gDataManifestSlot, path));
    }
    processCutsceneActions(file, gGameSettings.vehicleId);
    gCutsceneNextEvent = 0;
    if (level_id == LEVEL_LOGO) {
        if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_KOELSCH) {
            // These memcpy's get compiled out entirely, the loop inside them
            // gets unrolled too. I was not expecting that.
            memcpy(file->entries[0x20].name, "pl_crafts/vwing", 0x10);
            memcpy(file->entries[0x23].name, "pl_crafts/vwing", 0x10);
        }
    }
    gCutsceneEntries = rs_malloc(file->entryCount * sizeof(struct CutsceneEntry), 0x10U);
    rs_memset(gCutsceneEntries, 0U, file->entryCount * sizeof(struct CutsceneEntry));
    for (i = 0; i < file->entryCount; i++) {
        gCutsceneEntries[i].disabled = 0;
        gCutsceneEntries[i].animSpeed = 5.0f;
        gCutsceneEntries[i].emitterSlot = 0xFFFF;
        setMat34Identity(gCutsceneEntries[i].worldMatrix);
        end = strlen(file->entries[i].name) - 1;
        gCutsceneEntries[i].nameEnd = end;
        if (rs_strcmp(file->entries[i].name, "pl_crafts/t16") == 0) continue;
        if (!((u32)(file->entries[i].name[(s32)end] - 48) < 0xAU)) continue;

        while (((u32)(file->entries[i].name[(s32)end] - 48) < 0xAU) || (file->entries[i].name[(s32)end] == '_')) {
            end--;
        }
        gCutsceneEntries[i].nameEnd = end;
    }
    cuts_0058_bubble_sort(file);
    spawnCutsceneObjectsFromList(file, level_id, 0U);
    initWaterSprayEffectAndSfx();
    spawnCutsceneObjectsFromList(file, level_id, 1U);
    if (level_id != LEVEL_TALORAAN) {
        loadLevelTextureCache(0x5DC0);
    }
    initCutsceneAudioChannels(file);
    for (i = 0; i < 4; i++) {
        gCutsceneSongHandles[i] = -1;
        gCutsceneSfxHandles[i] = -1;
    }
    return file;
}

struct CinematicTrackKey {
    f32 v[3];
}; // size = 0xC


// Linear sample of a key track at time t (keys sorted by v[2]); writes the value and returns the key index.
// The inline is needed: &vals[i] must be computed before the key search, as the call argument.
static inline u16 sampleTrackKey(struct CinematicTrackKey *keys, f32 t, f32 *out) {
    u16 k = 0;

    while (keys[k].v[2] <= t) {
        k++;
    }
    if (k != 0) {
        k--;
    }
    *out = (t - keys[k].v[2]) * keys[k].v[1] + keys[k].v[0];
    return k;
}

void sampleCutsceneTrack(struct CinematicTrackKey *keys, f32 *out, f32 t, f32 dur, u8 smooth) {
    u16 i;
    s32 frame;
    f32 d;
    u16 idx[4];
    f32 vals[4];
    f32 pw[4];
    f32 w[4];
    f32 times[4];

    frame = t * (gCurrentCutsceneFile->frameCount / dur);
    times[0] = (frame - 1) / (gCurrentCutsceneFile->frameCount / dur);
    times[1] = frame / (gCurrentCutsceneFile->frameCount / dur);
    times[2] = (frame + 1) / (gCurrentCutsceneFile->frameCount / dur);
    times[3] = (frame + 2) / (gCurrentCutsceneFile->frameCount / dur);
    if (times[0] < 0.0f || times[2] > 1.0f || times[3] > 1.0f || (gCutsceneLinearTracks != 0 && !smooth)) {
        sampleTrackKey(keys, t, out);
        return;
    }
    for (i = 0; i < 4; i++) {
        idx[i] = sampleTrackKey(keys, times[i], &vals[i]);
    }
    d = times[2] - times[1];
    if (d < 0.00005f) {
        d = 0.00005f;
    }
    pw[1] = (t - times[1]) / d;
    pw[2] = pw[1] * pw[1];
    pw[3] = pw[2] * pw[1];
    w[0] = pw[3] * -0.5f + pw[2] + pw[1] * -0.5f;
    w[1] = pw[3] * 1.5f + pw[2] * -2.5f + 1.0f;
    w[2] = pw[3] * -1.5f + 2.0f * pw[2] + pw[1] * 0.5f;
    w[3] = pw[3] * 0.5f + pw[2] * -0.5f;
    *out = w[0] * vals[0] + w[1] * vals[1] + w[2] * vals[2] + w[3] * vals[3];
}

struct CinematicBackdropView;

extern u8 gEndingCutsceneActive;
extern u16 gTerrainRenderNpcSlot;
extern f32 D_main_bss_80136FAC;
extern f32 gFogStartFraction;
void loadWeaponsHobObjects(void);
struct CinematicBackdropView *loadBackdropAsset(char *, s32, s32, u8);
void *getBackdropElement(struct CinematicBackdropView *backdrop);
void buildCutsceneGradientBuffers(void);

void setupCutsceneLevel(u32 level, u8 type UNUSED) {
    initMeshObjectTables();
    gFogStartFraction = 0.9f;
    D_main_bss_80136FAC = 5.0f;
    setFogEnabled(1);
    loadLevelAssets(rs64_cutscene_cells(cutsceneLevelMaxGridCells[level]));
    setTerrainViewDistanceRange(16.0f, 24.0f);
    setTerrainViewDistanceScale(1.4117647f);
    gTerrainRenderNpcSlot = spawnNpcOfType(terrainRenderNpcHandler, NULL, 4, 100);
    switch (level) {
        case 2:
            gFogStartFraction = 0.3f;
            break;
        case 3:
            if (gEndingCutsceneActive != 0) {
                gLevelClearColor.r = 0;
                gLevelClearColor.g = 0;
                gLevelClearColor.b = 0;
                gCutsceneBackdropBigCor = loadBackdropAsset("big_cor", 0x40, 0x20, 0);
                insertLookupEntry(gCutsceneBackdropList, getBackdropElement(gCutsceneBackdropBigCor), 0x14);
                buildCutsceneGradientBuffers();
            }
            break;
        case 6:
            load_hmt_and_hob("imp_stuff/atst", NULL, 1, 0);
            load_hmt_and_hob("imp_stuff/atat", NULL, 1, 0);
            break;
        case 15:
            load_hmt_and_hob("imp_stuff/wrld_dvfx", NULL, 0, 0);
            break;
        case 19:
            setTerrainViewDistanceScale(1.0f);
            gLevelClearColor.r = 0xFF;
            gLevelClearColor.g = 0xFF;
            gLevelClearColor.b = 0xFF;
            gCutsceneBackdropNin = loadBackdropAsset("nin", 0x40, 0x40, 0);
            gCutsceneBackdropF5 = loadBackdropAsset("f5", 0x40, 0x20, 0);
            gCutsceneBackdropFactor = loadBackdropAsset("factor", 0x80, 0x20, 1);
            insertLookupEntry(gCutsceneBackdropList, getBackdropElement(gCutsceneBackdropNin), 0x14);
            insertLookupEntry(gCutsceneBackdropList, getBackdropElement(gCutsceneBackdropF5), 0x16);
            insertLookupEntry(gCutsceneBackdropList, getBackdropElement(gCutsceneBackdropFactor), 0x14);
            gFogStartFraction = 0.975f;
            D_main_bss_80136FAC = 5.0f;
            break;
    }
    loadWeaponsHobObjects();
    allocAnimationPhasePool(0x10);
    resetCraftShadowTextureIds();
    allocAndInitParticlePool();
    initSpeechSubsystem(0, gGameSettings.speechVolume);
}

extern u16 gTerrainRenderNpcSlot;

void initCutsceneRenderMsg(void *sceneHead, Mat4x3 camera) {
    u8 i;

    *(void **)sceneHead = NULL;
    for (i = 0; i < 4; i++) {
        gCutsceneRenderLists[i] = 0;
    }
    gCutsceneRenderMsg.sceneHead = sceneHead;
    gCutsceneRenderMsg.renderLists[0] = &gCutsceneRenderLists[0];
    gCutsceneRenderMsg.renderLists[1] = &gCutsceneRenderLists[1];
    gCutsceneRenderMsg.renderLists[2] = &gCutsceneRenderLists[2];
    gCutsceneRenderMsg.renderLists[3] = &gCutsceneRenderLists[3];
    gCutsceneRenderMsg.clearRects = &gCutsceneClearRectList;
    gCutsceneRenderMsg.rootMesh = &gCutsceneRootMesh;
    gCutsceneClearRectList.count = 0;
    gCutsceneClearRectList.rects = gCutsceneClearRects;
    extractFrameFromMat34(gCutsceneRenderMsg.cameraFrame, camera);
    gCutsceneRootNode.child = 0;
    gCutsceneRootNode.parent = 0;
    gCutsceneRootNode.prev = NULL;
    gCutsceneRootNode.next = NULL;
    gCutsceneRootNode.unk14 = 0;
    gCutsceneRootNode.mesh = &gCutsceneRootMesh;
    buildTranslationMat34(gCutsceneRootNode.matrix, gCutsceneRenderMsg.cameraFrame[0][0],
                  gCutsceneRenderMsg.cameraFrame[0][1], gCutsceneRenderMsg.cameraFrame[0][2]);
    gCutsceneRootMesh.sourceMesh = 0;
    gCutsceneRootMesh.prev_meshdef1_pointer = NULL;
    gCutsceneRootMesh.next_meshdef1_pointer = NULL;
    gCutsceneRootMesh.flags = 0x49000000;
    gCutsceneRootMesh.unk10 = 0;
    gCutsceneRootMesh.vertex_counts[1] = 0;
    gCutsceneRootMesh.vertex_counts[0] = 0;
    gCutsceneRootMesh.facegroup_pointer = NULL;
    resetMeshFrameStamp(&gCutsceneRootMesh);
}

void renderCutsceneNpcs(struct CinematicListNode **list, u8 level UNUSED) {
    struct CinematicListNode *node;
    struct CinematicListNode *first;

    slotDispatcherIter(gNpcCategoryHeads[3], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gNpcCategoryHeads[4], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gNpcCategoryHeads[6], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gNpcCategoryHeads[8], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gNpcCategoryHeads[10], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gNpcCategoryHeads[7], 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    slotDispatcherIter(gTerrainRenderNpcSlot, 4, (UNIDENTIFIED_TYPE *)&gCutsceneRenderMsg);
    // Probably a list-insert macro in the original: the do/while (0) wrapper is needed to match.
    do {
        node = &gCutsceneRootNode;
        first = *list;
        node->next = first;
        if (first != NULL) {
            first->prev = node;
        }
        node->prev = NULL;
        *list = node;
    } while (0);
}

struct YwingMesh {
    u8 pad00[offsetof(struct MeshInstance, meshdef0)];
    void *nodeNext; /* 0x0C */
    void *nodePrev; /* 0x10 */
};

struct CinematicRenderCtx {
    void *drawList;       /* 0x00: the display list setupCameraMatrices draws */
    void *lights; /* 0x04 */
    void *overlayObjects; /* 0x08 */
    void *backdropObjects; /* 0x0C */
    u8 pad10[0x14];
    f32 nearZ;    /* 0x24 */
    f32 farZ;     /* 0x28 */
};


void drawCutsceneFrame(struct CinematicRenderCtx *view, u8 level) {
    void **p;
    void *savedList;
    f32 savedNear;
    f32 savedFar;

    if (gCutsceneBlankFrames != 0) {
        setClearColor(0, 0, 0);
        setClearRectList(NULL);
        setClearEnabled(1);
        view->drawList = NULL;
        view->overlayObjects = NULL;
        view->backdropObjects = NULL;
        linkHudNodeAndComputeScreenPos((struct subtitle_owner *)view);
        setupCameraMatrices((struct CameraSetup *)view);
        gCutsceneBlankFrames--;
        return;
    }
    if (level == 0x13) {
        setClearEnabled(1);
    } else if (level == 0xA) {
        setClearEnabled(0);
    } else if (gCutsceneClearRectList.count == 0) {
        setClearEnabled(0);
    } else {
        setClearRectList(&gCutsceneClearRectList);
        setClearEnabled(1);
    }
    savedList = view->drawList;
    view->drawList = gCutsceneRenderLists[0];
    view->overlayObjects = NULL;
    view->backdropObjects = rebuildActiveDisplayObjectList(gCutsceneBackdropList);
    setClearColor(gLevelClearColor.r, gLevelClearColor.g, gLevelClearColor.b);
    setupCameraMatrices((struct CameraSetup *)view);
    initRenderStateArrays();
    setClearEnabled(0);
    view->backdropObjects = NULL;
    p = gCutsceneRenderLists[1];
    view->drawList = p;
    if (gCutsceneSkipShadowListHead != 0) {
        view->drawList = *p;
    }
    setupCameraMatrices((struct CameraSetup *)view);
    initRenderStateArrays();
    view->drawList = savedList;
    view->overlayObjects = rebuildActiveDisplayObjectList(gCutsceneOverlayList);
    linkHudNodeAndComputeScreenPos((struct subtitle_owner *)view);
    setupCameraMatrices((struct CameraSetup *)view);
    if (gCutsceneYwingCockpit != NULL && gCutsceneYwingCockpitVisible != 0) {
        initRenderStateArrays();
        setupCameraMatrices((struct CameraSetup *)view);
        savedNear = view->nearZ;
        savedFar = view->farZ;
        view->nearZ = 0.1171875f;
        view->farZ = 27.34375f;
        setClearEnabled(1);
        setClearColorEnabled(0);
        setClearDepth(1);
        setClearRectList(NULL);
        view->drawList = NULL;
        // Probably macros in the original: both do/while (0) wrappers are needed to match.
        do {
            ((struct YwingMesh *)gCutsceneYwingCockpit)->nodeNext = NULL;
            ((struct YwingMesh *)gCutsceneYwingCockpit)->nodePrev = NULL;
        } while (0);
        view->drawList = &((struct YwingMesh *)gCutsceneYwingCockpit)->nodeNext;
        do {
            setupCameraMatrices((struct CameraSetup *)view);
            setClearColorEnabled(1);
            setClearEnabled(0);
        } while (0);
        view->nearZ = savedNear;
        view->farZ = savedFar;
    }
}

struct cuts_file_tracks {
    u8 pad0000[0x1318];
    u32 cameras[6][8];                    /* 0x1318 */
    u8 pad13D8[0x25AC - 0x13D8];
    struct CinematicTrackKey keys[1]; /* 0x25AC */
};

void sampleCutsceneTrack(struct CinematicTrackKey *, f32 *, f32, f32, u8);
void placeYwingCockpit(Vec3f, Vec4f);

struct CinematicVec3 *updateCutsceneCamera(u8 *ctx, struct cuts_file_constant *cutscene, u8 camera, Mat4x3 matrix, f32 t) {
    Vec3f axis;
    Vec4f quat;
    f32 angle;
    f32 ratio;
    struct cuts_file_tracks *file = (struct cuts_file_tracks *)cutscene;

    sampleCutsceneTrack(&file->keys[file->cameras[camera][7]], &((struct CinematicViewSetup *)ctx)->fov, t, 8.0f, 1);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][0]], &gCutsceneCameraPos.x, t, 8.0f, 0);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][1]], &gCutsceneCameraPos.y, t, 8.0f, 0);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][2]], &gCutsceneCameraPos.z, t, 8.0f, 0);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][6]], &angle, t, 2.5f, 1);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][3]], &axis[0], t, 2.5f, 1);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][4]], &axis[1], t, 2.5f, 1);
    sampleCutsceneTrack(&file->keys[file->cameras[camera][5]], &axis[2], t, 2.5f, 1);
    ratio = (f32)gCutsceneViewHeight / (f32)gCutsceneScreenHeight;
    gCutsceneCameraPos.x *= 0.25f;
    gCutsceneCameraPos.y *= 0.25f;
    gCutsceneCameraPos.z *= 0.25f;
    buildScaleMat34(matrix, ratio, ratio, 1.0f);
    quatFromAxisAngleSafe(quat, axis, angle);
    rotateMat34ByQuat(matrix, quat);
    translateMat34(matrix, gCutsceneCameraPos.x, gCutsceneCameraPos.y, gCutsceneCameraPos.z);
    gSceneViewSlots[0].camera = &gCutsceneCamera;
    *(struct CinematicVec3 *)&gCutsceneCamera.pos = gCutsceneCameraPos;
    mat3x3InverseInto(((struct CinematicViewSetup *)ctx)->mtx, matrix);
    placeYwingCockpit((f32 *)&gCutsceneCameraPos, quat);
    return &gCutsceneCameraPos;
}

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", strCutsceneNamePrefixL);

extern u8 strCutsceneNamePrefixL[];

#define SLOT_TRACK(e, k) (&((struct cuts_file_tracks *)cutscene)->keys[(e)->tracks[k]])
#define SLOT_RAW(e, k) (*(f32 *)&(e)->tracks[k])

struct CinematicVec3 *updateCutsceneEntryTransform(struct cuts_file_constant *cutscene, u8 index, Mat4x3 matrix, f32 time) {
    Vec3f axis;
    Vec3f off;
    Vec4f quat;
    f32 scale;
    f32 angle;
    f32 t;
    struct CutsceneObjectDef *e;

    e = &cutscene->entries[index];
    if ((u8)e->flags & 0x40) {
        sampleCutsceneTrack(SLOT_TRACK(e, 0), &gCutsceneEntryPos.x, time, 6.0f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 1), &gCutsceneEntryPos.y, time, 6.0f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 2), &gCutsceneEntryPos.z, time, 6.0f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 3), &scale, time, 6.0f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 8), &off[0], time, 3.5f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 9), &off[1], time, 3.5f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 10), &off[2], time, 3.5f, 0);
        sampleCutsceneTrack(SLOT_TRACK(e, 4), &axis[0], time, 3.5f, 1);
        sampleCutsceneTrack(SLOT_TRACK(e, 5), &axis[1], time, 3.5f, 1);
        sampleCutsceneTrack(SLOT_TRACK(e, 6), &axis[2], time, 3.5f, 1);
        sampleCutsceneTrack(SLOT_TRACK(e, 7), &angle, time, 3.5f, 1);
    } else {
        gCutsceneEntryPos.x = SLOT_RAW(e, 0);
        gCutsceneEntryPos.y = SLOT_RAW(e, 1);
        gCutsceneEntryPos.z = SLOT_RAW(e, 2);
        scale = SLOT_RAW(e, 3);
        off[0] = SLOT_RAW(e, 8);
        off[1] = SLOT_RAW(e, 9);
        off[2] = SLOT_RAW(e, 10);
        axis[0] = SLOT_RAW(e, 4);
        axis[1] = SLOT_RAW(e, 5);
        axis[2] = SLOT_RAW(e, 6);
        angle = SLOT_RAW(e, 7);
    }
    gCutsceneEntryPos.x *= 0.25f;
    gCutsceneEntryPos.y *= 0.25f;
    gCutsceneEntryPos.z *= 0.25f;
    off[0] *= 0.25f;
    off[1] *= 0.25f;
    off[2] *= 0.25f;
    if ((u8)e->flags & 0x80) {
        if (!(u8)bytesDiffer((u8 *)e->name, strCutsceneNamePrefixL, 2)) {
            scale = gCutsceneAssetPaths[gCutsceneEntries[index].assetIndex].scale;
        } else {
            t = gCutsceneAssetPaths[gCutsceneEntries[index].assetIndex].scale;
            scale *= 0.22222222f;
            if (t != 0.0f) {
                scale *= t;
            }
        }
    } else {
        scale = 1.0f;
    }
    gCutsceneEntries[index].scale = scale;
    buildTranslationMat34(matrix, -off[0], -off[1], -off[2]);
    switch (gCutsceneEntries[index].assetIndex) {
        case 0x1A:
            rotateMat34Y(matrix, 180.0f);
            break;
        case 0x1B:
            rotateMat34Y(matrix, 180.0f);
            break;
    }
    quatFromAxisAngleSafe(quat, axis, angle);
    rotateMat34ByQuat(matrix, quat);
    applyScaleToMat3x4(matrix, scale, scale, scale);
    if (gCutsceneEntries[index].assetIndex == 0x1B) {
        applyScaleToMat3x4(matrix, gEndingMedalScale, gEndingMedalScale, gEndingMedalScale);
    }
    translateMat34(matrix, off[0] + gCutsceneEntryPos.x, off[1] + gCutsceneEntryPos.y,
                  off[2] + gCutsceneEntryPos.z);
    return &gCutsceneEntryPos;
}

struct CutsceneMeshLeaf {
    u8 pad00[offsetof(struct meshdef1, flags)];
    u32 flags; /* 0x0C */
};

struct CutsceneMeshMid {
    u8 pad00[offsetof(struct meshdef0_inner, meshdef1_pointer)];
    struct CutsceneMeshLeaf *leaf; /* 0x10 */
};

struct CutsceneMeshTop {
    u8 pad00[offsetof(struct object_entry, meshdef0)];
    struct CutsceneMeshMid *mid; /* 0x10 */
};

struct CutsceneMeshInst {
    struct CutsceneMeshTop *top; /* 0x00 */
    u8 pad04[offsetof(struct MeshInstance, meshdef1) + offsetof(struct meshdef1, flags) - sizeof(void *)];
    u32 meshFlags; /* 0x64 */
};

struct CutsceneHobView {
    u8 pad00[offsetof(struct MeshInstance, lodDistances)];
    void *lodDistances;
    u8 pad08[offsetof(struct MeshInstance, meshdef0) + offsetof(struct meshdef0_inner, firstChild) -
             offsetof(struct MeshInstance, lodDistances) - sizeof(void *)];
    struct UnkAnimHandleNode *firstChild;
};

struct CutsceneShadowView {
    u8 pad00[0x10];
    f32 lightShift; /* 0x10 */
    f32 fadeHeight; /* 0x14 */
};


#define ENTRY_U32(i, off) (gCutsceneEntries[i].animSlot)

static inline s32 bytesDifferInline(u8 *a, u8 *b, u32 n) {
    u16 i;

    for (i = 0; i < n; ++i) {
        if (a[i] != b[i]) return 1;
    }
    return 0;
}

void spawnCutsceneObjectsFromList(struct cuts_file_constant *cutscene, u8 levelId, u8 pass) {
    char name[0x40];
    char lower[0x40];
    char loaded[60][0x20];
    s16 i;
    s16 j;
    s16 k;
    u8 assetIdx;
    u8 found;
    u8 n;
    u8 nLoaded;
    char *path;
    struct CutsceneShadowView *ctx;
    struct CutsceneMeshInst *inst;

    nLoaded = 0;
    for (i = 0; i < 32; i++) {
        gCutsceneAssetAnims[i] = NULL;
    }
    for (i = 0; i < cutscene->entryCount; i++) {
        if (!((u8)cutscene->entries[i].flags & 0x80)) {
            continue;
        }
        rs_strcpy((char *)name, (char *)cutscene->entries[i].name);
        name[gCutsceneEntries[i].nameEnd + 1] = 0;
        for (j = strlen(name) - 1; j >= 0; j--) {
            if (name[j] == '/') {
                j++;
                break;
            }
        }
        if (j < 0) {
            j = 0;
        }
        if (!(u8)bytesDifferInline((u8 *)&name[j], strCutsceneNamePrefixL, 2)) {
            j += 2;
        }
        rs_strcpy((char *)lower, (char *)name);
        for (k = j; (u32)k < strlen(&lower[j]); k += 2) {
            if (lower[k] >= 'A' && lower[k] <= 'Z') {
                lower[k] |= 0x20;
            }
        }
        for (assetIdx = 0; rs_strcmp((char *)gCutsceneAssetPaths[assetIdx].name, "***") != 0; assetIdx++) {
            if (rs_strcmp((char *)&lower[j], (char *)gCutsceneAssetPaths[assetIdx].name) == 0) {
                break;
            }
        }
        if ((u8)bytesDifferInline((u8 *)name, strCutsceneNamePrefixL, 2)) {
            found = 0;
            path = strlen(gCutsceneAssetPaths[assetIdx].path) != 0 ? gCutsceneAssetPaths[assetIdx].path : name;
            if (levelId == 0x13 && (gGameSettings.cheatCodeFlags[0] & 2) && rs_strcmp((char *)path, "pl_crafts/vwing") == 0) {
                path = "pl_crafts/rmobil";
            }
            for (n = 0; n < nLoaded; n++) {
                if (rs_strcmp((char *)loaded[n], (char *)path) == 0) {
                    found = 1;
                    break;
                }
            }
            if (!found && !pass) {
                load_hmt_and_hob(path, NULL, (gCutsceneAssetPaths[assetIdx].flags >> 6) & 1,
                                 ((gCutsceneAssetPaths[assetIdx].flags & 0x20) != 0) << 16);
                rs_strcpy((char *)loaded[nLoaded], (char *)path);
                nLoaded++;
            }
        }
        if (!pass) {
            continue;
        }
        gCutsceneEntries[i].assetIndex = assetIdx;
        gCutsceneEntries[i].assetFlags = gCutsceneAssetPaths[assetIdx].flags;
        if (gCutsceneEntries[i].assetFlags & 0x10) {
            inst = (struct CutsceneMeshInst *)instantiateNamedMeshInstance(&lower[j]);
            gCutsceneEntries[i].meshInstance = inst;
            gCutsceneEntries[i].hob = inst;
            inst->top->mid->leaf->flags &= ~8;
            ((struct CutsceneMeshInst *)gCutsceneEntries[i].meshInstance)->meshFlags &= ~8;
        } else {
            gCutsceneEntries[i].hob = instantiateHobObjectByName(&lower[j]);
            gCutsceneEntries[i].meshInstance = NULL;
            if (gCutsceneEntries[i].assetFlags & 0x20) {
                if (!(gCutsceneEntries[i].assetFlags & 0x40)) {
                    setMeshInstanceFlags(gCutsceneEntries[i].hob, NULL, 0x10000, 0);
                }
            }
            createMeshGlows(&gCutsceneEntries[i].glow, gCutsceneEntries[i].hob);
        }
        ((struct CutsceneHobView *)gCutsceneEntries[i].hob)->lodDistances = gCutsceneAssetPaths[assetIdx].lodDistances;
        gCutsceneEntries[i].craftModel = NULL;
        if (gCutsceneEntries[i].assetFlags & 1) {
            gCutsceneEntries[i].craftModel = allocAndSetupModelInstance(gCutsceneEntries[i].hob);
        }
        if (gCutsceneEntries[i].assetFlags & 4) {
            ctx = (struct CutsceneShadowView *)allocateCraftShadow(cutsceneAssetShadowParams[assetIdx].halfWidth, cutsceneAssetShadowParams[assetIdx].halfLength,
                                                 cutsceneAssetShadowParams[assetIdx].shadowType);
            gCutsceneEntries[i].shadow = ctx;
            ctx->fadeHeight = 7.0f;
            ((struct CutsceneShadowView *)gCutsceneEntries[i].shadow)->lightShift = 0.2f;
        }
        ENTRY_U32(i, 0x58) = 0xFFFF;
        if (gCutsceneAssetPaths[assetIdx].anim[0] != 0) {
            if (gCutsceneAssetAnims[assetIdx] == NULL) {
                {
                    extern s32 gDataManifestSlot;
                    gCutsceneAssetAnims[assetIdx] = rs64_anim_replace(
                        load_asset_with_malloc_flags(gCutsceneAssetPaths[assetIdx].anim, 0x10),
                        get_asset_size_extra(gDataManifestSlot, gCutsceneAssetPaths[assetIdx].anim), 0x10);
                }
            }
            ENTRY_U32(i, 0x58) = flattenAnimTreeAndAllocateSlot(((struct CutsceneHobView *)gCutsceneEntries[i].hob)->firstChild,
                                                                gCutsceneAssetAnims[assetIdx]);
            gCutsceneEntries[i].animChannel = markModelAnimChannelEntryActive(ENTRY_U32(i, 0x58), 0);
            setModelAnimSlotCycleDuration(ENTRY_U32(i, 0x58), 1.0f);
        }
        if ((gCutsceneEntries[i].assetFlags & 8) && !(gGameSettings.unlockAndSettingsFlags[1] & 1)) {
            setMeshInstanceFlags(gCutsceneEntries[i].hob, NULL, 0x20000000, 0);
            releaseMeshInstanceTree((struct UnkSceneObjectMeshOwner **)gCutsceneEntries[i].hob);
        }
        if (gCutsceneEntries[i].assetIndex == 0xE) {
            spawnWorldDevastatorVortices(NULL, gCutsceneEntries[i].hob);
        }
    }
}

struct CutsceneSceneNode {
    struct CutsceneSceneNode *next;   /* 0x00 */
    struct CutsceneSceneNode *prev;   /* 0x04 */
    struct CutsceneSceneNode *parent; /* 0x08 */
    struct CutsceneSceneNode *child;  /* 0x0C */
};


#define ENTRY_NODE(i) ((struct CutsceneSceneNode *)&gCutsceneEntries[i].nodeNext)
#define HOB_NODE(i) ((struct CutsceneSceneNode *)&((struct MeshInstance *)gCutsceneEntries[i].hob)->meshdef0[0])
#define ENTRY_FLAGS(f, i) ((u8)(f)->entries[i].flags)

#define LIST_PUSH(head, n)                                \
    do {                                                  \
        if (((n)->next = *(head)) != NULL) {              \
            (n)->next->prev = (n);                        \
        }                                                 \
        (n)->prev = NULL;                                 \
        *(head) = (n);                                    \
    } while (0)

static inline void cutsceneNodeAddChild(struct CutsceneSceneNode *n, struct CutsceneSceneNode *par) {
    struct CutsceneSceneNode *p;

    n->parent = par;
    p = par->child;
    if (p == NULL) {
        par->child = n;
        n->prev = NULL;
        n->next = NULL;
    } else {
        while (p->next != NULL) {
            p = p->next;
        }
        p->next = n;
        n->prev = p;
    }
}

static inline void cutsceneNodeUnlink(struct CutsceneSceneNode **head, struct CutsceneSceneNode *n) {
    struct CutsceneSceneNode *p;

    p = *head;
    if (p == n) {
        *head = n->next;
        return;
    }
    for (; p != NULL; p = p->next) {
        if (p == n) {
            if (p->prev != NULL) {
                p->prev->next = p->next;
            }
            if (p->next != NULL) {
                p->next->prev = p->prev;
            }
            return;
        }
    }
    if (n->parent->child == n) {
        n->parent->child = n->next;
        return;
    }
    for (p = n->parent->child; p != NULL; p = p->next) {
        if (p == n) {
            if (p->prev != NULL) {
                p->prev->next = p->next;
            }
            if (p->next != NULL) {
                p->next->prev = p->prev;
            }
            return;
        }
    }
}

struct CutsceneSlotDefView {
    char name[28];
    u32 pad1C : 24;
    u32 isHob : 1;
    u32 bit6 : 1;
    u32 parent : 6;
    u32 tracks[11];
}; // size = 0x4C

#define CUTSCENE_VIEW_MTX(head) (((struct CinematicViewSetup *)(head))->mtx)
#define CUTSCENE_ENTRY_RADIUS(i) (((struct MeshInstance *)gCutsceneEntries[i].hob)->object_entry->afloat_list[2])

void buildCutsceneSceneGraph(struct CutsceneSceneNode **head, struct cuts_file_constant *cutscene, f32 t, f32 dt) {
    Mat4x3 frame;
    struct GlowNode *dat;
    f32 dist;
    f32 scale;
    struct CutsceneSceneNode *node;
    u8 *hob;
    u32 bits;
    u32 i;

    for (i = 0; i < cutscene->entryCount; i++) {
        bits = ENTRY_FLAGS(cutscene, i) & 0x80;
        if (bits == 0x80) {
            updateCutsceneEntryTransform(cutscene, i, ((struct MeshInstance *)gCutsceneEntries[i].hob)->meshdef0[0].mtx, t);
        } else {
            updateCutsceneEntryTransform(cutscene, i, gCutsceneEntries[i].matrix, t);
        }
    }
    initCutsceneScene(cutscene);
    for (i = 0; i < cutscene->entryCount; i++) {
        if ((hob = gCutsceneEntries[i].hob) != NULL) {
            ((struct CutsceneSceneNode *)((struct MeshInstance *)hob)->meshdef0)->prev = NULL;
            ((struct CutsceneSceneNode *)((struct MeshInstance *)hob)->meshdef0)->next = NULL;
            ((struct CutsceneSceneNode *)((struct MeshInstance *)hob)->meshdef0)->parent = NULL;
        } else {
            gCutsceneEntries[i].nodeChild = 0;
            gCutsceneEntries[i].nodePrev = 0;
            gCutsceneEntries[i].nodeNext = 0;
            gCutsceneEntries[i].nodeParent = 0;
        }
    }
    for (i = 0; i < cutscene->entryCount; i++) {
        if (ENTRY_FLAGS(cutscene, i) & 0x80) {
            if ((ENTRY_FLAGS(cutscene, i) & 0x3F) == 0x3F) {
                LIST_PUSH(head, HOB_NODE(i));
            } else {
                node = HOB_NODE(i);
                cutsceneNodeAddChild(node, ENTRY_NODE(ENTRY_FLAGS(cutscene, i) & 0x3F));
            }
            if (gCutsceneEntries[i].disabled == 0 && (gCutsceneEntries[i].assetFlags & 4)) {
                extractFrameFromMat34(frame, gCutsceneEntries[i].worldMatrix);
                frame[0][0] += cutsceneAssetShadowParams[gCutsceneEntries[i].assetIndex].x;
                frame[0][2] += cutsceneAssetShadowParams[gCutsceneEntries[i].assetIndex].z;
                updateCraftShadow((struct CraftNode **)&gCutsceneRenderLists[1], head, (struct BankingBasis *)frame, gCutsceneEntries[i].shadow);
            }
        } else {
            if ((ENTRY_FLAGS(cutscene, i) & 0x3F) == 0x3F) {
                LIST_PUSH(head, ENTRY_NODE(i));
            } else {
                cutsceneNodeAddChild(ENTRY_NODE(i), ENTRY_NODE(ENTRY_FLAGS(cutscene, i) & 0x3F));
            }
        }
    }
    for (i = 0; i < cutscene->entryCount; i++) {
        if (!(ENTRY_FLAGS(cutscene, i) & 0x80)) {
            continue;
        }
        scale = CUTSCENE_ENTRY_RADIUS(i) * gCutsceneEntries[i].scale;
        if (!isSphereInViewFrustum(head, CUTSCENE_VIEW_MTX(head), gCutsceneEntries[i].pos, scale,
                                              &dist) ||
            gCutsceneEntries[i].disabled != 0) {
            cutsceneNodeUnlink(head, HOB_NODE(i));
        } else {
            if (ENTRY_U32(i, 0x58) != 0xFFFF) {
                seekAllModelAnimChannelsInSlotToTime(ENTRY_U32(i, 0x58), floatModulo(t * gCutsceneEntries[i].animSpeed, 1.0f));
                applyModelAnimSlotToNodes(ENTRY_U32(i, 0x58));
            }
            if (gCutsceneEntries[i].assetFlags & 1) {
                updateCraftEnvMapAndEngineFlicker(gCutsceneEntries[i].craftModel, (f32 *)gCutsceneCameraPosPtr, 6.0f);
            }
            if (gCutsceneEntries[i].meshInstance == NULL && (dat = &gCutsceneEntries[i].glow)->glowType != 0xFF) {
                advanceMeshGlowBlink(dat, gCutsceneEntries[i].hob, dt);
                queueMeshGlowsForDraw(&gCutsceneEntries[i].glow, gCutsceneEntries[i].hob,
                                            (struct UnkDatCamera *)&gCutsceneRenderMsg);
            }
        }
    }
}

// The default "up" vector and particle colour every effect spawn starts from (the colour is shared by
// spawnCutsceneEffectsAndCues, spawnCutsceneDebrisField and tickCutsceneEffectSlots).
static const struct CinematicVec3 cutsceneEffectUp = { 0.0f, 1.0f, 0.0f };
static const struct rgba cutsceneEffectColor = { 0xFF, 0xFF, 0xFF, 0x80 };

struct KeywordHolder;
s32 matchKeywordWithPriority(struct KeywordHolder **hob, u8 *keyword, s32 priority);
void spawnTerrainPointLight(f32 *);
void spawnCutsceneDebrisField(struct CutsceneEvent *);
void spawnCutsceneParticleEmitter(u8, u8, f32 *, f32 *);
void scheduleCutsceneWingMove(u16 entry, f32 angle, f32 startTime, f32 endTime);
void destroyCutsceneEntryEmitter(u8);

#define CUE_ENTRY(e) (&gCutsceneEntries[(e)->param0])

u8 spawnCutsceneEffectsAndCues(struct cuts_file_constant *file, u32 time, u8 cue, f32 t, u8 silent) {
    struct CinematicVec3 up;
    struct rgba col;
    Vec3f rot;
    Vec3f dir;
    struct CutsceneEvent *e;
    f32 f;
    f32 a;
    f32 b;
    u32 i;
    s32 k;
    s32 h;
    s32 r;
    u16 id;
    u16 mapped;
    u8 ret;

    up = cutsceneEffectUp;
    col = cutsceneEffectColor;
    ret = cue;
    while (gCutsceneNextEvent < 200) {
        if (time < file->events[gCutsceneNextEvent].frame) {
            break;
        }
        e = &file->events[gCutsceneNextEvent];
        switch (e->sub_type) {
            case 0:
                if (silent == 0) {
                    playSpeechClip(e->param0, e->param1 ? (u8)e->param1 : 0x7F, 0.0f, 3);
                }
                break;
            case 4:
                ret = (u8)e->param0;
                gCutsceneBlankFrames = 3;
                break;
            case 3:
                if (silent == 0) {
                    e->param3 &= 3;
                    gCutsceneSfxHandles[e->param3] =
                        sndFXStart(cutsceneSfxIds[e->param0], e->param1 ? (u8)e->param1 : 0x7F,
                                                    e->param2 ? (u8)e->param2 : 0x40);
                }
                break;
            case 5:
                if (e->param1 != 0) {
                    f = (f32)e->param1 / 500.0f;
                } else {
                    f = 1.0f;
                }
                switch (e->param2) {
                    case 0:
                        spawnExplosionSprite(CUE_ENTRY(e)->pos, f);
                        spawnTerrainPointLight(CUE_ENTRY(e)->pos);
                        break;
                    case 1:
                        spawnRandomParticleWithParent(CUE_ENTRY(e)->pos, 0xFFFF, f, 0);
                        break;
                    case 2:
                        spawnOrientedNpc(0, CUE_ENTRY(e)->pos, &up, &col,
                                         0.5f, f, 1.5f, 0.7f);
                        f *= 0.9f;
                        spawnOrientedNpc(0, CUE_ENTRY(e)->pos, &up, &col,
                                         0.5f, f, 1.5f, 1.4f);
                        f *= 0.9f;
                        spawnOrientedNpc(0, CUE_ENTRY(e)->pos, &up, &col,
                                         0.5f, f, 1.5f, 2.1f);
                        break;
                    case 3:
                        for (i = 0, k = 0; i < 8; i++) {
                            randomDirectionInCone(rot, dir, 1.0f, 15, 75, k);
                            k += 45;
                            scaleVec3ByRandomRange(dir, 0.3f, 0.8f);
                            // needed to match: (s16) rand(), as the other callers in this file (rand is u16 in
                            // main/random_numbers.h); the u16 form makes the loop one insn shorter and loop.c then hoists 75
                            a = ((f32)((s16)rand() & 0x7F) - 64.0f) / 12.8f + 14.0f;
                            b = ((f32)((s16)rand() & 0x7F) - 64.0f) * 0.00390625f + 0.7f;
                            spawnDebris1Npc(CUE_ENTRY(e)->pos, dir, a, b, 0.8f);
                        }
                        break;
                    case 4:
                        spawnWaterSprayDebrisAndBurst(CUE_ENTRY(e)->pos, f / 10.0f, f, f / 10.0f, f, 1.0f);
                        break;
                }
                break;
            case 7:
                CUE_ENTRY(e)->disabled = 1;
                if (e->param0 < file->entryCount) {
                    destroyCutsceneEntryEmitter((u8)e->param0);
                }
                break;
            case 6:
                CUE_ENTRY(e)->disabled = 0;
                break;
            case 1:
                e->param2 &= 3;
                h = gCutsceneSongHandles[e->param2];
                if (h == -1) {
                    id = gCutsceneIdMappingTable[e->param0].songId;
                    mapped = lookupCutsceneIdMapping(id);
                    r = sndSeqPlay(mapped, id, (struct SNG_file_header *)findLoadedSongFile(id), NULL);
                    if (r != h) {
                        gCutsceneSongHandles[e->param2] = r;
                        sndSeqVolume(e->param1 ? (u8)e->param1 : 0x7F, gCutsceneSongFadeTime,
                                           gCutsceneSongHandles[e->param2], 0);
                        gCutsceneSongVolume = e->param1 ? (u8)e->param1 : 0x7F;
                    }
                }
                break;
            case 2:
                e->param0 &= 3;
                {
                    s32 v = gCutsceneSongHandles[e->param0];

                    if (v != -1) {
                        sndSeqVolume(0, gCutsceneSongFadeTime, v, 1);
                        gCutsceneSongHandles[e->param0] = -1;
                    }
                }
                break;
            case 8:
                if (e->param1 < 15) {
                    char *keywords[4] = { "a", "b", "a_b", "c_d" };
                    Vec3f scale = { 1.0f, 1.0f, 1.0f };
                    Mat4x3 m;

                    if (CUE_ENTRY(e)->hob != NULL) {
                        if (e->param2 != 0) {
                            f = (f32)e->param2 / 10.0f;
                        } else {
                            f = 2.5f;
                        }
                        if (e->param1 == 13) {
                            extractFrameFromMat34(m, CUE_ENTRY(e)->worldMatrix);
                            m[3][0] = 0.0f;
                            m[3][1] = 0.0f;
                            m[3][2] = 0.0f;
                            m[0][0] += m[3][0];
                            m[0][1] += 0.1f;
                            m[0][2] += m[3][2];
                            dispatchCueByCategory(e->param1, 0xFFFF, m[0], scale, 1, f, 1.0f);
                        } else {
                            if (gCurrentLevel == 0x13) {
                                scale[0] += scale[0];
                                scale[1] += scale[1];
                                scale[2] += scale[2];
                            }
                            for (i = 0; i < 8; i++) {
                                // the caller masks the result to a byte (andi 0xFF): the original saw a u8 return type
                                if ((u8)matchKeywordWithPriority((struct KeywordHolder **)CUE_ENTRY(e)->hob,
                                                                 (u8 *)keywords[i >> 1], i & 1) != 0) {
                                    if (computeAttachPointTransform(CUE_ENTRY(e)->hob, (char *)keywords[i >> 1], i & 1,
                                                               m[0], NULL, 0) != 0) {
                                        m[3][0] = 0.0f;
                                        m[3][1] = 0.0f;
                                        m[3][2] = 0.0f;
                                        if (CUE_ENTRY(e)->assetIndex == 11) {
                                            m[1][1] = 0.5f;
                                            normalize_vector(m[1]);
                                        }
                                        dispatchCueByCategory(e->param1, 0xFFFF, m[0], scale, 1, f, 1.0f);
                                    }
                                }
                            }
                        }
                        if (e->param3 != 0) {
                            sndFXStart((u16)e->param3, 0x7F, 0x40);
                        }
                    }
                }
                break;
            case 9:
                gCutsceneSongFadeTime = e->param0;
                break;
            case 10:
                gCutsceneEndRequested = 1;
                break;
            case 11:
                if (e->param2 != 0) {
                    scheduleCutsceneWingMove((u16)e->param0, (f32)e->param1, t,
                                               (f32)(time + e->param2) / (file->framesPerSecond * file->duration));
                }
                break;
            case 12:
                {
                    s32 v = gCutsceneSfxHandles[e->param0];

                    if (v != -1) {
                        sndFXKeyOff(v);
                        gCutsceneSfxHandles[e->param0] = -1;
                    }
                }
                break;
            case 13:
                CUE_ENTRY(e)->animSpeed = (f32)e->param1 / 10.0f;
                break;
            case 14:
                sndVolume((u8)e->param0, (u16)e->param1, 0xFD);
                break;
            case 15:
                spawnCutsceneDebrisField(e);
                break;
            case 16:
                spawnCutsceneParticleEmitter((u8)e->param0, (u8)e->param1, NULL, NULL);
                break;
            case 17:
                setTerrainViewDistanceRange((f32)e->param0, (f32)e->param1);
                break;
            case 19:
                gCutsceneLinearTracks = (u16)e->param0;
                break;
            case 20:
                destroyAllNpcsInSlotChain(3);
                break;
            case 21:
                gCutsceneUseDestroyedModels = (u16)e->param0;
                break;
            case 22:
                gCutsceneYwingCockpitVisible = e->param0 != 0;
                break;
        }
        if (++gCutsceneNextEvent == file->eventCount) {
            break;
        }
    }
    return ret;
}

struct cuts_0058_flags {
    u32 sub_type; /* 0x00 */
    u32 frame;    /* 0x04 */
    union {
        u32 w;
        struct {
            u16 lo;
            u16 hi;
        } h;
    } param0;     /* 0x08 */
    u32 param1;   /* 0x0C */
    u32 param2;   /* 0x10 */
    u32 param3;   /* 0x14 */
}; // size = 0x18

struct cuts_file_flags {
    u8 pad0000[0x4E];
    u16 eventCount;            /* 0x4E */
    u8 pad0050[0x8];
    struct cuts_0058_flags events[200]; /* 0x58 */
};

extern OSId gMainLoopWorkerId;

void initCutsceneAudioChannels(struct cuts_file_constant *cutscene) {
    struct cuts_0058_flags *e;
    u32 id;
    u32 r;
    u16 m;
    u16 k;
    u16 ret;
    u16 key;
    u32 i;
    u32 j;

    gCutsceneLoadedSongCount = 0;
    gCutsceneSndSectionCount = 0;
    for (i = 0; i < ((struct cuts_file_flags *)cutscene)->eventCount; i++) {
        if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 1) {
            ((struct cuts_file_flags *)cutscene)->events[i].param0.w = ((struct cuts_file_flags *)cutscene)->events[i].param0.h.lo;
        }
    }
    for (i = 0; i < ((struct cuts_file_flags *)cutscene)->eventCount; i++) {
        e = &((struct cuts_file_flags *)cutscene)->events[i];
        if (e->sub_type != 1) {
            continue;
        }
        if (!(e->param0.w & 0x10000)) {
            id = gCutsceneIdMappingTable[e->param0.w & 0xFFFF].songId;
            r = 0xFFFF;
            for (m = 0; m < 0x5E; m++) {
                if (gCutsceneIdMappingTable[m].songId == id) {
                    r = gCutsceneIdMappingTable[m].groupId;
                    break;
                }
            }
            id = (u16)r;
            pushSndGroup(id);
            gCutsceneSndSectionCount++;
            for (j = i + 1; j < ((struct cuts_file_flags *)cutscene)->eventCount; j++) {
                if (((struct cuts_file_flags *)cutscene)->events[j].sub_type == 1) {
                    ret = 0xFFFF;
                    key = gCutsceneIdMappingTable[((struct cuts_file_flags *)cutscene)->events[j].param0.h.lo].songId;
                    for (k = 0; k < 0x5E; k++) {
                        if (gCutsceneIdMappingTable[k].songId == key) {
                            ret = gCutsceneIdMappingTable[k].groupId;
                            break;
                        }
                    }
                    // Permuter: reusing r for the comparison result fixes the a0/a1 choice in the first lookup.
                    r = ret == id;
                    if (r) {
                        ((struct cuts_file_flags *)cutscene)->events[j].param0.w |= 0x10000;
                    }
                }
            }
        }
        if (!(e->param0.w & 0x20000)) {
            id = gCutsceneIdMappingTable[e->param0.w & 0xFFFF].songId;
            loadSongFileById(gMainLoopWorkerId, id);
            gCutsceneLoadedSongIds[gCutsceneLoadedSongCount++] = id;
            for (j = i + 1; j < ((struct cuts_file_flags *)cutscene)->eventCount; j++) {
                if (((struct cuts_file_flags *)cutscene)->events[j].sub_type == 1) {
                    if ((((struct cuts_file_flags *)cutscene)->events[j].param0.w & 0xFFFF) == e->param0.h.lo) {
                        ((struct cuts_file_flags *)cutscene)->events[j].param0.w |= 0x20000;
                    }
                }
            }
        }
    }
    sndVolume(0x7B, 0xFA, 0xFE);
    sndVolume(0x7F, 0xFA, 0xFD);
    for (i = 0; i < ((struct cuts_file_flags *)cutscene)->eventCount; i++) {
        if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 1) {
            ((struct cuts_file_flags *)cutscene)->events[i].param0.w = ((struct cuts_file_flags *)cutscene)->events[i].param0.h.lo;
        }
    }
}

typedef struct {
    Mat4x3 m;
} Mat4x3Box;

struct CutsceneHobNode {
    void *pad00[2];
    struct CutsceneHobNode *next;
    void *pad0C[2];
    f32 pad14[2];
    Mat4x3 mtx;
};

void initCutsceneScene(struct cuts_file_constant *cutscene) {
    f32 (*chain[8])[3];
    Mat4x3Box tmp;
    struct CutsceneHobNode *node;
    s16 n;
    s16 k;
    s16 i;
    f32 (**p)[3];

    for (i = 0; i < cutscene->entryCount; i++) {
        if (!((u8)cutscene->entries[i].flags & 0x80)) {
            gCutsceneEntries[i].pos[0] = 0.0f;
            gCutsceneEntries[i].pos[1] = 0.0f;
            gCutsceneEntries[i].pos[2] = 0.0f;
            setMat34Identity(gCutsceneEntries[i].worldMatrix);
        } else {
            node = (struct CutsceneHobNode *)((struct MeshInstance *)gCutsceneEntries[i].hob)->meshdef0;
            n = 0;
            chain[0] = node->mtx;
            p = chain;
            while (node->next != NULL) {
                node = node->next;
                n++;
                /* integer arithmetic through p keeps loop.c from hoisting &chain[0] */
                p[n] = node->mtx;
            }
            setMat34Identity(gCutsceneEntries[i].worldMatrix);
            for (k = n; k >= 0; k--) {
                tmp = *(Mat4x3Box *)gCutsceneEntries[i].worldMatrix;
                mat3x4Multiply(tmp.m, chain[k], gCutsceneEntries[i].worldMatrix);
            }
            gCutsceneEntries[i].pos[0] = gCutsceneEntries[i].worldMatrix[3][0];
            gCutsceneEntries[i].pos[1] = gCutsceneEntries[i].worldMatrix[3][1];
            gCutsceneEntries[i].pos[2] = gCutsceneEntries[i].worldMatrix[3][2];
        }
    }
}


extern s32 gDataManifestSlot;
s32 loadDataBlockManifest(char *);
void addOverlayGapToHeap(u8);
void allocAllInitialNpcSlots(void);
void loadGameOrFrontTxtFile(char *);
void initVoiceSubtitleSystem(void);
void setSubtitleOverlayScreenPos(s16, s16);

void initCutsceneVideo(struct CinematicViewSetup *view, u8 level, u8 type) {
    struct CinematicVideoMode *mode;
    u32 border;
    u32 height;
    u8 *table;

    zmemcpy(&gCutsceneSavedBootConfig, &gBootConfig, sizeof(gBootConfig));
    gCutsceneViewWidth = 0x280;
    gCutsceneViewHeight = 0xAA;
    gCutsceneLetterboxHeight = 0x23;
    if (level == 0x13) {
        gCutsceneViewHeight = 0xE0;
        gCutsceneLetterboxHeight = 8;
    }
    if (gGameSettings.unlockAndSettingsFlags[1] & 1) {
        gCutsceneViewHeight = 0x154;
        gCutsceneLetterboxHeight *= 2;
    }
    gBootConfig.videoMode.depth = 0x10;
    gBootConfig.soundConfig.voices = 0x10;
    gBootConfig.soundConfig.maxMusicVoices = 0xE;
    gBootConfig.soundConfig.maxSfxVoices = 7;
    gBootConfig.soundConfig.mixFrq = 0x5622;
    gBootConfig.videoMode.width = 0x280;
    gBootConfig.videoMode.minRetraces = 2;
    border = gCutsceneLetterboxHeight;
    height = gCutsceneViewHeight;
    gBootConfig.memoryConfig.viTop = border;
    gBootConfig.memoryConfig.viBottom = border;
    gBootConfig.videoMode.height = height;
    table = (u8 *)cutsceneViSettings;
    gCutsceneScreenHeight = height + border * 2;
    // needed to match: table base in its own variable, offset summed as level * 8 + type * 160
    mode = (struct CinematicVideoMode *)(table + (level * 8 + type * 160));
    gBootConfig.memoryConfig.flags = (gCutsceneScreenHeight > 240) << 6;
    gBootConfig.memoryConfig.outBufSize = mode->outBufKb << 10;
    gBootConfig.memoryConfig.textureArenaSize = mode->textureArenaKb << 10;
    gBootConfig.memoryConfig.dlPoolSize = mode->dlPoolKb << 10;
    gBootConfig.memoryConfig.lutSize = mode->lutSize;
    if (gGameSettings.expansionPakPresent != 0) {
        gBootConfig.memoryConfig.outBufSize += 0x20000;
        gBootConfig.memoryConfig.textureArenaSize += 0x80000;
        do {
            gBootConfig.memoryConfig.lutSize = 0x800;
            gBootConfig.memoryConfig.materialCount = 0x800;
            gBootConfig.memoryConfig.dlPoolSize += 0x20000;
            gBootConfig.soundConfig.initFlags |= 0x40000;
        } while (0);
    }
    applyVideoConfig(&gBootConfig.videoMode, &gBootConfig.memoryConfig, &gBootConfig.soundConfig);
    gDataManifestSlot = loadDataBlockManifest("data");
    addOverlayGapToHeap(2);
    initNpcSlotList();
    allocNpcContextArrays();
    allocAllInitialNpcSlots();
    loadSndFiles();
    loadGameOrFrontTxtFile("game_TXT");
    initVoiceSubtitleSystem();
    setSubtitleOverlayScreenPos(0, -4);
    view->lights = 0;
    view->lateSubtitles = 0;
    view->earlySubtitles = 0;
    view->width = gCutsceneViewWidth;
    view->height = gCutsceneViewHeight;
    view->centerX = gCutsceneViewWidth >> 1;
    view->centerY = gCutsceneViewHeight >> 1;
    view->fov = 65.0f;
    view->nearZ = 0.1171875f;
    view->farZ = 93.75f;
    selectRenderPresetByIndex(1);
    gCutsceneOverlayList = allocateSlotTable(4);
    gCutsceneBackdropList = allocateSlotTable(4);
}


void startCutsceneEntrySounds(struct cuts_file_constant *cutscene, Mat4x3 camera) {
    struct CinematicVec3 pos;
    Vec3f up;
    Vec3f fwd;
    u8 zeroVel[12];
    u32 i;

    rs_memset(zeroVel, 0, sizeof(zeroVel));
    for (i = 0; i < cutscene->entryCount; i++) {
        if (!(gCutsceneEntries[i].assetFlags & 2)) {
            continue;
        }
        gCutsceneEntries[i].soundVolume = 0;
        switch (gCutsceneEntries[i].assetIndex) {
            case 0:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.3f, 15, 15, 120, 0);
                gCutsceneEntries[i].soundVolume = 90;
                break;
            case 4:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.0f, 15, 19, 120, 0);
                gCutsceneEntries[i].soundVolume = 90;
                break;
            case 1:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.3f, 15, 18, 120, 0);
                gCutsceneEntries[i].soundVolume = 100;
                break;
            case 2:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.5f, 15, 14, 120, 0);
                gCutsceneEntries[i].soundVolume = 100;
                break;
            case 3:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.3f, 15, 17, 120, 0);
                gCutsceneEntries[i].soundVolume = 100;
                break;
            case 5:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 12.0f, 0.6f, 15, 46, 120, 0);
                gCutsceneEntries[i].soundVolume = 120;
                break;
            case 6:
                sndAddEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.7f, 15, 111, 90, 0);
                gCutsceneEntries[i].soundVolume = 110;
                break;
            case 7:
            case 8:
            case 9:
            case 10:
                sndAddEmitterEx(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 21.0f, 0.6f, 15, 7, 1, 127, 40);
                gCutsceneEntries[i].soundVolume = 127;
                break;
            case 15:
            case 16:
            case 17:
                sndAddEmitterEx(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 10.0f, 0.4f, 15, 57, 1, 90, 40);
                gCutsceneEntries[i].soundVolume = 120;
                break;
            case 14:
                sndAddEmitterEx(&gCutsceneEntries[i].emitter, (struct SndFVector *)gCutsceneEntries[i].pos, (struct SndFVector *)zeroVel, 34.0f, 0.8f, 15, 56, 1, 127, 80);
                gCutsceneEntries[i].soundVolume = 127;
                break;
        }
    }
    pos.x = camera[3][0];
    pos.y = camera[3][1];
    pos.z = camera[3][2];
    up[0] = camera[0][2];
    up[1] = camera[1][2];
    up[2] = camera[2][2];
    fwd[0] = -camera[0][1];
    fwd[1] = -camera[1][1];
    fwd[2] = -camera[2][1];
    sndAddListener((struct SndListener *)gCutsceneAudioListener, &pos.x, up, up, fwd, 2.0f, 2.0f, 50.0f, 1, 0x7F);
    gCutsceneListenerPrevPos = pos;
}


void updateCutsceneAudio(struct cuts_file_constant *cutscene, Mat4x3 camera, f32 dt) {
    struct CinematicVec3 pos;
    Vec3f up;
    Vec3f fwd;
    Vec3f vel;
    Vec3f rel;
    f32 len;
    f32 scale;
    f32 vol;
    u16 i;
    f32 *cur;
    f32 *prev;

    pos.x = camera[3][0];
    pos.y = camera[3][1];
    pos.z = camera[3][2];
    if (dt > 0.0f) {
        vel[0] = (pos.x - gCutsceneListenerPrevPos.x) / dt;
        vel[1] = (pos.y - gCutsceneListenerPrevPos.y) / dt;
        vel[2] = (pos.z - gCutsceneListenerPrevPos.z) / dt;
    } else {
        vel[0] = 0.0f;
        vel[1] = 0.0f;
        vel[2] = 0.0f;
    }
    gCutsceneListenerPrevPos = pos;
    len = vec3Length(vel);
    if (len > 50.0f) {
        scale = 50.0f / (len * 1.5f);
        vel[0] *= scale;
        vel[1] *= scale;
        vel[2] *= scale;
    }
    up[0] = camera[0][2];
    up[1] = camera[1][2];
    up[2] = camera[2][2];
    fwd[0] = -camera[0][1];
    fwd[1] = -camera[1][1];
    fwd[2] = -camera[2][1];
    sndUpdateListener((struct SndListener *)gCutsceneAudioListener, &pos.x, vel, up, fwd, 0x7F);
    for (i = 0; i < cutscene->entryCount; i++) {
        if (gCutsceneEntries[i].assetFlags & 2) {
            if (gCutsceneEntries[i].disabled != 1) {
                vol = gCutsceneEntries[i].soundVolume;
            } else {
                vol = 0.0f;
            }
            rel[0] = gCutsceneEntries[i].pos[0] - gCutsceneEntries[i].prevPos[0];
            cur = gCutsceneEntries[i].pos;
            prev = gCutsceneEntries[i].prevPos;
            rel[1] = cur[1] - prev[1];
            rel[2] = cur[2] - prev[2];
            if (dt > 0.0f) {
                rel[0] *= 1.0f / dt;
                rel[1] *= 1.0f / dt;
                rel[2] *= 1.0f / dt;
            }
            sndUpdateEmitter(&gCutsceneEntries[i].emitter, (struct SndFVector *)cur, (struct SndFVector *)rel, vol);
            *(struct CinematicVec3 *)gCutsceneEntries[i].prevPos = *(struct CinematicVec3 *)gCutsceneEntries[i].pos;
        }
    }
}

struct cuts_0058_alt {
    u32 sub_type; /* 0x00 */
    u32 frame;    /* 0x04 */
    u16 param0Lo; /* 0x0A: the entry index */
    u16 param0Hi; /* 0x08 */
    u32 param1;   /* 0x0C */
    u32 param2;   /* 0x10 */
    u32 param3;   /* 0x14 */
}; // size = 0x18

struct cuts_file_alt {
    u8 pad0000[0x58];
    struct cuts_0058_alt events[200];
};

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", strWngrotA);

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", strWngrotB);

extern char strWngrotA[];
extern char strWngrotB[];
void rotateWingNodes(u8 *, u8 *, s32, s32, f32);

void applyInitialWingAngles(void) {
    s32 xformA;
    s32 xformB;
    f32 angle;
    u8 *nodeA;
    u16 i;
    u16 entry;

    for (i = 0; i < gCurrentCutsceneFile->eventCount; i++) {
#define ACT ((struct cuts_file_alt *)gCurrentCutsceneFile)->events[i]
        if (ACT.sub_type == 0xB && ACT.frame == 0 && ACT.param2 == 0) {
            entry = ACT.param0Lo;
            switch (gCutsceneEntries[entry].assetIndex) {
                case 2:
                case 15:
                case 16:
                    angle = ACT.param1;
                    nodeA = findMeshInstanceNodeByName(gCutsceneEntries[entry].hob, strWngrotA, &xformA);
                    rotateWingNodes(nodeA,
                        findMeshInstanceNodeByName(gCutsceneEntries[entry].hob, strWngrotB, &xformB),
                        xformA, xformB, angle);
                    break;
            }
        }
    }
}


void tickCutsceneWingMoves(f32 time) {
    s32 xformA;
    s32 xformB;
    f32 t;
    f32 angle;
    u8 *nodeA;
    struct CutsceneWingMove *slot;
    u16 type;
    u16 i;

    for (i = 0; i < 16; i++) {
        if (gCutsceneWingMoves[i].active == 0) {
            continue;
        }
        slot = &gCutsceneWingMoves[i];
        type = gCutsceneEntries[slot->entry].assetIndex;
        t = (time - slot->startTime) / (slot->endTime - slot->startTime);
        if (t > 1.0f) {
            t = 1.0f;
            slot->active = 0;
            slot->fromAngle = slot->toAngle;
        } else if (t < 0.0f) {
            t = 0.0f;
        }
        t = quadraticEaseInOut(t);
        switch (type) {
            case 2:
            case 15:
            case 16:
                angle = (slot->toAngle - slot->fromAngle) * t + slot->fromAngle;
                nodeA = findMeshInstanceNodeByName(gCutsceneEntries[slot->entry].hob, strWngrotA, &xformA);
                rotateWingNodes(nodeA,
                    findMeshInstanceNodeByName(gCutsceneEntries[slot->entry].hob, strWngrotB, &xformB),
                    xformA, xformB, angle);
                break;
            default:
                slot->active = 0;
                break;
        }
    }
}

void spawnCutsceneParticleEmitter(u8, u8, f32 *, f32 *);

s32 getCutsceneDestroyedModel(char *name, char *out, s32 burstPos, u8 variant) {
    Vec3f vec;
    u8 found = 0;
    u8 special = 0;
    u8 spawn;

    if (gCutsceneUseDestroyedModels != 0) {
        if (rs_strcmp("i_gtu_hi", (char *)name) == 0) {
            if (out != NULL) {
                strcpy(out, "i_gtu_hi_dst");
            }
            found = 1;
        }
        if (rs_strcmp("i_mtu_hi", (char *)name) == 0) {
            if (out != NULL) {
                strcpy(out, "i_gtu_hi_dst");
            }
            found = 1;
        }
        if (rs_strcmp("megaturret", (char *)name) == 0) {
            if (out != NULL) {
                strcpy(out, "megaturdst");
            }
            found = 1;
        }
        if (rs_strcmp("r_tur_hi", (char *)name) == 0) {
            if (out != NULL) {
                strcpy(out, "r_tur_dst");
            }
            found = 1;
        }
        if (rs_strcmp("b_ttu_hi", (char *)name) == 0) {
            if (out != NULL) {
                strcpy(out, "b_ttu_dst");
            }
            found = 1;
        }
        if (gGameSettings.currentLevel == 7 && !found) {
            switch (variant) {
                case 1:
                    if (out != NULL) {
                        strcpy(out, "bld_a_dst");
                    }
                    found = special = 1;
                    break;
                case 2:
                    if (out != NULL) {
                        strcpy(out, "bld_b_dst");
                    }
                    found = special = 1;
                    break;
                case 3:
                    if (out != NULL) {
                        strcpy(out, "bld_c_dst");
                    }
                    found = special = 1;
                    break;
                case 4:
                    if (out != NULL) {
                        strcpy(out, "fueltnk_dst");
                    }
                    found = special = 1;
                    break;
            }
        }
    }
    spawn = 1;
    if (special) {
        spawn = (++gCutsceneDestroyedBuildingCount & 1) ^ 1;
    }
    if (found) {
        if (burstPos != 0 && spawn) {
            vec[0] = 0.3f;
            vec[1] = 1.0f;
            vec[2] = 0.2f;
            scaleVec3ByRandomRange(vec, 0.8f, 1.5f);
            spawnCutsceneParticleEmitter(0, 5, (f32 *)burstPos, vec);
        }
    }
    return found;
}

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", strCutYwngPath);

INCLUDE_RODATA("asm/nonmatchings/cinematic_overlay/cutscene_player", strCutYwng);

// Message sent through slotDispatcherIter(idx, 5, &msg) to the building NPC that is being blown up.
struct CutsceneDebrisMsg {
    u16 source;                   /* 0x00 */
    u16 owner;                   /* 0x02 */
    u16 kind;                   /* 0x04 */
    u16 damage;                   /* 0x06 */
    struct CinematicVec3 *posp;  /* 0x08 */
    s32 unk0C;                   /* 0x0C */
    struct CinematicVec3 pos;    /* 0x10 */
    struct CinematicVec3 dir;    /* 0x1C */
    s32 hitT;                   /* 0x28 */
    f32 hitDistance;                   /* 0x2C */
    f32 hitVolume;                   /* 0x30 */
    char *name;                  /* 0x34 */
}; // size 0x38

struct CutsceneDebrisRadius {
    u8 pad00[0x48];
    f32 radiusSq; /* 0x48 */
};

struct CutsceneDebrisScale {
    u8 pad00[0x28];
    f32 unk28; /* 0x28 */
};

// The object of an NPC context (ctx->ctx) for the building NPCs searched by name here.
struct CutsceneDebrisObj {
    f32 x;                               /* 0x00 */
    f32 y;                               /* 0x04 */
    f32 z;                               /* 0x08 */
    u8 pad0C[0x30 - 0x0C];
    struct CutsceneDebrisRadius **unk30; /* 0x30 */
    struct CutsceneDebrisScale *unk34;   /* 0x34 */
};

// ctx->mesh: the NPC's model, whose first word is its name.
struct CutsceneDebrisModel {
    char *name; /* 0x00 */
};



/* This inline keeps the two slot-chain results unmasked in a register (the masking is at each use), so its original
   saw them returning s32 rather than the u16 that npc_slots.h declares. */
#define findActiveNpcInSlotChainS32 ((s32 (*)(u16, struct findActiveNpcInSlotChain_arg1 *))findActiveNpcInSlotChain)
#define revalidateNpcSlotIteratorS32 ((s32 (*)(struct findActiveNpcInSlotChain_arg1 *))revalidateNpcSlotIterator)

static inline struct NpcContext *findCutsceneNpcByName(char *name, struct findActiveNpcInSlotChain_arg1 *iter,
                                                            u16 *out) {
    s32 idx;
    struct NpcContext *ctx;

    for (idx = findActiveNpcInSlotChainS32(gNpcCategoryHeads[0xE], iter); (idx & 0xFFFF) != 0xFFFF;
         idx = revalidateNpcSlotIteratorS32(iter)) {
        ctx = getNpcContextByIndex(idx);
        if (ctx != NULL && ctx->mesh != 0 &&
            rs_strcmp((char *)name, (char *)((struct CutsceneDebrisModel *)ctx->mesh)->name) == 0) {
            if (out != NULL) {
                *out = idx;
            }
            return ctx;
        }
    }
    return NULL;
}

#define DEBRIS_SPOS() (*(struct CinematicVec3 *)gCutsceneEntries[36].pos)

void spawnCutsceneDebrisField(struct CutsceneEvent *e) {
    struct rgba col;
    Vec3f point;
    Vec3f dir;
    struct CutsceneDebrisMsg p;
    struct CinematicVec3 pos;
    struct CutsceneEffectSlot s;
    struct findActiveNpcInSlotChain_arg1 iter;
    struct CutsceneEffectSlot s2;
    Vec3f conePoint;
    u16 idx;
    struct NpcContext *ctx;
    struct CutsceneDebrisObj *o;
    f32 r;
    f32 c;
    f32 a;
    f32 b;
    u16 i;
    static char *coilName;

    col = cutsceneEffectColor;
    p.source = 0xFFFF;
    p.owner = 0xFFFF;
    p.kind = 7;
    p.damage = 10000;
    p.posp = &p.pos;
    p.hitT = 0;
    p.name = NULL;
    p.dir.x = 0.0f;
    p.dir.z = 0;
    p.hitDistance = 2.0f;
    p.hitVolume = 10.0f;
    p.dir.y = 1.0f;
    switch (e->param0) {
        case 0:
            ctx = findCutsceneNpcByName("b_fac_hi", &iter, NULL);
            if (ctx != NULL) {
                o = (struct CutsceneDebrisObj *)ctx->ctx;
                s2.type = 1;
                r = sqrtfAsm((*o->unk30)->radiusSq) * 0.25f;
                s2.sizeSpread = 6.0f;
                s2.size = r;
                s2.pos[0] = o->x;
                s2.pos[1] = o->y - r * 0.5f * o->unk34->unk28;
                s2.pos[2] = o->z;
                s2.timeLeft = 6.0f;
                s2.param = 3;
                s2.spread[1] = 5.0f;
                s2.spread[0] = 4.0f;
                s2.spread[2] = 4.0f;
                insertCutsceneEffectSlot(&s2);
            }
            break;
        case 1:
            ctx = findCutsceneNpcByName("b_fac_hi", &iter, &idx);
            if (ctx != NULL) {
                p.pos = *(struct CinematicVec3 *)ctx->frame;
                p.pos.y -= 3.0f;
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 15.0f, 1.5f, 0.7f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 14.0f, 1.5f, 1.4f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 13.0f, 1.5f, 2.1f);
                spawnOrientedNpc(2, &p.pos, &p.dir, &col, 0.5f, 12.0f, 0.75f,
                                 0.25f);
                slotDispatcherIter(idx, 5, (UNIDENTIFIED_TYPE *)&p);
            }
        case 3:
            ctx = findCutsceneNpcByName("b_pwrtran_hi", &iter, &idx);
            if (ctx != NULL) {
                p.pos = *(struct CinematicVec3 *)ctx->frame;
                if (coilName == NULL) {
                    coilName = rs64_low_alloc(sizeof("cb_trns8"));
                    rs_strcpy(coilName, "cb_trns8");
                }
                p.name = coilName;
                p.pos.y -= 6.0f;
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 15.0f, 1.5f, 0.7f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 14.0f, 1.5f, 1.4f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 13.0f, 1.5f, 2.1f);
                for (i = 0; i < 12; i++) {
                    randomDirectionInCone(point, dir, 1.5f, 120, 0, 0);
                    point[0] = p.pos.x + point[0];
                    point[1] = p.pos.y + point[1];
                    point[2] = p.pos.z + point[2];
                    scaleVec3ByRandomRange(dir, 2.0f, 4.0f);
                    a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
                    b = (fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.0078125f) + 1.0f) * 3.0f + 6.0f;
                    c = (fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.6f) * 1.5f;
                    spawnDebris1Npc(point, dir, a, b, c);
                }
                slotDispatcherIter(idx, 5, (UNIDENTIFIED_TYPE *)&p);
            }
        case 4:
            ctx = findCutsceneNpcByName("b_20sb_hi", &iter, &idx);
            if (ctx != NULL) {
                p.pos = *(struct CinematicVec3 *)ctx->frame;
                p.pos.y -= 7.0f;
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 15.0f, 1.5f, 0.7f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 14.0f, 1.5f, 1.4f);
                spawnOrientedNpc(0, &p.pos, &p.dir, &col, 0.5f, 13.0f, 1.5f, 2.1f);
                spawnOrientedNpc(2, &p.pos, &p.dir, &col, 0.5f, 8.0f, 0.75f,
                                 0.35f);
                slotDispatcherIter(idx, 5, (UNIDENTIFIED_TYPE *)&p);
                dir[0] = 0.0f;
                dir[1] = 1.0f;
                dir[2] = 0.0f;
                point[0] = -3.2f;
                point[1] = 4.0f;
                point[2] = -1.2f;
                point[0] = p.pos.x + point[0];
                point[1] = p.pos.y + point[1];
                point[2] = p.pos.z + point[2];
                spawnCutsceneParticleEmitter(0, 4, point, dir);
                point[0] = 2.5f;
                point[1] = 4.0f;
                point[2] = -0.8f;
                point[0] = p.pos.x + point[0];
                point[1] = p.pos.y + point[1];
                point[2] = p.pos.z + point[2];
                spawnCutsceneParticleEmitter(0, 4, point, dir);
                point[0] = -1.0f;
                point[1] = 4.0f;
                point[2] = 1.2f;
                point[0] = p.pos.x + point[0];
                point[1] = p.pos.y + point[1];
                point[2] = p.pos.z + point[2];
                spawnCutsceneParticleEmitter(0, 4, point, dir);
                point[0] = 2.8f;
                point[1] = 4.0f;
                point[2] = 1.7f;
                point[0] = p.pos.x + point[0];
                point[1] = p.pos.y + point[1];
                point[2] = p.pos.z + point[2];
                spawnCutsceneParticleEmitter(0, 4, point, dir);
            }
            break;
        case 5:
            pos.x = 191.93f;
            pos.y = 4.04f;
            pos.z = 152.96f;
            pos.x = 47.9825f;
            pos.y = 1.01f;
            pos.z = 38.24f;
            for (i = 0; i < 12; i++) {
                randomDirectionInCone(conePoint, dir, 2.0f, 25, 96, -2);
                scaleVec3ByRandomRange(dir, 2.0f, 8.0f);
                {
                    f32 a5;
                    f32 b5;

                    a5 = ((rand() & 0x7F) - 64.0f) * 0.125f + 11.0f;
                    b5 = ((rand() & 0x7F) - 64.0f) * 0.00390625f + 1.25f;
                    spawnDebris1Npc(&pos, dir, a5, b5, ((rand() & 0x7F) - 64.0f) / 320.0f + 0.6f);
                }
            }
            spawnOrientedNpc(2, &pos, dir, &col, 0.7f, 0.7f * 1.2f, 1.0f, 0.55f);
            spawnOrientedNpc(2, &pos, dir, &col, 0.5f, 1.05f * 1.2f, 1.0f, 0.5f);
            spawnOrientedNpc(2, &pos, dir, &col, 0.3f, 1.4f * 1.2f, 1.0f, 0.45f);
            s.type = 2;
            *(struct CinematicVec3 *)s.pos = pos;
            s.timeLeft = 3.0f;
            insertCutsceneEffectSlot(&s);
            s.type = 1;
            s.param = 1;
            s.size = 1.7f;
            s.sizeSpread = 0.8f;
            s.spread[0] = 0.4f;
            s.spread[1] = 0.4f;
            s.spread[2] = 0.4f;
            s.timeLeft = 1.5f;
            insertCutsceneEffectSlot(&s);
            break;
        case 6:
            pos.x = DEBRIS_SPOS().x - 1.25f;
            pos.y = DEBRIS_SPOS().y;
            pos.z = DEBRIS_SPOS().z + 0.5f;
            *(struct CinematicVec3 *)s.pos = pos;
            s.timeLeft = 3.5f;
            s.spread[0] = 0.0f;
            s.type = 3;
            insertCutsceneEffectSlot(&s);
            s.type = 1;
            s.param = 2;
            s.sizeSpread = 2.0f;
            s.size = 5.0f;
            s.spread[0] = 9.0f;
            s.spread[1] = 0.01f;
            s.spread[2] = 4.5f;
            s.timeLeft = 2.5f;
            insertCutsceneEffectSlot(&s);
            s.timeLeft = 2.0f;
            s.param = 1;
            s.spread[0] *= 0.7077f;
            s.spread[1] *= 0.7077f;
            s.spread[2] *= 0.7077f;
            insertCutsceneEffectSlot(&s);
            dir[0] = 1.0f;
            dir[1] = 0.1f;
            dir[2] = 0.1f;
            normalize_vector(dir);
            spawnOrientedNpc(0, &pos, dir, &col, 0.5f, 22.0f, 1.5f, 1.2f);
            spawnOrientedNpc(0, &pos, dir, &col, 0.5f, 21.0f, 1.5f, 2.4f);
            spawnOrientedNpc(0, &pos, dir, &col, 0.5f, 20.0f, 1.5f, 3.6f);
            spawnOrientedNpc(0, &pos, dir, &col, 0.5f, 19.0f, 1.5f, 4.8f);
            break;
        case 7:
            pos.x = DEBRIS_SPOS().x - 1.25f;
            pos.y = DEBRIS_SPOS().y;
            pos.z = DEBRIS_SPOS().z + 0.5f;
            pos.y += 2.9f;
            spawnEffectNpcWithRampedScaleExt(&pos, 0xFFFF, 10.0f, 20.0f, 1.0f, 3.0f, 2.0f, 0.45f, 0.5f, 0.2f);
            pos.y -= 2.9f;
            col.r = 0x8C;
            col.g = 0x1E;
            col.b = 0x1E;
            col.a = 0x40;
            dir[0] = 1.0f;
            dir[1] = 0.1f;
            dir[2] = 0.1f;
            spawnOrientedNpc(1, &pos, dir, &col, 0.5f, 6.0f, 6.5f, 1.5f);
            spawnOrientedNpc(1, &pos, dir, &col, 0.5f, 5.0f, 5.0f, 1.0f);
            break;
        case 8:
            s.timer = 0;
            s.type = 5;
            s.timeLeft = 6.0f;
            s.pos[0] = 82.5f;
            s.pos[1] = -1.6f;
            s.pos[2] = 77.5f;
            s.spread[0] = 1.6f;
            s.spread[1] = 0.3f;
            s.spread[2] = 1.6f;
            insertCutsceneEffectSlot(&s);
            break;
        case 9:
            s.timer = 0;
            s.type = 5;
            s.timeLeft = 20.0f;
            s.pos[0] = 144.3f;
            s.pos[1] = -12.5f;
            s.pos[2] = 73.0f;
            s.spread[0] = 1.6f;
            s.spread[1] = 0.8f;
            s.spread[2] = 1.6f;
            insertCutsceneEffectSlot(&s);
            break;
    }
}

f32 sinf(f32);

#define MISSILE_HOB_NODE(s) ((struct CutsceneSceneNode *)&((struct MeshInstance *)(s)->missile)->meshdef0[0])
#define MISSILE_HOB_MTX(s) (((struct MeshInstance *)(s)->missile)->meshdef0[0].mtx)
#define RAND_SPREAD() ((f32)(rand() & 0x7F) - 64.0f)

static inline void insertCutsceneSlotInline(struct CutsceneEffectSlot *slot) {
    u32 i;

    for (i = 0; i < 0x40; i++) {
        if (gCutsceneEffectSlots[i].type == 0) {
            zmemcpy(&gCutsceneEffectSlots[i], slot, sizeof(struct CutsceneEffectSlot));
            break;
        }
    }
}

void tickCutsceneEffectSlots(struct CutsceneSceneNode **head, f32 dt) {
    Vec3f spawn;
    Vec3f pos;
    Vec3f dir;
    u8 snd[12];
    struct CutsceneEffectSlot slot;
    struct rgba col;
    struct CutsceneEffectSlot *s;
    u32 i;
    u32 j;
    f32 scale;
    f32 spread;
    f32 a;
    f32 b;

    rs_memset(snd, 0, sizeof(snd));
    for (i = 0; i < 0x40; i++) {
        s = &gCutsceneEffectSlots[i];
        if (s->type != 0) {
            s->timeLeft -= dt;
            if (s->timeLeft < 0.0f) {
                s->timeLeft = 0.0f;
                s->type = 0;
            }
        }
        switch (s->type) {
            case 0:
                break;
            case 1:
                if (((s16)rand() % s->param) == 0) {
                    spawn[0] = s->pos[0] + RAND_SPREAD() / (64.0f / s->spread[0]);
                    spawn[1] = s->pos[1] + RAND_SPREAD() / (64.0f / s->spread[1]);
                    spawn[2] = s->pos[2] + RAND_SPREAD() / (64.0f / s->spread[2]);
                    spawnExplosionSprite(spawn, s->size + RAND_SPREAD() / (64.0f / s->sizeSpread));
                }
                break;
            case 2:
                for (j = 0, spread = 2.0f; j < 3; j++) {
                    if (rand() & 1) {
                        scale = (s->timeLeft > 1.0f) ? 1.0f : s->timeLeft;
                        randomDirectionInCone(pos, dir, spread, 0x23, 0x60, -2);
                        scaleVec3ByRandomRange(dir, spread, 8.0f);
                        a = RAND_SPREAD() / 12.8f + 14.0f;
                        b = (RAND_SPREAD() * 0.00390625f + 1.25f) * scale;
                        spawnDebris1Npc(s->pos, dir, a, b, RAND_SPREAD() / 320.0f + 0.6f);
                    }
                }
                break;
            case 3:
                s->spread[0] += dt;
                if (s->spread[0] > 0.075f) {
                    col = cutsceneEffectColor;
                    pos[0] = s->pos[0];
                    pos[1] = s->pos[1];
                    pos[2] = s->pos[2] + RAND_SPREAD() * 0.0078125f * 30.0f;
                    quadraticEaseInOut(s->timeLeft / 3.5f);
                    dir[0] = 0.0f;
                    dir[1] = 1.0f;
                    dir[2] = 0.0f;
                    spawnOrientedNpc(2, pos, dir, &col, 0.5f, 3.0f, 1.0f, 0.35f);
                    for (j = 0; j < 8; j++) {
                        spawn[0] = pos[0] + RAND_SPREAD() / 42.666668f;
                        spawn[1] = pos[1];
                        spawn[2] = pos[2] + RAND_SPREAD() / 25.6f;
                        spawnExplosionSprite(spawn, RAND_SPREAD() / 28.444445f + 4.0f);
                    }
                    s->spread[0] = 0.0f;
                }
                break;
            case 4:
                switch (s->param) {
                    case 0:
                        s->missile = instantiateHobObjectByName("i_missile");
                        s->timer = 0.0f;
                        s->param = 1;
                        pos[0] = s->pos[0];
                        pos[1] = s->pos[1] + 1.5f;
                        pos[2] = s->pos[2];
                        if (!(rand() & 1)) {
                            sndAddEmitter(NULL, (struct SndFVector *)pos, (struct SndFVector *)snd, 24.0f, 0.2f, 0,
                                             !(rand() & 1) ? 0x35 : 0x30, 0x55, 0);
                        }
                        /* fallthrough */
                    case 1:
                        s->timer += dt * 1.1f;
                        pos[0] = s->pos[0];
                        pos[1] = s->pos[1] + sinf((1.0f - s->timer) * 1.5707964f) * 1.5f;
                        pos[2] = s->pos[2];
                        if (s->timer > 1.0f) {
                            struct CinematicVec3 down = { 0.0f, -1.0f, 0.0f };

                            spawnCutsceneParticleEmitter(0, 6, s->pos, &down.x);
                            if (!(rand() & 1)) {
                                sndAddEmitter(NULL, (struct SndFVector *)pos, (struct SndFVector *)snd, 24.0f, 0.2f,
                                                 0, 0xC, 0x78, 0);
                            }
                            s->timer = 0.0f;
                            s->param = 2;
                        } else {
                            buildScaleMat34(MISSILE_HOB_MTX(s), 0.1f, 0.1f, 0.1f);
                            rotateMat34X(MISSILE_HOB_MTX(s), 90.0f);
                            translateMat34(MISSILE_HOB_MTX(s), pos[0], pos[1], pos[2]);
                            LIST_PUSH(head, MISSILE_HOB_NODE(s));
                        }
                        break;
                    case 2:
                        s->timer += 1.0f;
                        if (s->timer > 3.0f) {
                            releaseMeshInstance(s->missile);
                            s->timeLeft = 0.0f;
                        }
                        break;
                }
                break;
            case 5:
                s->timer += dt;
                if (s->timer > 0.3f) {
                    slot.pos[0] = s->pos[0] + RAND_SPREAD() / (64.0f / s->spread[0]);
                    slot.pos[1] = s->pos[1] + RAND_SPREAD() / (64.0f / s->spread[1]);
                    slot.pos[2] = s->pos[2] + RAND_SPREAD() / (64.0f / s->spread[2]);
                    slot.param = 0;
                    slot.timer = 0.0f;
                    slot.type = 4;
                    slot.timeLeft = 99.0f;
                    insertCutsceneSlotInline(&slot);
                    s->timer = 0.0f;
                }
                break;
        }
    }
}


void buildCutsceneGradientBuffers(void) {
    s8 i;
    s8 j;
    u8 r;
    u8 g;
    u8 b;
    u8 a;

    for (i = 0; i < 3; i++) {
        gCutsceneSparkPalettes[i] = rs_malloc(0x80, 0x10);
        for (j = 0; j < 0x20; j++) {
            b = 0;
            g = 0;
            r = 0;
            a = 0xFF;
            if (j & 1) {
                switch (i) {
                    case 0:
                        r = g = b = a = ~(j * 7);
                        break;
                    case 1:
                        g = ~(j * 7);
                        break;
                    case 2:
                        r = ~(j * 7);
                        g = r / 3;
                        break;
                }
            } else {
                switch (i) {
                    case 0:
                        r = g = b = a = 0;
                        break;
                    case 1:
                        r = g = b = a = 0;
                        break;
                    case 2:
                        b = a = 0xC8;
                        r = g = 0x50;
                        break;
                }
            }
            gCutsceneSparkPalettes[i][j * 4 + 0] = r;
            gCutsceneSparkPalettes[i][j * 4 + 1] = g;
            gCutsceneSparkPalettes[i][j * 4 + 2] = b;
            gCutsceneSparkPalettes[i][j * 4 + 3] = a;
        }
    }
}

// The particle emitter template (initEmitterTemplate, spawnParticleEmitter).
struct CutsceneEmitterTemplate {
    f32 cullRadius;
    f32 pos[3];
    f32 velX;  /* 0x10 */
    f32 velY;  /* 0x14 */
    f32 velZ;  /* 0x18 */
    f32 speedJitter;  /* 0x1C */
    f32 spreadAxisAX;  /* 0x20 */
    f32 spreadAxisAY;  /* 0x24 */
    f32 spreadAxisAZ;  /* 0x28 */
    f32 spreadAxisBX;  /* 0x2C */
    f32 spreadAxisBY;  /* 0x30 */
    f32 spreadAxisBZ;  /* 0x34 */
    f32 posSpread;  /* 0x38 */
    s16 spreadAngleA;  /* 0x3C */
    s16 spreadAngleB;  /* 0x3E */
    f32 spawnRate;  /* 0x40 */
    f32 spawnRateJitter;  /* 0x44 */
    f32 spawnRateDecay;  /* 0x48 */
    f32 lifetime;  /* 0x4C */
    f32 lifetimeJitter;  /* 0x50 */
    f32 drag;  /* 0x54 */
    f32 unk58;  /* 0x58 */
    f32 unk5C;  /* 0x5C */
    s32 childHandler;  /* 0x60 */
    u32 sprites; /* 0x64 */
    u32 palette;  /* 0x68 */
    u8 spriteCount;   /* 0x6C */
    u8 paletteCount;   /* 0x6D */
    s16 animRate;  /* 0x6E */
    s16 startSize;  /* 0x70 */
    s16 endSize;  /* 0x72 */
    s16 particleCount;  /* 0x74 */
    s32 meshFlags;  /* 0x78 */
    u16 flags;  /* 0x7C */
}; // size = 0x80

void destroyCutsceneEntryEmitter(u8);

void spawnCutsceneParticleEmitter(u8 slot, u8 type, f32 *pos, f32 *dir) {
    Mat4x3 m;
    struct CutsceneEmitterTemplate t;

    if (pos != NULL && dir != NULL) {
        m[0][0] = pos[0];
        m[0][1] = pos[1];
        m[0][2] = pos[2];
        m[1][0] = dir[0];
        m[1][1] = dir[1];
        m[1][2] = dir[2];
        m[2][0] = 0.0f;
        m[2][1] = 1.0f;
        m[2][2] = 0.0f;
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
    } else {
        extractFrameFromMat34(m, gCutsceneEntries[slot].worldMatrix);
    }
    initEmitterTemplate((struct NpcCtxInit *)&t, (u8 *)m, 0);
    switch (type) {
        case 0:
            t.sprites = (u32)(uintptr_t)(gParticleSprites + 0x18);
            t.unk58 = 1.0f;
            t.palette = (u32)(uintptr_t)(gParticlePalette);
            t.spriteCount = 2;
            t.drag = 0.95f;
            t.paletteCount = 0x10;
            t.spawnRate = 20.0f;
            t.startSize = 0xC;
            t.spawnRateDecay = 2.5f;
            t.flags |= 8;
            t.posSpread = 0.01f;
            t.velX = -m[1][0];
            t.endSize = 0x55;
            t.spreadAngleA = 0xF;
            t.spreadAngleB = 0xF;
            t.velY = -m[1][1];
            t.velZ = -m[1][2];
            t.velY -= 0.1f;
            break;
        case 1:
            t.spriteCount = 2;
            t.sprites = (u32)(uintptr_t)(gParticleSprites + 0x18);
            t.palette = (u32)(uintptr_t)(gParticlePalette);
            t.paletteCount = 0x10;
            t.startSize = 0xC;
            t.unk58 = 1.0f;
            t.flags |= 8;
            t.posSpread = 0.01f;
            t.drag = 0.95f;
            t.spawnRate = 20.0f;
            t.spawnRateDecay = 2.5f;
            t.velX = -m[1][0];
            t.velY = -m[1][1];
            t.velZ = -m[1][2];
            t.endSize = 0x55;
            t.velY -= 0.2;
            t.velX *= 3.5f;
            t.spreadAngleA = 0xF;
            t.spreadAngleB = 0xF;
            t.velZ *= 3.5f;
            t.velY *= 3.5f;
            break;
        case 2:
            t.sprites = (u32)(uintptr_t)(gExplosionTextures);
            t.velX = 0.0f;
            t.velY = 0.0f;
            t.spriteCount = 11;
            t.animRate = 0x1E00;
            t.paletteCount = 0x10;
            t.startSize = 0x40;
            t.velZ = 0.0f;
            t.palette = (u32)(uintptr_t)(gParticlePalette + 0x40);
            t.spreadAngleA = 0;
            t.flags |= 0x18;
            t.unk58 = 1.0f;
            t.spreadAngleB = 0;
            t.drag = 0.8f;
            t.endSize = 0x55;
            t.meshFlags |= 0x09000000;
            t.spawnRate = 8.0f;
            t.lifetime = 1.0f;
            t.velX = -m[1][0];
            t.velZ = -m[1][2];
            t.velX *= 1.75f;
            t.velY = -m[1][1];
            t.posSpread = 0.0f;
            t.particleCount = 100;
            t.velY *= 1.75f;
            t.velZ *= 1.75f;
            break;
        case 4:
            t.sprites = (u32)(uintptr_t)(gExplosionTextures);
            t.velX = 0.0f;
            t.velY = 0.0f;
            t.spriteCount = 11;
            t.animRate = 0x1E00;
            t.paletteCount = 0x10;
            t.startSize = 0x2C0;
            t.velZ = 0.0f;
            t.palette = (u32)(uintptr_t)(gParticlePalette + 0x40);
            t.spreadAngleA = 0;
            t.flags |= 0x18;
            t.unk58 = 1.0f;
            t.spreadAngleB = 0;
            t.drag = 0.8f;
            t.endSize = 0xB00;
            t.meshFlags |= 0x09000000;
            t.spawnRate = 8.0f;
            t.lifetime = 1.0f;
            t.velX = -m[1][0];
            t.velZ = -m[1][2];
            t.velX *= 1.75f;
            t.velY = -m[1][1];
            t.posSpread = 0.0f;
            t.particleCount = 100;
            t.velY *= 1.75f;
            t.velZ *= 1.75f;
            break;
        case 5:
            t.sprites = (u32)(uintptr_t)(gExplosionTextures);
            t.velX = 0.0f;
            t.velY = 0.0f;
            t.spriteCount = 11;
            t.animRate = 0x1E00;
            t.paletteCount = 0x10;
            t.startSize = 0x230;
            t.velZ = 0.0f;
            t.palette = (u32)(uintptr_t)(gParticlePalette + 0x40);
            t.spreadAngleA = 0;
            t.flags |= 0x18;
            t.unk58 = 1.0f;
            t.spreadAngleB = 0;
            t.drag = 0.8f;
            t.endSize = 0x8C0;
            t.meshFlags |= 0x09000000;
            t.spawnRate = 5.0f;
            t.lifetime = 1.0f;
            t.velX = -m[1][0];
            t.velZ = -m[1][2];
            t.velX *= 2.25f;
            t.velY = -m[1][1];
            t.posSpread = 0.0f;
            t.particleCount = 150;
            t.velY *= 2.25f;
            t.velZ *= 2.25f;
            break;
        case 3:
            t.sprites = (u32)(uintptr_t)(gExplosionTextures);
            t.spriteCount = 20;
            t.startSize = 0x40;
            t.animRate = 0;
            t.palette = 0;
            t.paletteCount = 0;
            t.flags |= 8;
            t.velX = 0.0f;
            t.unk58 = 1.0f;
            t.velY = 0.0f;
            t.velZ = 0.0f;
            t.drag = 0.8f;
            t.meshFlags |= 0x09000000;
            t.spawnRate = 8.0f;
            t.endSize = 0x55;
            t.spreadAngleA = 0;
            t.lifetime = 1.0f;
            t.velX = -m[1][0];
            t.velY = -m[1][1];
            t.velX *= 1.5f;
            t.velY -= 0.2;
            t.spreadAngleB = 0;
            t.velZ = -m[1][2];
            t.particleCount = 100;
            t.posSpread = 0.0f;
            t.velZ *= 1.5f;
            t.velY *= 1.5f;
            break;
        case 6:
            t.spriteCount = 1;
            t.sprites = (u32)(uintptr_t)(gParticleSprites + 0x20);
            t.animRate = 0;
            t.palette = (u32)(uintptr_t)(gCutsceneSparkPalettes[(s16)((s16)rand() % 3)]);
            t.paletteCount = 0x20;
            t.flags |= 8;
            t.endSize = 1;
            t.startSize = 0x1E;
            t.drag = 0.0f;
            t.unk58 = 1.0f;
            t.meshFlags |= 0x09000000;
            t.spawnRate = 80.0f;
            t.lifetime = 3.0f;
            t.particleCount = 0x1E;
            t.velX = 0.0f;
            t.velY = -0.25f;
            t.velZ = 0.0f;
            t.spreadAxisAX = 1.2f;
            t.spreadAxisAY = 0.0f;
            t.spreadAxisAZ = 0.0f;
            t.spreadAxisBX = 0.0f;
            t.spreadAxisBY = 0.0f;
            t.spreadAxisBZ = 1.2f;
            t.spreadAngleA = 0x1C;
            t.spreadAngleB = 0x1C;
            t.posSpread = 0.02f;
            gCutsceneBurstForceField.forceX = 0;
            gCutsceneBurstForceField.forceZ = 0;
            gCutsceneBurstForceField.inactive = 0;
            gCutsceneBurstForceField.forceY = 0.25f;
            addEmitterForceField(spawnParticleEmitter(&t), &gCutsceneBurstForceField);
            return;
    }
    if (pos == NULL) {
        if (gCutsceneEntries[slot].emitterSlot != 0xFFFF) {
            destroyCutsceneEntryEmitter(slot);
        }
        gCutsceneEntries[slot].emitterSlot = createNpcReference(0xFFFF, spawnParticleEmitter(&t));
    } else {
        spawnParticleEmitter(&t);
    }
}


void processCutsceneActions(struct cuts_file_constant *cutscene, u8 craft) {
    u32 slot;
    u32 i;

    for (i = 0; i < ((struct cuts_file_flags *)cutscene)->eventCount; i++) {
        if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 0x15) {
            gCutsceneUseDestroyedModels = ((struct cuts_file_flags *)cutscene)->events[i].param0.h.lo;
        }
        if (gEndingCutsceneActive != 0 && gEndingMedalTier == 0) {
            if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 6 && ((struct cuts_file_flags *)cutscene)->events[i].param0.w == 0x1B) {
                ((struct cuts_file_flags *)cutscene)->events[i].sub_type = 7;
            }
            if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 0) {
                ((struct cuts_file_flags *)cutscene)->events[i].sub_type = 7;
                ((struct cuts_file_flags *)cutscene)->events[i].param0.w = 0x1B;
            }
        }
        if (((struct cuts_file_flags *)cutscene)->events[i].sub_type == 0x12) {
            slot = ((struct cuts_file_flags *)cutscene)->events[i].param0.w;
            if (((struct cuts_file_flags *)cutscene)->events[i].param1 != 0 && craft == 5) {
                slot = ((struct cuts_file_flags *)cutscene)->events[i].param1;
                if (slot == 99) {
                    return;
                }
            }
            switch (craft) {
                case 0:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/xwing", 16);
                    break;
                case 1:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/ywing", 16);
                    break;
                case 2:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/awing", 16);
                    break;
                case 3:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/vwing", 16);
                    break;
                case 4:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/snowspeeder", 22);
                    break;
                case 5:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/falcon", 17);
                    break;
                case 6:
                    memcpy(cutscene->entries[slot].name, "tie_inter", 10);
                    break;
                case 7:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/t16", 14);
                    break;
                case 8:
                    memcpy(cutscene->entries[slot].name, "pl_crafts/koelsch", 18);
                    break;
            }
        }
    }
}

extern s32 gSceneViSetFlags;
extern s32 gSceneViClearFlags;

f32 tickLogoCutscene(u32 frame) {
    struct ui_element_mk2 *e;
    f32 w UNUSED;
    f32 h UNUSED;
    f32 v;
    f32 ret;
    void *sub;

    e = getBackdropElement(gCutsceneBackdropFactor);
    e->width_scale = gCutsceneViewWidth * 0.34f / 240.0f;
    e->height_scale = gCutsceneScreenHeight * 0.48f / 240.0f;
    e->flags |= 0x02400001;
    e->xpos = e->width_scale * -256.0f;
    e->ypos = e->height_scale * -48.0f + 5.0f;
    setLookupEntryActive(gCutsceneBackdropList, e, frame >= 996);
    // Permuter: going through a void * temporary here (and only here) fixes the register choice.
    sub = getBackdropElement(gCutsceneBackdropF5);
    e = sub;
    e->width_scale = gCutsceneViewWidth * 0.38f / 240.0f;
    e->height_scale = gCutsceneScreenHeight * 0.47f / 240.0f;
    e->flags |= 0x02400001;
    e->xpos = e->width_scale * -96.0f;
    e->ypos = e->height_scale * -128.0f;
    setLookupEntryActive(gCutsceneBackdropList, e, frame >= 996);
    e = getBackdropElement(gCutsceneBackdropNin);
    e->width_scale = gCutsceneViewWidth * 0.28f / 240.0f;
    e->height_scale = gCutsceneScreenHeight * 0.37f / 240.0f;
    e->flags |= 0x02400000;
    e->xpos = e->width_scale * -128.0f;
    e->ypos = e->height_scale * -128.0f;
    setLookupEntryActive(gCutsceneBackdropList, e, frame < 95);
    v = 0.0f;
    if (frame >= 745 && frame < 776) {
        v = ((f32)frame - 745.0f) / 30.0f;
        v = quadraticEaseInOut(1.0f - v) * 255.0f;
        gLevelClearColor.r = v;
        gLevelClearColor.g = v;
        gLevelClearColor.b = v;
    }
    if (frame >= 301 && frame < 320) {
        setTerrainViewDistanceRange(19.75f, 19.75f);
    }
    gCutsceneBlankFrames = 0;
    ret = 1.0f;
    if (frame < 80) {
        ret = 2.0f;
    }
    if (frame >= 110 && frame < 121) {
        ret = ((f32)frame - 110.0f) / 10.0f + 1.0f;
    }
    if (frame >= 121 && frame < 770) {
        ret = 2.0f;
    }
    if (!(gGameSettings.unlockAndSettingsFlags[1] & 1)) {
        if (frame >= 780 && frame < 996) {
            gSceneViSetFlags |= 0x11;
            gSceneViClearFlags &= ~0x11;
        } else {
            gSceneViSetFlags &= ~0x11;
            gSceneViClearFlags |= 0x11;
        }
    }
    return ret;
}

f32 sinf(f32);
f32 cosf(f32);
struct EnvMapMesh;
void computeEnvMapReflectionUvs(struct EnvMapMesh *, Mat4x3, Vec3f, f32);

void tickEndingCutscene(u32 frame, f32 dt UNUSED) {
    Vec3f eye;
    struct ui_element_mk2 *e;
    f32 v;

    e = getBackdropElement(gCutsceneBackdropBigCor);
    e->width_scale = gCutsceneViewWidth * 0.8f / 240.0f;
    e->height_scale = gCutsceneScreenHeight / 240.0f;
    e->flags |= 0x02400003;
    e->xpos = e->width_scale * -64.0f + 4.0f;
    e->ypos = e->height_scale * -64.0f + 5.0f;
    setLookupEntryActive(gCutsceneBackdropList, e, gEndingMedalTier ? frame < 200 : frame < 420);
    v = 1.0f;
    e->rgba.r = 0xFF;
    e->rgba.g = 0xFF;
    e->rgba.b = 0xFF;
    gEndingMedalTint.r = 0xFF;
    gEndingMedalTint.g = 0xFF;
    gEndingMedalTint.b = 0xFF;
    gEndingMedalScale = 1.34f;
    if (frame >= 170 && frame <= 200) {
        v = 1.0 - ((f32)frame - 170.0) / 30.0;
    }
    if (frame >= 390 && frame <= 420) {
        v = ((f32)frame - 390.0) / 30.0;
    }
    gEndingMedalTint.a = (1.0f - v) * 255.0f;
    e->rgba.a = gEndingMedalTier ? (u8)(v * 255.0f) : 0xFF;
    if (gEndingMedalTier) {
        if ((frame >= 170 && frame <= 200) || (frame >= 390 && frame <= 420)) {
            gEndingMedalTint.r = endingMedalTintColors[gEndingMedalTier - 1][0] * 255.0f / 1.7f;
            gEndingMedalTint.g = endingMedalTintColors[gEndingMedalTier - 1][1] * 255.0f / 1.7f;
            gEndingMedalTint.b = endingMedalTintColors[gEndingMedalTier - 1][2] * 255.0f / 1.7f;
            applyRgbaTintToMeshVertices(gCutsceneEntries[27].meshInstance, &gEndingMedalTint);
        }
        if (frame > 170 && frame < 420) {
            eye[0] = cosf(gCutsceneTime * 30.0f * 1.1f * 3.1415927f / 180.0f) * 50.0f;
            eye[1] = sinf(gCutsceneTime * 30.0f * 1.2f * 3.1415927f / 180.0f) * 50.0f;
            eye[2] = sinf(gCutsceneTime * 30.0f * 1.3f * 3.1415927f / 180.0f) * 10.0f;
            computeEnvMapReflectionUvs((struct EnvMapMesh *)((struct MeshInstance *)gCutsceneEntries[27].meshInstance)->meshdef1,
                                                   gCutsceneEntries[27].worldMatrix, eye, 0.9f);
        }
    }
    gCutsceneSkipShadowListHead = frame < 420;
}

struct EnvMapGroupList {
    u8 pad00[offsetof(struct facegroup, face_offset)];
    u8 *groups; /* 0x08 */
    s32 count;  /* 0x0C */
};

struct EnvMapMesh {
    u8 pad00[offsetof(struct meshdef1, facegroup_pointer)];
    struct EnvMapGroupList *list; /* 0x20 */
    s16 *verts;                   /* 0x24 */
    s16 *normals;                 /* 0x28 */
};


void computeEnvMapReflectionUvs(struct EnvMapMesh *mesh, Mat4x3 mtx, Vec3f eye, f32 scale) {
    s32 i;
    Vec3f tmp;
    Vec3f dir;
    s32 n;
    s32 k;
    u8 *grp;
    u16 *norms;
    u16 *verts;
    u16 *uvs;
    u32 info;
    u16 *cache UNUSED;
    f32 *nrm;
    s16 *v;
    f32 d;

    for (i = 0; i < 64; i++) {
        gCutsceneEnvMapNormalCacheIds[i] = 0xFFFF;
    }
    n = mesh->list->count;
    grp = mesh->list->groups;
    for (; n > 0; n--) {
        info = ((u32 *)grp)[1];
        norms = (u16 *)(grp + ((info & 0xFC0) >> 4));
        verts = (u16 *)(grp + ((info >> 16) & 0xFC));
        uvs = (u16 *)(grp + (info & 0x3F) * 4);
        if (((u32 *)grp)[0] & 4) {
            k = 2;
            if (((u32 *)grp)[0] & 8) {
                k = 3;
            }
            for (; k >= 0; k--) {
                i = *norms++;
                nrm = gCutsceneEnvMapNormalCache[i & 0x3F];
                if (gCutsceneEnvMapNormalCacheIds[i & 0x3F] != i) {
                    gCutsceneEnvMapNormalCacheIds[i & 0x3F] = i;
                    v = &mesh->normals[i * 4];
                    tmp[0] = v[0];
                    tmp[1] = v[1];
                    tmp[2] = v[2];
                    rotateVec3ByMat3x3(mtx, tmp, nrm);
                    normalize_vector(nrm);
                }
                v = &mesh->verts[*verts * 4];
                tmp[0] = v[0] * 0.00390625f;
                tmp[1] = v[1] * 0.00390625f;
                tmp[2] = v[2] * 0.00390625f;
                transformVec3ByMat34(mtx, tmp, dir);
                dir[0] -= eye[0];
                dir[1] -= eye[1];
                dir[2] -= eye[2];
                normalize_vector(dir);
                d = 2.0f * (nrm[0] * dir[0] + nrm[1] * dir[1] + nrm[2] * dir[2]);
                dir[0] -= d * nrm[0];
                dir[1] -= d * nrm[1];
                dir[2] -= d * nrm[2];
                verts++;
                *(u32 *)uvs = ((u32)(u16)(s32)(scale * (1.0f - dir[0]) * 4096.0f) << 16) |
                              (u16)(s32)(scale * (1.0f - dir[2]) * 4096.0f);
                uvs += 2;
            }
        }
        grp += (((u32 *)grp)[1] >> 22) & 0xFC;
    }
}

struct BackdropAsset {
    u16 flags;  /* 0x00 */
    u16 pad02;  /* 0x02 */
    u16 width;  /* 0x04 */
    u16 height; /* 0x06 */
    u8 pad08[4];
    u8 data[1]; /* 0x0C */
};

struct CinematicBackdrop {
    u16 tileW;                     /* 0x00 */
    u16 tileH;                     /* 0x02 */
    u16 depth;                     /* 0x04 */
    u16 pad06;                     /* 0x06 */
    u32 count;                     /* 0x08 */
    struct ui_element_mk2 *elem;   /* 0x0C */
    struct BackdropAsset *asset;   /* 0x10 */
    u16 *ids;                      /* 0x14 */
    u8 slot;                       /* 0x18 */
    u8 pad19[3];
    s32 unk1C;                     /* 0x1C */
    u8 pad20[0x18];
}; // size 0x38

int sprintf(char *, const char *, ...);

struct CinematicBackdropView *loadBackdropAsset(char *name, s32 tileW, s32 tileH, u8 additive) {
    char matName[6];
    char texName[7];
    char path[64];
    struct texture_entry tex;
    struct material_entry mat;
    struct CinematicBackdrop *obj;
    struct ui_element_mk2 *elem;
    u8 *pixels;
    s32 palSize;
    u32 off;
    u32 i;
    u32 j;
    u32 cols;
    u16 flags;
    s32 fmt;
    u16 id;

    obj = rs_malloc(sizeof(struct CinematicBackdrop), 0x10);
    rs_memset(obj, 0, sizeof(struct CinematicBackdrop));
    sprintf(path, "backdrop/%s", name);
    obj->asset = load_asset(path);
    rs64_image_fix_partial((struct partial_image_header *)obj->asset);
    obj->unk1C = 0;
    obj->tileW = tileW;
    obj->tileH = tileH;
    obj->depth = 2;
    obj->slot = gBackdropTextureSlot++;
    palSize = 0x100;
    if ((obj->asset->flags & 0xF) == 0) {
        obj->depth = 1;
        palSize = 0x10;
    }
    if ((obj->asset->flags & 0xF) == 2) {
        obj->depth = 4;
    }
    if ((obj->asset->flags & 0xF) == 3) {
        obj->depth = 8;
    }
    obj->count = (obj->asset->width + obj->tileW - 1) / obj->tileW;
    obj->count *= (obj->asset->height + obj->tileH - 1) / obj->tileH;
    obj->ids = rs_malloc(obj->count * 2, 0x10);
    for (i = 0; i < obj->count; i++) {
        obj->ids[i] = 0xFFFF;
    }
    elem = rs_malloc(sizeof(*elem), 0x10);
    obj->elem = elem;
    rs_memset(elem, 0, sizeof(*elem));
    obj->elem->texture_id_pointer = rs_malloc(obj->count * 2, 0x10);
    memcpy(matName, "P____", sizeof(matName));
    memcpy(texName, "Q_____", sizeof(texName));
    matName[1] = obj->slot + 'A';
    texName[1] = obj->slot + 'A';
    rs_memset(&mat, 0, sizeof(mat));
    rs_memset(&tex, 0, sizeof(tex));
    rs_strcpy((char *)mat.material_name, (char *)matName);
    tex.texture_name_offset = texName;
    tex.width = obj->tileW;
    tex.height = obj->tileH;
    tex.one = 1;
    flags = obj->asset->flags;
    if (additive) {
        flags |= 0x2000;
    }
    tex.flags_type = flags;
    tex.plte_offset = obj->asset->data;
    tex.pixel_offsets[0] = rs_malloc(obj->tileW * obj->tileH * obj->depth / 2, 0x10);
    pixels = obj->asset->data + ((obj->asset->flags & 0x8000) ? palSize * 4 : palSize * 3);
    fmt = obj->asset->flags & 0xF;
    if ((u32)(fmt - 4) < 2 || (u16)fmt == 2 || (u16)fmt == 3) {
        pixels = obj->asset->data;
    }
    for (i = 0; i < obj->count; i++) {
        sprintf(mat.material_name + 2, "%03ld", i);
        sprintf(tex.texture_name_offset + 2, "%03ld", i);
        cols = obj->asset->width / obj->tileW;
        off = (i % cols) * obj->tileW;
        off += (i / cols) * obj->tileH * obj->asset->width;
        off *= obj->depth;
        off >>= 1;
        for (j = 0; j < obj->tileH; j++) {
            zmemcpy((u8 *)tex.pixel_offsets[0] + ((j * obj->tileW * obj->depth) >> 1),
                    pixels + (off + ((j * obj->asset->width * obj->depth) >> 1)),
                    obj->tileW * obj->depth / 2);
        }
        id = registerHmtTextureInTable(&mat, &tex, 1);
        obj->ids[i] = elem->texture_id_pointer[i] = id;
    }
    rs_free(tex.pixel_offsets[0]);
    elem->texture_count = obj->asset->width / obj->tileW;
    elem->tileRows = obj->asset->height / obj->tileH;
    elem->width_scale = 1.0f;
    elem->height_scale = 1.0f;
    elem->rgba.r = 0xFF;
    elem->rgba.g = 0xFF;
    elem->rgba.b = 0xFF;
    elem->rgba.a = 0xFF;
    rs_free(obj->asset);
    obj->asset = NULL;
    return (struct CinematicBackdropView *)obj;
}

struct CinematicBackdropView *createSolidBackdrop(s16 width, s16 height) {
    struct material_entry mat = { 1, 0, 1.0f, 1.0f, 0, 0, { 0 }, "P____" };
    char rs64_tex_name[] = "P____";
    struct texture_entry tex = { { 0 }, NULL, rs64_tex_name, 0, 0, 1, 0, 2, { 0 } };
    struct CinematicBackdrop *obj;
    struct ui_element_mk2 *elem;
    s32 size;
    u16 id;
    u32 i;

    obj = rs_malloc(sizeof(struct CinematicBackdrop), 0x10);
    rs_memset(obj, 0, sizeof(struct CinematicBackdrop));
    obj->tileW = 0x40;
    obj->tileH = 0x10;
    obj->depth = 4;
    obj->count = (width + obj->tileW - 1) / obj->tileW;
    obj->count *= (height + obj->tileH - 1) / obj->tileH;
    obj->ids = rs_malloc(obj->count * 2, 0x10);
    elem = rs_malloc(sizeof(*elem), 0x10);
    obj->elem = elem;
    rs_memset(elem, 0, sizeof(*elem));
    elem->texture_id_pointer = rs_malloc(obj->count * 2, 0x10);
    size = obj->tileW * obj->tileH * obj->depth / 2;
    tex.width = obj->tileW;
    tex.height = obj->tileH;
    tex.pixel_offsets[0] = rs_malloc(size, 0x10);
    rs_memset(tex.pixel_offsets[0], 0xFF, size);
    tex.texture_name_offset[1] = gBackdropTextureSlot + 'A';
    mat.material_name[1] = gBackdropTextureSlot + 'A';
    id = registerHmtTextureInTable(&mat, &tex, 1);
    elem->texture_id_pointer[0] = obj->ids[0] = id;
    rs_free(tex.pixel_offsets[0]);
    elem->texture_count = width / obj->tileW;
    elem->tileRows = height / obj->tileH;
    elem->height_scale = 1.0f;
    elem->width_scale = 1.0f;
    for (i = 1; i < obj->count; i++) {
        elem->texture_id_pointer[i] = elem->texture_id_pointer[0];
        obj->ids[i] = 0xFFFF;
    }
    obj->slot = gBackdropTextureSlot++;
    return (struct CinematicBackdropView *)obj;
}

void playEndingCutscene(u8 *medals, u8 controller) {
    s32 unused UNUSED;
    u8 allBronze;
    u8 allSilver;
    u8 allGold;
    u8 i;
    u8 medal;

    allBronze = 1;
    allSilver = 1;
    allGold = 1;
    for (i = 0; i < 0x10; i++) {
        medal = medals[i];
        if (medal < 3) {
            allGold = 0;
        }
        if (medal < 2) {
            allSilver = 0;
        }
        if (medal < 1) {
            allBronze = 0;
        }
    }
    gEndingMedalTier = 0;
    if (allBronze) {
        gEndingMedalTier = 1;
    }
    if (allSilver) {
        gEndingMedalTier = 2;
    }
    if (allGold) {
        gEndingMedalTier = 3;
    }
    cinematicLoopBody(3, 2, controller);
}

u8 shouldShowCutsceneForLevelStage(u8 levelId, u8 type) {
    u8 ret;

    ret = (type == 0);
    if (type == 1) {
        ret = 1;
    }
    if (levelId >= LEVEL_BEGGARS_CANYON) {
        ret = 0;
    }
    if (levelId == LEVEL_CORELLIA) {
        if (type == 2) {
            ret = 1;
        }
    }
    if ((levelId == LEVEL_LOGO) && ((type & 0xFF) == 2)) {
        ret = 1;
    }
    return ret;
}


char *getAssetNameForNpcType(u8 datSubType) {
    switch (datSubType) {
    case DAT_UNKNOWN_00:
    case DAT_TYPE_0_GENERIC_BUILDING:
    case DAT_TYPE_0_21:
    case DAT_TYPE_0_IMPERIAL_TRAIN_PILLAR:
    case DAT_TYPE_0_IMPERIAL_PLATFORM:
    case DAT_TYPE_0_POWER_GENERATOR:
    case DAT_TYPE_0_4B:
        return NULL;
    case DAT_TYPE_0_TALORAAN_TURRET:
        return "b_ttu_hi";
    case DAT_TYPE_0_RADAR_DISH:
        return "b_lrsp";
    case DAT_TYPE_0_REBEL_TRANSPORT:
        return "reb_transport";
    case DAT_TYPE_0_REBEL_COMBAT:
        return "r_combat";
    case DAT_TYPE_0_MEGA_TURRENT:
        return "megaturret";
    case DAT_TYPE_0_REBEL_TURRET:
        return "r_tur_hi";
    case DAT_TYPE_0_GUN_TURRET:
        return "i_gtu_hi";
    default:
        return NULL;
    }
}

Vec3f *getCutsceneCameraPos(void) {
    return gCutsceneCameraPosPtr;
}

void cuts_0058_bubble_sort(struct cuts_file_constant *cutscene) {
    struct CutsceneEvent temp;
    struct CutsceneEvent *a;
    struct CutsceneEvent *b;
    u16 j;
    u16 i;

    if (cutscene->eventCount >= 2U) {
        for (i = 0; i < cutscene->eventCount; i++) {
            for (j = i + 1; j < cutscene->eventCount; j++) {
                a = &cutscene->events[i];
                b = &cutscene->events[j];
                if (a->frame > b->frame) {
                    zmemcpy(&temp, a, sizeof(struct CutsceneEvent));
                    zmemcpy(a, b, sizeof(struct CutsceneEvent));
                    zmemcpy(b, &temp, sizeof(struct CutsceneEvent));
                }
            }
        }
    }
}

void noopHandler_800AEB30(struct cuts_file_constant *cutscene UNUSED) {
}

extern s32 gDataManifestSlot;

void freeCutsceneResources(void) {
    freeTxtFile();
    freeManifestSegmentAssets(gDataManifestSlot);
    zmemcpy(&gBootConfig, &gCutsceneSavedBootConfig, sizeof(gBootConfig));
}

void applyInitialWingAngles(void);

void resetCutsceneWingMoves(void) {
    u16 i;

    for (i = 0; i < 16; i++) {
        gCutsceneWingMoves[i].active = 0;
        gCutsceneWingMoves[i].fromAngle = 0;
    }
    applyInitialWingAngles();
}

void scheduleCutsceneWingMove(u16 entry, f32 angle, f32 startTime, f32 endTime) {
    u16 i;

    for (i = 0; i < 16; i++) {
        if (gCutsceneWingMoves[i].active == 0) {
            gCutsceneWingMoves[i].entry = entry;
            gCutsceneWingMoves[i].active = 1;
            gCutsceneWingMoves[i].startTime = startTime;
            gCutsceneWingMoves[i].endTime = endTime;
            gCutsceneWingMoves[i].toAngle = angle - 180.0f;
            return;
        }
    }
}

struct HmtNodeTransform {
    u8 pad00[offsetof(struct meshdef0, flags)];
    u32 flags;   /* 0x4C */
    Vec3f pivot; /* 0x50 */
    Vec3f scale; /* 0x5C */
    Vec4f rot;   /* 0x68 */
    Vec3f pos;   /* 0x78 */
};

void rotateWingNodes(u8 *nodeA, u8 *nodeB, s32 xformA, s32 xformB, f32 angle) {
    f32 (*mtx)[3];
    struct HmtNodeTransform *node;
    u16 i;

    if (nodeA == NULL || nodeB == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        mtx = (i == 0) ? ((struct meshdef0_inner *)nodeA)->mtx : ((struct meshdef0_inner *)nodeB)->mtx;
        node = (i != 0) ? (struct HmtNodeTransform *)xformB : (struct HmtNodeTransform *)xformA;
        setMat34Identity(mtx);
        if (node->flags & 1) {
            translateMat34(mtx, -node->pivot[0], -node->pivot[1], -node->pivot[2]);
        }
        if (node->flags & 2) {
            applyScaleToMat3x4(mtx, node->scale[0], node->scale[1], node->scale[2]);
        }
        if (node->flags & 4) {
            rotateMat34ByQuat(mtx, node->rot);
        }
        rotateMat34Z(mtx, (i == 0) ? angle : -angle);
        if ((node->flags & 9) == 9) {
            translateMat34(mtx, node->pos[0] + node->pivot[0], node->pos[1] + node->pivot[1], node->pos[2] + node->pivot[2]);
        } else if ((node->flags & 9) == 8) {
            translateMat34(mtx, node->pos[0], node->pos[1], node->pos[2]);
        } else if (node->flags & 1) {
            translateMat34(mtx, node->pivot[0], node->pivot[1], node->pivot[2]);
        }
    }
}

void updateCutsceneEntryEmitters(struct cuts_file_constant *cutscene, f32 dt UNUSED) {
    Vec3f offset;
    Vec3f pos;
    u32 emitter;
    u16 slot;
    u32 i;

    for (i = 0; i < cutscene->entryCount; i++) {
        slot = gCutsceneEntries[i].emitterSlot;
        if (slot == 0xFFFF) continue;
        emitter = getNextNpcIndexInChain(slot);
        if (emitter != 0xFFFF) {
            offset[0] =  0.0f;
            offset[1] = -0.1f;
            offset[2] = -0.4f;
            transformVec3ByMat34(gCutsceneEntries[i].worldMatrix, offset, pos);
            setEmitterPosition(emitter, pos);
        } else {
            destroyNpcSlotChain(slot);
            gCutsceneEntries[i].emitterSlot = emitter;
        }
    }
}
// TODO(revisit): matching tricks, approved by the owner 2026-12-12 (union-constructor clobbers on `none`, always-false NULL check on `base`, index copy `i`); see the report.
typedef union { u32 w; } EmitterSlotNone;
void destroyCutsceneEntryEmitter(u8 entry) {
    u32 i = entry;
    u16 slot;
    u16 emitter;
    EmitterSlotNone none;
    struct CutsceneEntry *base;

    none.w = 0xFFFF;
    base = gCutsceneEntries;
    slot = base[i].emitterSlot;
    if (slot != none.w) {
        if (base == NULL) {
            emitter = 0;
        }
        emitter = getNextNpcIndexInChain(slot);
        if (emitter != none.w) {
            destroyNpcSlotByIndexU16(emitter);
        }
        destroyNpcSlotChain(slot);
        gCutsceneEntries[i].emitterSlot = none.w;
        none = (EmitterSlotNone){ 0 };
        none = (EmitterSlotNone){ 0 };
    }
}

void clearCutsceneEffectSlots(void) {
    u32 i;

    for (i = 0; i < 0x40; i++) {
        gCutsceneEffectSlots[i].type = 0;
    }
}

void insertCutsceneEffectSlot(struct CutsceneEffectSlot *slot) {
    u32 i;

    for (i = 0; i < 0x40; i++) {
        if (gCutsceneEffectSlots[i].type == 0) {
            zmemcpy(&gCutsceneEffectSlots[i], slot, sizeof(struct CutsceneEffectSlot));
            break;
        }
    }
}

u16 lookupCutsceneIdMapping(s32 songId) {
    u16 i;
    u16 ret = 0xFFFF;

    for (i = 0; i < 0x5E; i++) {
        if (gCutsceneIdMappingTable[i].songId == songId) {
            ret = gCutsceneIdMappingTable[i].groupId;
            break;
        }
    }
    return ret;
}

void destroyAllNpcsInSlotChain(s32 category) {
    struct findActiveNpcInSlotChain_arg1 iter;
    u16 idx;

    while ((idx = findActiveNpcInSlotChain(gNpcCategoryHeads[category], &iter)) != 0xFFFF) {
        destroyNpcSlotByIndex(idx);
    }
}

extern char strCutYwngPath[];
extern char strCutYwng[];

void loadYwingCockpit(u8 level, u8 type) {
    u8 *m;
    gCutsceneYwingCockpit = 0;
    if (((level == 4) && (type == 1)) || ((level == 7) && (type == 0))) {
        load_hmt_and_hob(strCutYwngPath, NULL, 1, 0x10000);
        m = (u8 *)instantiateHobObjectByName(strCutYwng);
        gCutsceneYwingCockpit = m;
    }
}

f32 sinf(f32);

void placeYwingCockpit(Vec3f cameraPos, Vec4f cameraRot) {
    f32 (*mtx)[3];

    if (gCutsceneYwingCockpit != NULL) {
        mtx = ((struct MeshInstance *)gCutsceneYwingCockpit)->meshdef0[0].mtx;
        buildScaleMat34(mtx, 0.1f, 0.1f, 0.1f);
        rotateMat34Z(mtx, sinf(gCutsceneTime * 1.2f) * 4.0f);
        rotateMat34X(mtx, sinf(gCutsceneTime * 2.0f) * 1.5f);
        translateMat34(mtx, 0.0f, 0.089999996f, 0.49f);
        rotateMat34ByQuat(mtx, cameraRot);
        translateMat34(mtx, cameraPos[0], cameraPos[1], cameraPos[2]);
    }
}

void cinematicShutdownAudioAndAssets(void) {
    finalizeCurrentSpeechBuffer();
    teardownLevelTerrain(); 
}

s32 bytesDiffer(u8 *a, u8 *b, u32 n) {
    u16 i;

    for (i = 0; i < n; ++i) {
        if (a[i] != b[i]) return 1;
    }
    return 0;
}

struct KeywordHolder {
    u8 pad00[offsetof(struct object_entry, offs.hdr.namedEntryTables[2])];
    u8 *keywords; /* 0x30: entries of {name[6], ?, priority} each followed by priority * 0x24 bytes */
};

s32 matchKeywordWithPriority(struct KeywordHolder **hob, u8 *keyword, s32 priority) {
    u8 *p;
    s32 i;

    p = (*hob)->keywords;
    while (*p != 0) {
        for (i = 0; i < 6; i++) {
            if (p[i] != keyword[i] || p[i] == 0) {
                break;
            }
        }
        if (p[i] == keyword[i] && p[i] == 0) {
            return priority < p[7];
        }
        p = p + p[7] * 0x24 + 8;
    }
    return 0;
}

f32 cinematicComputeDt(void) {
    struct timeSnapshotFiller_arg0 time;
    f32 phase;
    f32 dt;
    f32 unused UNUSED;

    timeSnapshotFiller(&time);
    dt = time.frameDeltaSec;
    gFrameCounter += 1;
    phase = floatModulo(dt, time.viPeriodSec);
    if (phase > 0.0f) {
        if ((phase / time.viPeriodSec) < 0.5f) {
            dt -= phase;
        } else {
            dt = (dt + time.viPeriodSec) - phase;
        }
    }
    if (dt <= 0.0f) {
        dt = 0.016666668f;
    }
    return rs64_screen_step(dt);
}

struct CinematicBackdropElem {
    u8 pad00[offsetof(struct ui_element_mk2, rgba.a)];
    u8 alpha; /* 0x2F: the ui element's rgba.a */
};

struct CinematicBackdropView {
    u8 pad00[0xC];
    struct CinematicBackdropElem *elem; /* 0x0C: as CinematicBackdrop.elem */
};

struct CinematicViewport {
    void *pad00[4];
    s32 width;  /* 0x10 */
    s32 height; /* 0x14 */
};

struct CinematicBackdropView *createSolidBackdrop(s16, s16);

void startCutsceneFadeOut(struct UiLookupTable *overlayList, struct CinematicViewport *viewport, f32 fadeTime) {
    struct CinematicBackdropView *fade;
    struct ui_element_mk2 *elem;

    if (gCutsceneFadeOverlay == NULL) {
        gCutsceneFadeHoldFrames = 0;
        gCutsceneFadeRate = fadeTime * 30.0f;
        fade = createSolidBackdrop(0x40, 0x10);
        elem = (struct ui_element_mk2 *)fade->elem;
        elem->width_scale = viewport->width * 0.015625f;
        elem->height_scale = viewport->height * 0.0625f;
        gCutsceneFadeOverlay = fade;
        elem->xpos = -(viewport->width * 0.5f);
        elem->ypos = -(viewport->height * 0.5f);
        elem->flags |= 0x02400003;
        elem->zero = -100.0f;
        rs64_widescreen_stretch_set(elem, 1);
        insertLookupEntry(overlayList, elem, 0);
        setLookupEntryActive(overlayList, elem, 1);
    }
    if (!(gBootConfig.memoryConfig.flags & 0x80)) {
        requestViFlagsClear(8);
    }
}

s32 isCutsceneFadeOutStarted(void) {
    return gCutsceneFadeOverlay != 0;
}

s32 advanceCutsceneFadeOut(void *overlayList UNUSED, void *ctx UNUSED, f32 dt) {
    f32 value;

    if (gCutsceneFadeOverlay != NULL) {
        value = (gCutsceneFadeRate * dt) + gCutsceneFadeOverlay->elem->alpha;
        if (value > 255.0f) {
            gCutsceneFadeOverlay->elem->alpha = 0xFF;
            if (++gCutsceneFadeHoldFrames >= 7) {
                return 1;
            }
        } else {
            gCutsceneFadeOverlay->elem->alpha = value;
        }
    }
    return 0;
}

void removeCutsceneFadeOut(struct UiLookupTable *overlayList, void *ctx UNUSED) {
    if (gCutsceneFadeOverlay != NULL) {
        rs64_widescreen_stretch_set(gCutsceneFadeOverlay->elem, 0);
        removeLookupTableEntry(overlayList, (struct ui_element_mk2 *)gCutsceneFadeOverlay->elem);
        gCutsceneFadeOverlay = NULL;
        if (!(gBootConfig.memoryConfig.flags & 0x80)) {
            requestViFlagsSet(8);
        }
    }
}

void *getBackdropElement(struct CinematicBackdropView *backdrop) {
    return backdrop->elem;
}

f32 getCutsceneFadeVolume(void) {
    f32 ratio = 1.0f;

    if (gCutsceneFadeOverlay != NULL) {
        ratio -= gCutsceneFadeOverlay->elem->alpha / 255.0f;
    }
    return ratio;
}

INCLUDE_ASM("asm/nonmatchings/cinematic_overlay/cutscene_player", fake_func_800AF6A8);
