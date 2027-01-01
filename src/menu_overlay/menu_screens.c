// The front-end screens: the start-up legal screen (runLegalScreen), the main menu with its accounts, biographies,
// controller, sound, passcode and Elite Rogues sub-screens (runMainMenu), the mission results screen
// (runMissionResultsScreen), the Concert Hall (runConcertHallScreen) and the credits (runCreditsScreen).
// gCurrentMenuData (struct MenuView) holds the rows of the current menu; gMenuSaveSlots (struct MenuSaveSlot) the three
// account slots of the save carousel; gLetterWheel (struct LetterWheel) the 29-letter wheel for names and passcodes.
// The 3D props (R logo, helmet, controller, medal) are linked into gMenuCameraSetup's render list each frame.
#include "common.h"

#include "cheat_codes.h"
#include "game_settings.h"

#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "npc_common.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"

#include "main/main_heap.h"
#include "main/service_workers.h"
#include "main/string_utils.h"
#include "compiler/gcc/string.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/text_files.h"
#include "main/font_and_player_anim.h"
#include "main/lookup_tables_asset_load.h"
#include "main/audio_listener_snd_load.h"
#include "main/controller_input.h"
#include "main/game_settings_save.h"
#include "menu_overlay/medals_and_rank.h"
#include "mission_state.h"
#include "main/musyx_synth.h"
#include "main/cheat_codes_crc.h"
#include "menu_overlay/format_text_elements.h"
#include "menu_overlay/menu_screens.h"
#include "main/random_numbers.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "menu_overlay/menu_voice_lines.h"
#include "main/display_list_builder.h"
#include "main/speech_playback.h"
#include "main/npc_spawn_groups.h"
#include "main/animation_phase_pools.h"
#include "main/matrix_frame_math.h"
#include "main/model_projection_helpers.h"
#include "main/resource_tracking.h"
#include "main/snd_file_parsing.h"
#include "main/song_sequencer.h"
#include "main/controller_si_polling.h"
#include "menu_overlay/menu_init_and_unlocks.h"
#include "main/video_scheduler.h"
#include "main/debris_npcs.h"
#include "save.h"
#include "PR/ultratypes.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "main/main_game_loop.h"
#include "main/data_9E9D0.h"
#include "echo_config.h"

extern char strMenuControllerHob[];
extern char strMenuController[];
extern char strMenuHelmetHob[];
extern char strMenuHelmet[];
extern char strMenuLayer0[];

struct MenuViewPos {
    s16 x;
    s16 y;
};

struct MenuView {
    char *title;
    u8 menuId;
    u8 backMenu;
    u8 pad06[2];
    char *text[8];
    u8 kind[8];
    struct MenuViewPos pos[9];
    f32 scale[8];
    u32 entry[8];
    u8 cursor;
    u8 count;
    s16 baseY; // setupMenuData stores negative values (li -35); its two lhu reads cast to u16
    u16 activeRows;
    u8 pad9A[2];
    f32 shadowOffset;
    f32 highlightPhase;
    f32 titleFade;
    u8 padA8[4];
    char *pendingTitle;
    f32 animX[8];
    f32 animY[8];
    f32 titleX;
    f32 titleY;
}; // size 0xF8

struct SettingsMenuEntry {
    u16 offTextId;
    u16 onTextId;
    u8 useGlobalFlags;
    u8 pad5;
    u16 bit;
    u16 group;
    u8 padA;
    u8 page;
}; // size 0xC

s32 cycleAccountLabelText(struct MenuView *);
void layoutMenuRowTexts(struct MenuView *, u32, u8);

f32 sinf(f32);
f32 cosf(f32);

extern char strMenuLayerFmt[];

void setupConfirmPromptRows(struct MenuView *, u16, u8);

struct MenuSaveSlot {
    struct TextureContext *image;
    s16 screenX;
    s16 screenY;
    f32 scale;
    struct account_data *account;
    char name[4]; // account name, 3 chars + NUL
    u8 rank;
    u8 isEmpty;
    u8 imageReady;
    u8 pad17;
    f32 imageFade;
    f32 alpha;
    u8 imageRequest;
    char pendingImage[0x20];
    u8 imageState;
    u8 pad42[2];
    f32 logoSpin;
};

struct AccountNameBytes {
    u8 a;
    u8 b;
    u8 c;
    u8 d;
};

struct MenuCameraSetup {
    void *scene;
    void *lights;
    struct ui_element_mk2 *late;
    struct ui_element_mk2 *early;
    s32 width;
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;
    f32 nearPlane;
    f32 farPlane;
    Mat4x3 mtx;
};

struct MenuDashString {
    char c[9];
}; // "--------", copied by value

struct LetterWheelFace {
    s32 flags;
    s32 layout;
    s32 material;
    s16 vert0;
    s16 vert1;
    s16 vert2;
    s16 vert3;
    u8 pad14[4];
    s16 texT1;
    s16 texS1;
    s16 texT2;
    s16 texS2;
    s16 texT3;
    s16 texS3;
    struct rgba color0;
    struct rgba color1;
    struct rgba color2;
    struct rgba color3;
    s16 normalIndex;
    u8 pad36[2];
}; // size 0x38

struct LetterWheelLink {
    struct LetterWheelLink *next;
    struct LetterWheelLink *prev;
};

struct LetterWheel {
    struct LetterWheelLink link;         /* 0x0000 */
    struct meshdef0 *parent0;
    struct meshdef0 *firstChild0;
    struct meshdef1 *mesh0;        /* 0x0010 */
    f32 twoFloats0[2];
    Mat4x3 mat0;                       /* 0x001C */
    struct LetterWheelLink link2;        /* 0x004C */
    struct meshdef0 *parent1;
    struct meshdef0 *firstChild1;
    struct meshdef1 *mesh1;        /* 0x005C */
    f32 twoFloats1[2];
    Mat4x3 mat1;                       /* 0x0068 */
    struct meshdef1 meshA;         /* 0x0098 */
    struct meshdef1 meshB;         /* 0x00F4 */
    struct facegroup groupA;       /* 0x0150 */
    struct facegroup groupB;       /* 0x0160 */
    struct LetterWheelFace front[29];    /* 0x0170 */
    struct LetterWheelFace back[29];     /* 0x07C8 */
    Vec3f verts[116];                  /* 0x0E20 */
    Vec3f normals[29];                 /* 0x1390 */
    f32 rollVel;                       /* 0x14EC */
    f32 angle;                         /* 0x14F0 */
    f32 timer;                         /* 0x14F4 */
    f32 height;                        /* 0x14F8 */
    f32 pitch;                         /* 0x14FC */
    u8 slot;                           /* 0x1500 */
    u8 pad1501[3];
}; // size 0x1504

struct ControllerLabelFace {
    s32 flags;
    s32 layout;
    s32 material;
    s16 vert[4];
    u8 pad14[0x10];
    struct rgba color[4];
}; // size 0x34

struct ControllerLabel {
    char text[0x20];
    f32 startX, startY;
    f32 endX, endY;
    f32 textX, textY;
    struct meshdef0_inner node;
    struct meshdef1 mesh;
    struct facegroup group;
    struct ControllerLabelFace faces[2];
    f32 verts[8][3];
};

struct ScreenWipeQuad {
    s32 flags;
    s32 layout;
    s32 material;
    s16 vert0, vert1, vert2, vert3, texT0, texS0, texT1, texS1, texT2, texS2, texT3, texS3;
    struct rgba color0, color1, color2, color3;
};

struct ScreenWipeVec3 {
    f32 x;
    f32 y;
    f32 z;
};

struct ScreenWipeMeshBlob {
    s16 count;
    struct meshdef0_inner node;
    struct meshdef1 mesh;
    struct facegroup group;
    struct ScreenWipeQuad quads[0x30];
    struct ScreenWipeVec3 verts[0xC0];
};

struct ScreenWipeHandle {
    f32 progress;
    void *oldImage;
    void *newImage;
    u8 direction;
    u8 padD[3];
    s32 lastColumn;
    struct ScreenWipeMeshBlob *mesh;
};

struct ScreenWipe;

struct MciLink {
    s32 next;
    s32 prev;
};


struct ScreenWipeState;
struct EliteRoguesState;
struct EliteRogueData;

struct EliteRoguesState {
    u8 state;  /* 0x00 */
    s8 start;  /* 0x01 first table entry on the page (0 or 5) */
    s8 dir;    /* 0x02 page step, 1 or -1 */
    u8 pad03;
    f32 timer; /* 0x04 */
    f32 x[20]; /* 0x08 */
    f32 y[20]; /* 0x58 */
};

struct MenuListNode {
    struct MenuListNode *next; /* 0x00 */
    struct MenuListNode *prev; /* 0x04 */
    struct MenuListNode *parent; /* 0x08 */
    struct MenuListNode *child; /* 0x0C */
    struct meshdef1 *mesh;     /* 0x10 */
    s32 unk14;                 /* 0x14 */
    s32 unk18;                 /* 0x18 */
    Mat4x3 matrix;             /* 0x1C */
};

struct MenuDispatchCtx {
    struct MenuRenderLink **sceneHead; /* 0x00 */
    void **renderLists[4];         /* 0x04 */
    void *clearRects;                 /* 0x14 */
    Mat4x3 cameraFrame;               /* 0x18 */
    struct meshdef1 *rootMesh;        /* 0x48 */
};

struct ControllerLabelLayout {
    f32 textX;
    f32 textY;
    f32 endX;
    f32 endY;
    f32 startX;
    f32 startY;
};

struct ControllerButtonLabelSlot {
    u16 pad0;
    u16 labelSlot;
    s32 buttonMask;
};

struct LetterWheelLight {
    void *next;
    void *prev;
    u8 type;
    u8 pad09[3];
    Vec3f pos;  /* 0x0C */
    Vec3f dir;
    f32 colorR;
    f32 colorG;
    f32 colorB;
    f32 range;
    u8 pad34[0x24];
};

struct MenuLight {
    struct MenuLight *next;
    struct MenuLight *prev;
    u8 type;
    u8 pad09[3];
    u8 pad0C[0xC];
    Vec3f dir;
    Vec3f color;
    u8 pad30[0x28];
};

// A menu light: two light directions, each followed by its colour (setMedalLightColors sets the colours).
struct MenuLightPair {
    struct MenuLight light[2];
};

struct ConcertHallEntry {
    char *name;
    s32 song; // song id, looked up in songBankTable by runConcertHallScreen
};

struct ConcertHallSongBank {
    u16 song;
    u16 bank;
};

struct BackdropCraftAsset {
    char *path;
    char *name;
    f32 scale;
    f32 yoff;
}; // size 0x10

struct EchoConfig gMenuEchoConfigA;
u8 D_menu_overlay_800CE728[8];
struct MenuView gCurrentMenuData;
u8 D_menu_overlay_800CE828[8];
struct MenuView gSavedMenuData;
u8 D_menu_overlay_800CE928[8];
s16 gControllerLabelGlyphIds[0x100];
s16 gControllerLabelGlyphOffsets[0x200];
u8 gEraseConfirmStep;
u8 gEraseConfirmCount;
f32 gEraseConfirmFade;
u8 D_menu_overlay_800CEF38[8];
struct EliteRoguesState gEliteRoguesState;
u8 D_menu_overlay_800CEFE8[8];
struct EchoConfig gMenuEchoConfigC;
u8 D_menu_overlay_800CF018[8];
struct EchoConfig gMenuEchoConfigB;
u8 gMenuKeepBackground;
u8 gBiographyPaging;
u8 gSpeechMuted;
char gControllerSettingsTitle[0x20];
char gConcertHallSongTitle[0x20];
s32 gMenuSongHandle;
f32 gMenuAnimTime;
struct UiLookupTable *gMenuUiElementTable;
struct UiLookupTable *gMenuBackUiElementTable;
struct UiLookupTable *gMenuFrontUiElementTable;
u8 D_menu_overlay_800CF088[8];
struct MenuCameraSetup gMenuCameraSetup;
void *gControllerModel;
struct MenuModelObject *gRogueLogoModels[3];
void *gMedalModel;
void *gHelmetModel;
struct TextureContext *gMenuLogoTexture;
struct TextureContext *gMenuBackgroundImage;
struct TextureContext *gMenuImageLoader;
struct TextureContext *gMenuPilotHeadTexture;
struct TextureContext *gMenuHighlightTexture;
u8 D_menu_overlay_800CF118[8];
struct ui_element gMenuLogoShadow;
s8 gBiographyIndex;
s8 gBiographySlideDir;
struct VoiceLineSequence *gMenuVoiceLine;
struct TypewriterText *gBiographyTypewriter;
struct TextureContext *gBiographyPortrait;
u8 gSaveCarouselSwapped;
s8 gSaveCarouselIndex;
s8 gSelectedSaveSlot;
f32 gSaveCarouselTurn;
f32 gSaveCarouselDir;
f32 gSaveCarouselAlpha;
f32 gLetterWheelFadeIn;
struct MenuRenderLink *gSaveSlotLogoRenderList;
u8 D_menu_overlay_800CF178[8];
struct MenuSaveSlot gMenuSaveSlots[3];
struct LetterWheel *gLetterWheel;
char gEliteRoguesText[0x800];
f32 gEliteRoguesFade;
f32 gEliteRoguesFadeDir;
u8 *gVolumeSlider;
u16 gGoldTmImage;
s16 D_menu_overlay_800CFA6E;
s16 D_menu_overlay_800CFA70;
u8 D_menu_overlay_800CFA78[8];
u16 gMedalNormalCacheIds[64];
f32 D_menu_overlay_800CFB00;
u8 D_menu_overlay_800CFB08[8];
Vec3f gMedalNormalCache[64];
struct RogueLogoWindowNode *gRogueLogoWindowNode;
u8 D_menu_overlay_800CFE18[8];
struct meshdef1 *gMedalLayerMeshes[3];
struct ui_element *gEmblemShadowSprite;
struct ui_element *gMedalShSprite;
struct ui_element *gMissionResultBanner;
struct TextureContext *gEmblemShadowTexture;
u8 gCreditsFinished;
u8 gConcertHallDisplayIndex;
u8 gConcertHallPlayingIndex;
struct MenuDispatchCtx gConcertHallGlowCamera;
struct meshdef1 gConcertHallGlowMesh;
struct MenuListNode gConcertHallGlowNode;
void *gConcertHallGlowListHeads[4];

struct rgba mainMenuBlackColor = { 0x00, 0x00, 0x00, 0xFF };
struct rgba mainMenuGreyColor = { 0xEB, 0xE1, 0xD7, 0xFF };
struct rgba mainMenuWhiteColor = { 0xFF, 0xFF, 0xFF, 0xFF };
struct rgba mainMenuBrightYellowColor = { 0xE1, 0xAF, 0x00, 0xFF };
struct rgba mainMenuDimYellowColor = { 0xA0, 0x7D, 0x00, 0xFF };
struct rgba mainMenuLightBlueColor = { 0x7A, 0xB2, 0xFF, 0xFF };
struct rgba mainMenuDarkBlueColor = { 0x14, 0x4A, 0xA5, 0xFF };
struct rgba mainMenuGreenColor = { 0x4F, 0xD9, 0x26, 0xFF };
struct rgba mainMenuRedColor = { 0xFF, 0x6E, 0x6E, 0xFF };
struct rgba gMissionResultBannerColor = { 0xFF, 0xC8, 0x00, 0xFF };
struct rgba gEliteRoguesHighlightColor = { 0x66, 0xAD, 0xF3, 0x80 };

struct PilotBiography biographies[6] = {
    { 0x5B, 0, "b_wedge", 0x80, 0xE0, 0x3C, 0x1E, 0xFFCE, 0x46, 0x91, 0xAA, { 0x1A5, 0x1A6, 0x1A7, 0x1A8, 0xFFFF, 0x0 } },
    { 0x5C, 0, "b_dack", 0xC0, 0xA0, 0x32, 0x32, 0xFFE7, 0x42, 0xC8, 0x69, { 0x186, 0x187, 0x188, 0xFFFF, 0x0, 0x0 } },
    { 0x5D, 0, "b_hobbie", 0xC0, 0xA0, 0x32, 0x5A, 0xFF88, 0x43, 0xC8, 0x9B, { 0x18C, 0x18D, 0x18E, 0x18F, 0xFFFF, 0x0 } },
    { 0x5E, 0, "b_zev", 0x80, 0xE0, 0x3C, 0x54, 0xFFCE, 0x47, 0x91, 0xE0, { 0x1A9, 0x1AA, 0x1AB, 0xFFFF, 0x0, 0x0 } },
    { 0x5F, 0, "b_janson", 0xC0, 0xA0, 0x32, 0x4B, 0xFFE7, 0x44, 0xC8, 0x91, { 0x190, 0x191, 0x192, 0xFFFF, 0x0, 0x0 } },
    { 0x60, 0, "b_kasan", 0xC0, 0xA0, 0x32, 0x37, 0xFFE7, 0x45, 0xC8, 0x78, { 0x19A, 0x19B, 0x19C, 0xFFFF, 0x0, 0x0 } },
};

struct SettingsMenuEntry gameSettingsMenuEntries[7] = {
    { 0x66, 0x67, 0, 0, 1, 3, 0, 0 },
    { 0x68, 0x69, 0, 0, 0, 3, 0, 0 },
    { 0x6A, 0x6B, 0, 0, 5, 3, 0, 0 },
    { 0x6C, 0x6D, 0, 0, 7, 3, 0, 0 },
    { 0x6E, 0x6F, 1, 0, 0, 3, 0, 0 },
    { 0x78, 0x79, 1, 0, 4, 6, 0, 0 },
    { 0x74, 0x75, 1, 0, 7, 6, 0, 0 },
};

u16 languageTextIds[6] = { 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0 };

u16 gVolumeSampleVoiceLine[2] = { 0x25B, 0xFFFF };

union ControllerSettings *controllerSettingTables[4] = {
    &LukesControllerSettings,
    &WedgesControllerSettings,
    &JansonsControllerSettings,
    &HobbiesControllerSettings,
};

u16 controllerLabelActionOrder[18] = {
    0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF, 0x10, 0x11, 0xFFFF, 0,
};

u16 controllerActionTextIds[18] = {
    0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0, 0, 0x8B, 0x8B, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F, 0x90, 0x91,
};

struct ControllerButtonLabelSlot controllerButtonLabelSlots[14] = {
    { 0, 0, 0x8000 }, { 0, 1, 0x4000 }, { 0, 2, 0x2000 }, { 0, 3, 0x1000 }, { 0, 4, 0x800 },
    { 0, 5, 0x400 },  { 0, 6, 0x200 },  { 0, 7, 0x100 },  { 0, 8, 0x20 },   { 0, 9, 0x10 },
    { 0, 10, 0x8 },   { 0, 11, 0x4 },   { 0, 12, 0x2 },   { 0, 13, 0x1 },
};

struct ControllerLabelLayout controllerLabelLayout[14] = {
    { 128.0f, 250.0f, 0.16f, -0.19f, 1.03f, -0.75f },
    { 96.0f, 300.0f, 0.16f, -0.19f, 0.75f, -1.5f },
    { -182.0f, 300.0f, 0.6f, -0.13f, -0.6563f, 0.25f },
    { -214.0f, 250.0f, 0.6f, 0.0f, 0.0f, -1.5f },
    { -214.0f, 55.0f, 1.42f, 0.11f, -1.2187f, -2.375f },
    { -214.0f, 145.0f, 1.25f, -0.1f, -1.2187f, -1.25f },
    { -214.0f, 80.0f, 1.42f, 0.11f, -1.453f, -1.8125f },
    { -214.0f, 120.0f, 1.19f, 0.16f, -0.984f, -1.8225f },
    { -182.0f, 0.0f, 0.8f, 0.4f, -1.218f, -3.75f },
    { 96.0f, 0.0f, -0.05f, 0.1f, 1.218f, -3.75f },
    { 128.0f, 50.0f, -0.05f, 0.05f, 1.359f, -2.68f },
    { 128.0f, 140.0f, -0.05f, 0.05f, 1.359f, -1.5f },
    { 128.0f, 75.0f, -0.05f, 0.05f, 1.125f, -2.0628f },
    { 128.0f, 115.0f, -0.05f, 0.05f, 1.5937f, -2.0628f },
};

u8 *letterWheelChars = (u8 *)"ABCDEFGHIJKLMNOPQRSTUVWXYZ!?&";

struct LetterWheelLight gLetterWheelLight = {
    NULL, NULL, 2, { 0 }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 1.0f, 0.95f, 0.9f, 0.0f,
};

f32 gAccountTransitionTimer = 0.0f;
s32 gErasedSlotFade = 0;
s8 gEraseRowsRestored = 0;
s8 gAccountErased = 0;
s8 gEraseConfirmShown = 0;
s8 gErasedSlotStep = 0;

struct MenuLightPair gRogueLogoLight = {
    {
        { &gRogueLogoLight.light[1], NULL, 1, { 0 }, { 0 }, { 0.0f, 0.0f, 1.0f }, { 0.25f, 0.25f, 0.25f } },
        { NULL, &gRogueLogoLight.light[0], 1, { 0 }, { 0 }, { -0.5f, 0.5f, 4.0f }, { 1.0f, 1.0f, 1.0f } },
    },
};

u16 gVolumeSampleVoiceClips[4] = { 0x2D, 0x25D, 0x42, 0x9B };

struct MenuLightPair gMedalLight = {
    {
        { &gMedalLight.light[1], NULL, 1, { 0 }, { 0 }, { 0.0f, 0.0f, 1.0f }, { 0.5f, 0.5f, 0.5f } },
        { NULL, &gMedalLight.light[0], 1, { 0 }, { 0 }, { -0.5f, 0.5f, 4.0f }, { 2.0f, 1.5f, 1.0f } },
    },
};

u16 missionResultTextIds[4] = { 0xD9, 0xD8, 0xD8, 0xDA };

char *legalScreenLines[2][10] = {
    {
            "STAR WARS%: ROGUE SQUADRON^",
            "$ LucasArts Entertainment Company LLC.\n",
            "$ Lucasfilm Ltd. & ^ All rights reserved.\n",
            "Used under authorization.",
            "The LucasArts logo is a registered trademark of Lucasfilm Ltd.,\n",
            "used under authorization.\n",
            "The Factor 5 logo is a trademark of Factor 5.",
            "Presented in MOsys     Surround",
            "FX",
            "Expansion Pak enhanced",
    },
    {
            "STAR WARS^: ROGUE SQUADRON^",
            "$ LucasArts Entertainment Company LLC.\n",
            "$ Lucasfilm Ltd. & ^ All rights reserved.\n",
            "Used under authorization.",
            "The LucasArts logo is a trademark of Lucasfilm Ltd.,\n",
            "used under authorization.\n",
            "The Factor 5 logo is a trademark of Factor 5.",
            "Presented in MOsys     Surround",
            "FX",
            "Expansion Pak enhanced",
    },
};

OSId gSongLoadWorkerId = -1;

struct ConcertHallEntry concertHallSongs[62] = {
    { "ROGUE TITLE", 1 },
    { "LOGOS", 0 },
    { "STAR WARS TITLE", 2 },
    { "THE BRIEFING ROOM", 5 },
    { "THE HANGAR", 3 },
    { "MAY THE FORCE BE WITH YOU", 4 },
    { "TATOOINE WASTELANDS", 6 },
    { "PROBE DROIDS!", 9 },
    { "LUKE SKYWALKER", 7 },
    { "SILENCE", 45 },
    { "TIE FIGHTER ATTACK", 47 },
    { "BARKHESH CARGO DELIVERY", 12 },
    { "WHERE IS THE SHIP?", 13 },
    { "UP AND AWAY", 14 },
    { "CRIX MADINE", 15 },
    { "SAVE THE CITY", 46 },
    { "INTO THE TRAP 1", 17 },
    { "INTO THE TRAP 2", 19 },
    { "SHADOWS OVER JADE MOON", 21 },
    { "HELP ME OUT", 48 },
    { "KASAN MOOR THEME", 91 },
    { "WALKER FACTORY", 24 },
    { "HIT & RUN", 51 },
    { "ASSAULT RUN", 26 },
    { "BOMBER MISSION", 49 },
    { "WEDGE'S RESCUE", 28 },
    { "SUSPENSE", 44 },
    { "CITY IN THE CLOUDS", 30 },
    { "MISSION AHEAD - SEQ", 81 },
    { "TALORAAN SKY - SEQ", 82 },
    { "STANDING BY - SEQ", 83 },
    { "UPCOMING - SEQ", 84 },
    { "SPEEDER ATTACK - SEQ", 85 },
    { "THE DARK - SEQ", 86 },
    { "TATOOINE MORNING - SEQ", 87 },
    { "THE FUTURE - SEQ", 88 },
    { "SNOWSPEEDER THEME", 31 },
    { "AIR / GROUND BATTLE", 52 },
    { "VOLCANO BATTLE", 11 },
    { "SAVE THE BACTA", 34 },
    { "IMPERIAL MARCH", 95 },
    { "THE WORLD DEVASTATOR", 76 },
    { "ROGUE THEME - REPRISE", 36 },
    { "FIGHT FOR THE GALAXY", 50 },
    { "THE TRENCH RUN", 41 },
    { "SNOW BATTLE - REMIX", 43 },
    { "BLAST IT!", 52 },
    { "STAR WARS - JINGLE", 53 },
    { "GAME OVER - JINGLE", 54 },
    { "THE LOST LIFE - JINGLE", 55 },
    { "ALL CLEAR - JINGLE", 56 },
    { "BAD NEWS - JINGLE", 57 },
    { "PRISONER SAVED - JINGLE", 58 },
    { "ROGUE - JINGLE", 59 },
    { "A NEW THREAT 1", 89 },
    { "A NEW THREAT 2", 60 },
    { "MISSION SUCCESSFUL", 80 },
    { "BEGGAR'S CANYON RACE", 37 },
    { "SANDCRAWLER SHORTCUT", 39 },
    { "FINALE / CELEBRATION", 93 },
    { "CREDITS", 94 },
    { "", 0 },
};

struct ConcertHallSongBank songBankTable[94] = {
    { 0x5C, 0x1F },
    { 0x61, 0x23 },
    { 0x35, 0x1D },
    { 0x30, 0x18 },
    { 0x2E, 0x17 },
    { 0x2D, 0x16 },
    { 0x2C, 0x15 },
    { 0x21, 0x0F },
    { 0x20, 0x0F },
    { 0x19, 0x0A },
    { 0x18, 0x0A },
    { 0x16, 0x09 },
    { 0x15, 0x09 },
    { 0x0E, 0x06 },
    { 0x0D, 0x06 },
    { 0x0C, 0x05 },
    { 0x0B, 0x05 },
    { 0x07, 0x04 },
    { 0x06, 0x04 },
    { 0x05, 0x03 },
    { 0x04, 0x03 },
    { 0x03, 0x03 },
    { 0x02, 0x02 },
    { 0x00, 0x00 },
    { 0x23, 0x10 },
    { 0x22, 0x10 },
    { 0x12, 0x08 },
    { 0x11, 0x08 },
    { 0x10, 0x07 },
    { 0x0F, 0x07 },
    { 0x37, 0x1D },
    { 0x36, 0x1D },
    { 0x2F, 0x17 },
    { 0x24, 0x11 },
    { 0x1D, 0x0C },
    { 0x1C, 0x0C },
    { 0x14, 0x08 },
    { 0x13, 0x08 },
    { 0x0A, 0x04 },
    { 0x09, 0x04 },
    { 0x08, 0x04 },
    { 0x4C, 0x1E },
    { 0x43, 0x1E },
    { 0x42, 0x1E },
    { 0x40, 0x1E },
    { 0x3F, 0x1E },
    { 0x3E, 0x1E },
    { 0x5A, 0x1E },
    { 0x59, 0x1E },
    { 0x58, 0x1E },
    { 0x57, 0x1E },
    { 0x56, 0x1E },
    { 0x55, 0x1E },
    { 0x54, 0x1E },
    { 0x53, 0x1E },
    { 0x52, 0x1E },
    { 0x51, 0x1E },
    { 0x50, 0x1E },
    { 0x4F, 0x1E },
    { 0x4E, 0x1E },
    { 0x4D, 0x1E },
    { 0x4B, 0x1E },
    { 0x4A, 0x1E },
    { 0x49, 0x1E },
    { 0x48, 0x1E },
    { 0x47, 0x1E },
    { 0x46, 0x1E },
    { 0x45, 0x1E },
    { 0x44, 0x1E },
    { 0x41, 0x1E },
    { 0x3D, 0x1E },
    { 0x5B, 0x1E },
    { 0x5D, 0x20 },
    { 0x60, 0x22 },
    { 0x5F, 0x21 },
    { 0x5E, 0x20 },
    { 0x1E, 0x0D },
    { 0x25, 0x12 },
    { 0x27, 0x12 },
    { 0x01, 0x01 },
    { 0x33, 0x1B },
    { 0x32, 0x1A },
    { 0x34, 0x1C },
    { 0x31, 0x19 },
    { 0x1A, 0x0B },
    { 0x1B, 0x0B },
    { 0x1F, 0x0E },
    { 0x29, 0x13 },
    { 0x2B, 0x14 },
    { 0x38, 0x1D },
    { 0x39, 0x1D },
    { 0x3A, 0x1D },
    { 0x3B, 0x1D },
    { 0x3C, 0x1D },
};

struct BackdropCraftAsset concertHallBackdropCrafts[18] = {
    { "pl_crafts/snowspeeder", "snowspeeder", 1.5f, 0.0f },
    { "pl_crafts/vwing", "vwing", 1.2f, 0.0f },
    { "imp_stuff/wskimmer", "waveskimmer", 0.3f, 1.5f },
    { "pl_crafts/falcon", "falcon", 0.5f, 0.0f },
    { "reb_stuff/r_combat", "r_combat", 0.6f, 1.0f },
    { "pl_crafts/t16", "t16", 0.6f, 0.0f },
    { "reb_stuff/r_transp", "reb_transport", 0.5f, 1.0f },
    { "pl_crafts/awing", "awing", 1.3f, 0.0f },
    { "imp_stuff/raptor", "raptor", 1.2f, 0.0f },
    { "imp_stuff/tie_d", "tie_d", 1.0f, 0.0f },
    { "pl_crafts/xwing", "xwing", 1.0f, 0.0f },
    { "imp_stuff/assboat", "assault_boat", 1.2f, 1.0f },
    { "imp_stuff/tieinter", "tie_inter", 1.0f, 0.0f },
    { "imp_stuff/prbdroid", "probe_droid", 1.2f, 0.0f },
    { "pl_crafts/ywing", "ywing", 0.9f, 0.0f },
    { "imp_stuff/shuttle", "imp_shuttle", 1.2f, 0.0f },
    { "gnrc_stuff/cloudcar", "v_tcc_hi", 0.7f, 0.0f },
    { "imp_stuff/tiefighter", "tie_fighter", 1.0f, 0.0f },
};

u32 D_menu_overlay_800CD2A4[3] = { 0x46001000, 0xE4400004, 0x8FC20068 };

void updateMenuPerFrame(struct MenuView *, f32, f32, u8, u8);
u8 updateLetterWheel(void **, struct LetterWheel *, u8, f32, f32, u8, u16, u8);
struct MenuView *setupMenuData(u8, u8, u8);
void setAccountScreenAlpha(f32, u8, u8, u8, u8);
void updateVolumeSlider(struct UiLookupTable *, f32, f32, s32);
void refreshSettingToggleTexts(struct MenuView *, u8);
void setPendingMenuTitle(struct MenuView *, char *);
void resetMenuElementInputState(struct MenuView *);
struct EliteRoguesState *resetEliteRoguesState(void);
void resetLetterWheel(struct LetterWheel *, f32, f32);
u16 runEraseAccountConfirm(u8, s32, f32, struct MenuView *, f32, u8);
void buildControllerButtonLabels(struct ControllerLabel *, u8);
void drawTitleTrademarks(struct MenuView *, f32);
void createVolumeSlider(struct UiLookupTable *, u8);
void resetMenuSaveSlots(void);
void readAccountForSelectionScreen(void);
void drawSaveSlotLogos(void *, f32);
void loadControllerModel(struct MenuCameraSetup *);
s32 stepScreenWipe(struct ScreenWipe *, f32);
void initMainMenuGraphics(void);
void startScreenWipe(struct ScreenWipeState *, s32, struct TextureContext *, struct TextureContext *);
struct ControllerLabel *allocControllerLabelLines(void);
void eliteRoguesMenuHandler(struct EliteRogueData *, struct EliteRoguesState *, u8, f32, f32);
void drawControllerLabelLines(void **, struct ControllerLabel *, f32);
void updateSaveCarouselTurn(struct MenuView *, f32);
void crossfadeMenuTitle(struct MenuView *, f32);
void cueMenuScreenAudioA(void);
struct MenuView *saveMenuAndShowConfirmPrompt(struct MenuView *);
void setupAccountSelectRows(struct MenuView *);
void drawControllerModel(void **, f32, f32, f32);
struct LetterWheel *allocLetterWheel(void);
struct ScreenWipeHandle *allocScreenWipe(void);
void applySaveSlotToMissionState(u8);
void initIdleDemoTimersAndSave(void);
struct VoiceLineSequence *mallocVoiceLineStruct(u16 *, f32, u8);
u8 tickMultiPartVoiceLine(struct VoiceLineSequence *, f32);

static void rs64MenuMilestones(s32 state, u8 menuId, f32 fade) {
    static const char *shown;
    const char *name = NULL;
    u8 ready = 0;

    switch (state) {
    case 4:
        name = "controller_settings";
        ready = fade >= 1.0f;
        break;
    case 6:
        name = "account_select";
        ready = fade >= 1.0f;
        break;
    case 7:
        name = "name_entry";
        ready = gAccountTransitionTimer <= 0.0f;
        break;
    case 8:
        name = "name_confirm";
        ready = gAccountTransitionTimer >= 1.0f;
        break;
    case 0:
    case 5:
        ready = fade >= 1.0f;
        if (menuId == 2) {
            name = "options";
        } else if (menuId == 3) {
            name = "game_settings";
        } else if (menuId == 6) {
            name = "sound_settings";
        } else if (menuId == 8) {
            name = "biographies";
        }
        break;
    }
    if (name != NULL && !ready) {
        return;
    }
    if (name != NULL && name != shown) {
        rs64_milestone(name);
    }
    shown = name;
}

void runMainMenu(u8 port, u8 flags) {
    char buf[64];
    struct rgba from;
    struct rgba color;
    u8 msg0;
    u8 msg1;
    u8 newGame;
    u8 bioBack;
    u8 titleIn;
    u8 done;
    u8 ctrlTitle;
    u8 loadSlot;
    u8 bg;
    u8 nameLen;
    u8 wipeStep;
    u8 bioStep;
    u8 bioCmd;
    u8 next;
    u8 delStep;
    u8 nameLen2;
    u8 sfxVol;
    u8 speechVol;
    u8 optItem;
    u8 optStep;
    u8 volStep;
    u8 volSel;
    u8 optSel;
    f32 prevFade;
    f32 thruster;
    f32 wipe;
    f32 volT;
    f32 idle;
    f32 ctrlT;
    f32 ctrlDir;
    f32 nameT;
    f32 loadT;
    f32 bioT;
    f32 demoWait;
    f32 titleFade;
    struct ScreenWipeHandle *preview;
    struct MenuView *saved;
    struct ControllerLabel *ctrl;
    struct EliteRoguesState *elite;
    struct MenuView *view;
    struct ui_element *e;
    struct ui_element *w;
    struct SettingsMenuEntry *ent;
    struct PilotBiography *bio;
    struct MenuSaveSlot *slot;
    u8 *vol;
    char *txt;
    struct EliteRogueData *scores;
    u32 state;
    u8 old;
    u8 c;
    u16 i;
    u32 n;
    s32 keep;
    s32 sel;
    f32 dt;
    f32 fade;
    f32 colorT;
    f32 t;
    f32 y;

    newGame = 0;
    bioBack = 0;
    done = 0;
    loadSlot = 1;
    nameLen = 0;
    wipeStep = 0;
    bioStep = 0;
    bioCmd = 0;
    next = 0;
    delStep = 2;
    nameLen2 = 0;
    sfxVol = 0;
    speechVol = 0;
    optItem = 0;
    optStep = 0;
    volStep = 0;
    volSel = 0;
    optSel = 0;
    saved = NULL;
    elite = NULL;
    initMainMenuGraphics();
    cueMenuScreenAudioA();
    n = 0;
    loadControllerModel(&gMenuCameraSetup);
    resetMenuSaveSlots();
    gLetterWheel = allocLetterWheel();
    thruster = 0.0f;
    prevFade = thruster;
    wipe = thruster;
    colorT = thruster;
    volT = thruster;
    nameT = thruster;
    loadT = thruster;
    bioT = thruster;
    createVolumeSlider(gMenuUiElementTable, 0xF);
    preview = allocScreenWipe();
    ctrl = allocControllerLabelLines();
    bg = (s16)rand() % 7;
    gMenuImageLoader = allocTextureContext(2, 0x40, 0x20, 0);
    gBiographyPortrait = cloneTextureContextLayout(gMenuImageLoader, 0xC0, 0xA0, 0, 0, 0);
    insertLookupEntry(gMenuUiElementTable, getTextureContextUiElement(gBiographyPortrait), 0x14);
    attachDropShadow(gMenuUiElementTable, (struct DropShadowTextureView *)gBiographyPortrait, 8.0f, 0x14);

    slot = gMenuSaveSlots;
    do {
        slot->image = cloneTextureContextLayout(gMenuImageLoader, 0x100, 0xA0, 0, 0x100, 0xA0);
        attachDropShadow(gMenuUiElementTable, (struct DropShadowTextureView *)slot->image, 12.0f, 0x14);
        w = getTextureContextUiElement((struct TextureContext *)slot->image);
        slot++;
        w->flags |= 0x20;
        insertLookupEntry(gMenuUiElementTable, w, 0x14);
    } while (++n < 3);
    gMenuHighlightTexture = loadNamedTextureDescriptor("hilite", 0x80, 0x20, 1);
    insertLookupEntry(gMenuUiElementTable, getTextureContextUiElement(gMenuHighlightTexture), 0x2D);
    strcpy(buf, "title");
    if (flags) {
        sprintf(buf, "back%d", bg + 1);
    }
    gMenuBackgroundImage = loadBackdropTextureContext(buf, 2, 0x40, 0x20, 0, gMainLoopWorkerId);
    setTextureContextPos(gMenuBackgroundImage, -0x100, -0xE0);
    loadLogoAndPilotHead();
    if (!(flags & 0xB)) {
        gMenuSongHandle = sndSeqPlay(1, 1, (struct SNG_file_header *)findLoadedSongFile(1), NULL);
    }
    state = 0;
    view = setupMenuData(state, port, flags);
    gSelectedSaveSlot = 0;
    gSaveCarouselIndex = 0;
    gMenuKeepBackground = 0;
    gBiographyPaging = 0;
    ctrlT = 0.0f;
    fade = ctrlT;
    ctrlTitle = 0;
    titleIn = 0;
    gSpeechMuted = 0;
    demoWait = 30.0f;
    idle = 23.2717f;
    gSaveCarouselTurn = fade;
    gSaveCarouselDir = fade;
    gMenuAnimTime = fade;
    gSaveCarouselAlpha = 1.0f;
    ctrlDir = fade;
    titleFade = fade;
    gEliteRoguesFade = fade;
    gEliteRoguesFadeDir = fade;
    gLetterWheelFadeIn = fade;
    if (flags & 4) {
        state = 0xF;
        elite = resetEliteRoguesState();
        gEliteRoguesFadeDir = 1.0f;
        gEliteRoguesFade = ctrlT;
        resetMenuElementInputState(view);
        setupMenuData(4, port, flags);
        flags &= ~4;
        updateMenuPerFrame(view, ctrlT, ctrlT, 1, 1);
        view->backMenu = 1;
    }
    if (flags & 8) {
        resetMenuElementInputState(view);
        setupMenuData(9, port, flags);
        updateMenuPerFrame(view, ctrlT, ctrlT, 1, 1);
        state = 0;
    }
    for (;;) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gMenuAnimTime += dt * 30.0f;
        rand();
        if (titleIn == 0) {
            titleFade += dt * 3.0f;
            if (titleFade > 1.0f) {
                titleFade = 1.0f;
            }
            e = getTextureContextUiElement(gMenuBackgroundImage);
            e->flags |= 2;
            e->rgba.r = (u32)(titleFade * 255.0f);
            e->rgba.g = (u32)(titleFade * 255.0f);
            e->rgba.b = (u32)(titleFade * 255.0f);
            e->rgba.a = 0xFF;
            if (titleFade == 1.0f) {
                titleIn = 1;
            }
        }
        gSaveSlotLogoRenderList = NULL;
        gMenuCameraSetup.scene = 0;
        gMenuCameraSetup.lights = 0;
        gMenuCameraSetup.late = 0;
        waitForPrevFrameDone();
        frameStartReset();
        gMenuCameraSetup.early = (struct ui_element_mk2 *)getTextureContextUiElement(gMenuBackgroundImage);
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        initRenderStateArrays();
        gMenuCameraSetup.early = 0;
        switch (state) {
        case 0:
            if (view->menuId == 0) {
                idle -= dt;
                if (idle < 0.0f) {
                    flags |= 2;
                    gGameSettings.unlockAndSettingsFlags[1] |= 0x20;
                    rs64_milestone("demo_start");
                    goto startTransition;
                }
            }
            if (flags & 1) {
                demoWait -= dt;
                if (demoWait < 0.0f) {
                    gGameSettings.languageSelect = 0;
                    goto back;
                }
            }
        menu:
            prevFade = fade;
            fade += dt;
            if (fade > 1.0f) {
                fade = 1.0f;
                old = view->cursor;
                if ((getControllerNewButtonsPressed(port) & 0xC00300) && view->kind[view->cursor] == 5) {
                    goto toggle;
                }
                if (getControllerNewButtonsPressed(port) & 0x500500) {
                    do {
                    down:
                        view->cursor++;
                        if (view->cursor == view->count) {
                            view->cursor = 0;
                        }
                        if (gSpeechMuted != 0 && view->kind[view->cursor] == 5) {
                            ent = &gameSettingsMenuEntries[view->entry[view->cursor]];
                            if (ent->useGlobalFlags != 0 && ent->bit == 4) {
                                goto down;
                            }
                        }
                    } while (!((view->activeRows >> view->cursor) & 1) || view->kind[view->cursor] == 0 || view->kind[view->cursor] == 0xD);
                }
                if (getControllerNewButtonsPressed(port) & 0xA00A00) {
                    do {
                    up:
                        view->cursor--;
                        if (view->cursor == 0xFF) {
                            view->cursor = view->count - 1;
                        }
                        if (gSpeechMuted != 0 && view->kind[view->cursor] == 5) {
                            ent = &gameSettingsMenuEntries[view->entry[view->cursor]];
                            if (ent->useGlobalFlags != 0 && ent->bit == 4) {
                                goto up;
                            }
                        }
                    } while (!((view->activeRows >> view->cursor) & 1) || view->kind[view->cursor] == 0 || view->kind[view->cursor] == 0xD);
                }
                if (view->cursor != old) {
                    sndFXStart(0x17, 0x7F, 0x40);
                    view->shadowOffset = 0.0f;
                    view->highlightPhase = 0.5f;
                }
                if (flags & 8) {
                    unsetControllerNewButtonsPressed(port, 0x4000);
                }
                if ((getControllerNewButtonsPressed(port) & 0x4000) && view->backMenu != view->menuId) {
                back:
                    sndFXStart(0x6D, 0x64, 0x40);
                    serializeSettingsToSaveAndPersist();
                    if (view->menuId == 7) {
                        state = 0xE;
                        nameT = 1.0f;
                        break;
                    }
                    state = 0xE;
                    // written out (not goto previous): this copy is cross-jumped away later but its reload sets the t-register rotation
                    next = view->backMenu;
                    goto startTransition;
                } else if (getControllerNewButtonsPressed(port) & 0x9000) {
                    switch (view->kind[view->cursor]) {
                    case 25:
                        sndFXStart(0x6D, 0x64, 0x40);
                        next = view->backMenu;
                        serializeSettingsToSaveAndPersist();
                        goto startTransition;
                    case 30:
                        sndFXStart(0x18, 0x6E, 0x40);
                        rs64_milestone("enhancements");
                        rs64_panel_request_open();
                        break;
                    case 6:
                    case 7:
                    case 8:
                        bioCmd = view->kind[view->cursor];
                        break;
                    case 1:
                        sndFXStart(0x18, 0x6E, 0x40);
                        next = view->entry[view->cursor];
                        if (next == 8) {
                            gBiographySlideDir = -1;
                            gBiographyIndex = 0;
                        }
                    startTransition:
                        if (gMenuKeepBackground == 0) {
                            bg = (bg + (rand() & 3) + 1) % 7;
                        }
                        sprintf(buf, "back%d", bg + 1);
                        if (next == 0) {
                            strcpy(buf, "title");
                        }
                        if (flags & 2) {
                            strcpy(buf, "black");
                        }
                        if (gMenuKeepBackground == 0) {
                            requestBackdropDecode(gMenuImageLoader, buf);
                        }
                        state = 1;
                        break;
                    case 26:
                    demo:
                        sndFXStart(0x18, 0x5F, 0x40);
                        flags |= 2;
                        gGameSettings.unlockAndSettingsFlags[1] |= 0x200;
                        goto startTransition;
                    case 3:
                        if (gMenuSaveSlots[gSelectedSaveSlot].account == 0) {
                            sndFXStart(0x7B, 0x3C, 0x40);
                            state = 7;
                            nameLen = 0;
                            delStep = 0;
                            gAccountTransitionTimer = 1.0f;
                            resetLetterWheel(gLetterWheel, 0.65f, -14.0f);
                            setPendingMenuTitle(view, getGameOrFrontText(0xAA));
                            gLetterWheelFadeIn = 0.0f;
                        } else {
                            sndFXStart(0x18, 0x5F, 0x40);
                            loadSlot = 1;
                            applySaveSlotToMissionState(gSelectedSaveSlot);
                        startGame:
                            loadT = 1.0f;
                            newGame = 1;
                            state = 0xA;
                        }
                        break;
                    case 2:
                    launch:
                        if (!isScreenFadeActive()) {
                            startScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup, 16.0f);
                            state = 3;
                            sndSeqVolume(0, 0x190, gMenuSongHandle, 1);
                        }
                        break;
                    case 5:
                    toggle:
                        {
                            u16 idx = view->entry[view->cursor];
                            struct SettingsMenuEntry *base = gameSettingsMenuEntries;

                            ent = &base[idx];
                        }
                        if (ent->useGlobalFlags == 1) {
                            gGameSettings.unlockAndSettingsFlags[1] ^= 1 << ent->bit;
                        } else {
                            gGameSettings.unlockAndSettingsFlags[port] ^= 1 << ent->bit;
                        }
                        sndFXStart(0x6A, 0x64, 0x40);
                        refreshSettingToggleTexts(view, port);
                        view->shadowOffset = 4.99f;
                        applyVolumeSettingsToMixer();
                        break;
                    case 11:
                        sndFXStart(0x18, 0x5F, 0x40);
                        loadSlot = 0;
                        createAccountProfile((char *)view->text[0], (u8)gSelectedSaveSlot);
                        goto startGame;
                    case 12:
                        sndFXStart(0x19, 0x64, 0x40);
                        gEraseRowsRestored = 0;
                        wipeStep = 1;
                        wipe = 0.0f;
                        *(struct AccountNameBytes *)gMenuSaveSlots[gSelectedSaveSlot].name = *(struct AccountNameBytes *)"---";
                        state = 9;
                        break;
                    case 9:
                        if (gMenuSaveSlots[gSelectedSaveSlot].account != 0) {
                            sndFXStart(0x6A, 0x64, 0x40);
                            setPendingMenuTitle(view, getGameOrFrontText(0xA9));
                            runEraseAccountConfirm(1, state, dt, view, fade, port);
                            state = 0xB;
                        } else {
                            sndFXStart(0x19, 0x64, 0x40);
                        }
                        break;
                    case 14:
                        sndFXStart(0x18, 0x6E, 0x40);
                        optItem = 0;
                        optStep = 0;
                        colorT = 0.0f;
                        optSel = view->cursor;
                        from = getFontTextElement(5, optSel)->rgba;
                        state = 0x10;
                        break;
                    case 15:
                        sndFXStart(0x18, 0x6E, 0x40);
                        optItem = 1;
                        optStep = 0;
                        colorT = 0.0f;
                        optSel = view->cursor;
                        from = getFontTextElement(5, optSel)->rgba;
                        state = 0x10;
                        break;
                    case 18:
                        applyMenuCheatCode(view->text[0]);
                        *(struct MenuDashString *)view->text[0] = *(struct MenuDashString *)"--------";
                        layoutMenuRowTexts(view, 1, 0);
                        nameLen2 = 0;
                        if (gGameSettings.cheatCodeFlags[0] & 0x20) {
                            goto demo;
                        }
                        if (gGameSettings.cheatCodeFlags[0] & 0x200000) {
                            sndFXStart(0x18, 0x5F, 0x40);
                            flags |= 2;
                            goto startTransition;
                        }
                        if (gGameSettings.cheatCodeFlags[0] & 0x02000000) {
                            sndFXStart(0x18, 0x5F, 0x40);
                            flags |= 2;
                            goto startTransition;
                        }
                        break;
                    case 21:
                        sndFXStart(0x6A, 0x64, 0x40);
                        state = 0x11;
                        volSel = 0;
                        volStep = 0;
                        break;
                    case 22:
                        sndFXStart(0x6A, 0x64, 0x40);
                        volSel = 1;
                        state = 0x11;
                        volStep = 0;
                        break;
                    case 23:
                        sndFXStart(0x6A, 0x64, 0x40);
                        volSel = 2;
                        state = 0x11;
                        volStep = 0;
                        break;
                    case 24:
                        sndFXStart(0x18, 0x6E, 0x40);
                        freeTxtFile();
                        gGameSettings.languageSelect = view->entry[view->cursor];
                        loadGameOrFrontTxtFile("front_TXT");
                        if (gGameSettings.languageSelect != 0) {
                            gGameSettings.unlockAndSettingsFlags[1] &= ~0x10;
                        }
                        goto previous;
                    case 16:
                        switch (optItem) {
                        case 0:
                            keep = (u8)gGameSettings.unlockAndSettingsFlags[1];
                            keep &= 0x80;
                            initIdleDemoTimersAndSave();
                            serializeSettingsToSaveAndPersist();
                            if (keep) {
                                gGameSettings.unlockAndSettingsFlags[1] |= 0x80;
                            }
                            applyVolumeSettingsToMixer();
                            break;
                        case 1:
                            resetMixerVolumesAndFlags();
                            serializeSettingsToSaveAndPersist();
                            applyVolumeSettingsToMixer();
                            break;
                        }
                        sndFXStart(0x18, 0x5F, 0x40);
                        optStep = 3;
                        break;
                    case 17:
                        sndFXStart(0x19, 0x64, 0x40);
                        optStep = 3;
                        break;
                    case 19:
                        sndFXStart(0x6D, 0x64, 0x40);
                        nameT = 1.0f;
                        state = 0xE;
                        break;
                    }
                }
            }
            updateMenuPerFrame(view, dt, fade, fade != prevFade, 1);
            break;
        case 1:
            if (fade > 0.0f) {
                fade -= dt;
                if (fade < 0.0f) {
                    fade = 0.0f;
                }
                updateMenuPerFrame(view, dt, fade, 1, 1);
                break;
            }
            if ((u8)pollBackdropDecodeReply(&msg0) || gMenuKeepBackground != 0) {
                startScreenWipe((struct ScreenWipeState *)preview, rand() & 3, gMenuBackgroundImage, gMenuImageLoader);
                if (flags & 2) {
                    sndSeqVolume(0, 0x1F4, gMenuSongHandle, 1);
                }
                state = 2;
            }
            break;
        case 2:
            if ((u8)stepScreenWipe((struct ScreenWipe *)preview, dt) || gMenuKeepBackground != 0) {
                if (flags & 2) {
                    done = 1;
                } else {
                    gMenuKeepBackground = 0;
                    switch (next) {
                    case 0:
                        state = 0;
                        idle = 23.2717f;
                        break;
                    case 5:
                        state = 4;
                        ctrlT = 0.0f;
                        ctrlDir = ctrlT;
                        thruster = ctrlT;
                        buildControllerButtonLabels(ctrl, gGameSettings.controllerSetting);
                        break;
                    case 8:
                        state = 5;
                        bioBack = 0;
                        bioStep = 0;
                        break;
                    case 1:
                        state = 6;
                        readAccountForSelectionScreen();
                        gSaveCarouselTurn = 0.0f;
                        break;
                    case 7:
                        sndFXStart(0x7B, 0x3C, 0x40);
                        state = 0xD;
                        nameLen2 = 0;
                        nameT = 0.0f;
                        resetLetterWheel(gLetterWheel, 0.14f, -2.7f);
                        break;
                    case 4:
                        state = 0xF;
                        elite = resetEliteRoguesState();
                        gEliteRoguesFade = 0.0f;
                        gEliteRoguesFadeDir = 1.0f;
                        break;
                    default:
                        state = 0;
                        break;
                    }
                    resetMenuElementInputState(view);
                    setupMenuData(next, port, flags);
                    fade = 0.0f;
                }
            }
            break;
        case 3:
            fade -= dt;
            if (fade < 0.0f) {
                fade = 0.0f;
                if (stepScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup, dt)) {
                    done = 1;
                }
            }
            updateMenuPerFrame(view, dt, fade, 1, 1);
            break;
        case 4:
            if (ctrlDir != 0.0f) {
                ctrlT += ctrlDir * dt;
                if (ctrlT <= 0.0f) {
                    ctrlT = 0.0f;
                    ctrlDir = 0.0f;
                } else if (ctrlT >= 1.0f) {
                    ctrlDir = ctrlT = 0.0f;
                }
                if (ctrlTitle == 0 && ((ctrlT > 0.5f && ctrlDir > 0.0f) || (ctrlT < 0.5f && ctrlDir < 0.0f))) {
                    getControllerSettingsTitle(gControllerSettingsTitle);
                    view->title = gControllerSettingsTitle;
                    setFontText(5, view->title, 9, (u16)view->pos[8].x - 0x100,
                                               (u16)view->pos[8].y + (view->baseY - 0x48 - view->count * 18));
                    ctrlTitle = 1;
                    view->shadowOffset = 0.0f;
                    buildControllerButtonLabels(ctrl, gGameSettings.controllerSetting);
                }
            }
            if (ctrlDir == 0.0f) {
                if (getControllerNewButtonsPressed(port) & 0x800200) {
                    gGameSettings.controllerSetting = gGameSettings.controllerSetting == 0 ? 3 : gGameSettings.controllerSetting - 1;
                    sndFXStart(0x7B, 0x41, 0x40);
                    ctrlTitle = 0;
                    ctrlT = 1.0f;
                    ctrlDir = -1.0f;
                }
                if (getControllerNewButtonsPressed(port) & 0x400100) {
                    gGameSettings.controllerSetting = gGameSettings.controllerSetting == 3 ? 0 : gGameSettings.controllerSetting + 1;
                    sndFXStart(0x7B, 0x41, 0x40);
                    ctrlTitle = 0;
                    ctrlDir = 1.0f;
                }
            }
            goto menu;
        case 5:
            e = getTextureContextUiElement(gBiographyPortrait);
            updateDropShadow(gMenuUiElementTable, gMenuUiElementTable, (u8 *)gBiographyPortrait, 0.0f);
            updateTypewriterText(gBiographyTypewriter, dt);
            switch (bioStep) {
            case 0:
                e = getTextureContextUiElement(gBiographyPortrait);
                {
                    struct PilotBiography *base = biographies;

                    bio = &base[gBiographyIndex];
                }
                e->texture_count = bio->imageWidth >> 6;
                e->tileRows = bio->imageHeight >> 5;
                gBiographyPortrait->imageWidth = bio->imageWidth;
                gBiographyPortrait->imageHeight = bio->imageHeight;
                copyTextureContextTiles(gBiographyPortrait, gMenuImageLoader, 0);
                bioStep = 1;
                requestBackdropDecode(gBiographyPortrait, biographies[gBiographyIndex].imageName);
                setTextureContextPos(gBiographyPortrait, biographies[gBiographyIndex].imageX + 0xFF00,
                                       biographies[gBiographyIndex].imageY + 0xFF20);
                sndSeqVolume(0x3C, 0x1F4, gMenuSongHandle, 0);
                break;
            case 1:
                if ((u8)pollBackdropDecodeReply(&msg1)) {
                    gMenuVoiceLine = mallocVoiceLineStruct(biographies[gBiographyIndex].voiceLineIds, 0.7f, 0x7D);
                    setTextLayout(0xD, 0, 0x1A1);
                    bioT = 0.0f;
                    startTypewriterText(gBiographyTypewriter, getGameOrFrontText(biographies[gBiographyIndex].bioTextId), 8);
                    setTextLayout(2, 0x200, 0);
                    setLookupEntryActive(gMenuUiElementTable, e, 1);
                    bioStep = 2;
                    e->rgba.a = 0;
                    e->flags |= 3;
                }
                break;
            case 2:
                bioT += dt;
                if (bioT > 1.0f) {
                    bioT = 1.0f;
                }
                e->rgba.a = (u32)(bioT * 255.0f);
                if (bioT == 1.0f) {
                    bioCmd = 0;
                    bioStep = 3;
                    e->flags &= 3;
                }
                break;
            case 3:
                if (getControllerNewButtonsPressed(port) & 0x4000) {
                    bioCmd = 6;
                }
                switch (bioCmd) {
                case 6:
                    bioBack = 1;
                    gBiographyPaging = 0;
                    sndFXStart(0x6D, 0x64, 0x40);
                    goto bioLeave;
                case 8:
                    gMenuKeepBackground = 1;
                    gBiographyPaging = 1;
                    gBiographySlideDir = 2;
                    gBiographyIndex++;
                    sndFXStart(0x18, 0x6E, 0x40);
                    goto bioLeave;
                case 7:
                    gMenuKeepBackground = 1;
                    gBiographyPaging = 1;
                    gBiographySlideDir = 0;
                    gBiographyIndex--;
                    sndFXStart(0x18, 0x6E, 0x40);
                bioLeave:
                    startTypewriterScroll(gBiographyTypewriter);
                    e->flags |= 3;
                    if (gMenuVoiceLine != NULL) {
                        requestVoiceLineFadeOut(gMenuVoiceLine);
                    }
                    bioT = 0.0f;
                    bioStep = 4;
                    bioCmd = 0;
                    break;
                }
                unsetControllerNewButtonsPressed(port, 0x4000);
                goto menu;
            case 4:
                bioT += dt;
                if (bioT > 1.0f) {
                    bioT = 1.0f;
                }
                e->rgba.a = (u32)((1.0f - bioT) * 255.0f);
                if (bioT == 1.0f && isTypewriterIdle(gBiographyTypewriter)) {
                    setLookupEntryActive(gMenuUiElementTable, e, 0);
                    if (bioBack == 0) {
                        goto startTransition;
                    }
                    // written out (not goto previous): this copy is cross-jumped away later but its reload sets the t-register rotation
                    next = view->backMenu;
                    goto startTransition;
                }
                break;
            }
            break;
        case 6:
            updateSaveCarouselTurn(view, dt);
            if (gSaveCarouselDir == 0.0f) {
                if (getControllerNewButtonsPressed(port) & 0x400100) {
                    sndFXStart(0x17, 0x7F, 0x40);
                    gSaveCarouselDir = -1.0f;
                    gSaveCarouselIndex--;
                    gSaveCarouselTurn = 1.0f - dt;
                    if (gSaveCarouselIndex < 0) {
                        gSaveCarouselIndex = 2;
                    }
                    gSaveCarouselSwapped = 0;
                }
                if (getControllerNewButtonsPressed(port) & 0x800200) {
                    sndFXStart(0x17, 0x7F, 0x40);
                    gSaveCarouselDir = 1.0f;
                    gSaveCarouselIndex++;
                    if (gSaveCarouselIndex == 3) {
                        gSaveCarouselIndex = 0;
                    }
                    gSaveCarouselSwapped = 0;
                }
            }
            placeSaveSlotCarousel(quadraticEaseInOut(floatModulo(gSaveCarouselTurn, 1.0f)) / 3.0f + (f32)gSaveCarouselIndex / 3.0f);
            unsetControllerNewButtonsPressed(port, 0xC00300);
            if (gSaveCarouselTurn != 0.0f && gSaveCarouselTurn != 1.0f) {
                unsetControllerNewButtonsPressed(port, 0x9000);
                unsetControllerNewButtonsPressed(port, 0xF00);
                unsetControllerNewButtonsPressed(port, 0xF00000);
            }
            if (gMenuSaveSlots[0].imageReady == 0 || gMenuSaveSlots[1].imageReady == 0 || gMenuSaveSlots[2].imageReady == 0) {
                unsetControllerNewButtonsPressed(port, 0x4000);
            } else if (getControllerNewButtonsPressed(port) & 0x4000) {
                sndFXStart(0x6D, 0x64, 0x40);
                newGame = 0;
                loadT = 1.0f;
                state = 0xA;
                break;
            }
            goto menu;
        case 7:
            if (gAccountTransitionTimer > 0.0f) {
                gAccountTransitionTimer -= dt;
                if (gAccountTransitionTimer < 0.0f) {
                    gAccountTransitionTimer = 0.0f;
                }
            }
            t = (gAccountTransitionTimer < 0.5f) ? 0.5f : gAccountTransitionTimer;
            setAccountScreenAlpha(2.0f * (t - 0.5f), 1, 1, 0, 0);
            e = getTextureContextUiElement((struct TextureContext *)gMenuSaveSlots[gSelectedSaveSlot].image);
            switch (delStep) {
            case 0:
                e->flags |= 1;
                e->rgba.a = (u32)(gAccountTransitionTimer * 255.0f);
                if (gAccountTransitionTimer == 0.0f) {
                    setLookupEntryActive(gMenuUiElementTable, e, 0);
                    delStep = 1;
                    queueSaveSlotImage(gSelectedSaveSlot, "level0");
                }
                break;
            case 1:
                if (gMenuSaveSlots[gSelectedSaveSlot].imageReady != 0 && gMenuSaveSlots[gSelectedSaveSlot].imageFade == 1.0f) {
                    delStep = 2;
                }
                break;
            case 2:
                if (nameLen == 3) {
                    setupConfirmPromptRows(view, 0, 1);
                    updateMenuPerFrame(view, dt, fade, 0, 1);
                    state = 8;
                    setPendingMenuTitle(view, getGameOrFrontText(0xA8));
                }
                break;
            }
            if (gAccountTransitionTimer <= 0.0f) {
                gLetterWheelFadeIn += dt;
                if (gLetterWheelFadeIn > 1.0f) {
                    gLetterWheelFadeIn = 1.0f;
                }
                c = updateLetterWheel((void **)&gMenuCameraSetup, gLetterWheel, port, quadraticEaseInOut(gLetterWheelFadeIn), dt, 1, state, 1);
                if (gLetterWheel->rollVel == 0.0f) {
                    if (getControllerNewButtonsPressed(port) & 0x9000) {
                        if (nameLen < 3) {
                            view->text[0][nameLen++] = letterWheelChars[c];
                            sndFXStart(0x31, 0x50, 0x40);
                            layoutMenuRowTexts(view, 1, 0);
                        } else {
                            sndFXStart(0x19, 0x64, 0x40);
                        }
                    }
                    if (getControllerNewButtonsPressed(port) & 0x4000) {
                        if (nameLen != 0) {
                            sndFXStart(0x7C, 0x7F, 0x40);
                            view->text[0][--nameLen] = '-';
                            layoutMenuRowTexts(view, 1, 0);
                        } else {
                            sndFXStart(0x19, 0x64, 0x40);
                        }
                    }
                }
            }
            break;
        case 8:
            if (gAccountTransitionTimer < 1.0f) {
                gAccountTransitionTimer += dt;
                if (gAccountTransitionTimer > 1.0f) {
                    gAccountTransitionTimer = 1.0f;
                }
                updateLetterWheel((void **)&gMenuCameraSetup, gLetterWheel, port, quadraticEaseInOut(1.0f - gAccountTransitionTimer), dt, 0, state, 0);
                setAccountScreenAlpha(gAccountTransitionTimer, 0, 1, 0, 0);
                break;
            }
            goto menu;
        case 9:
            getTextureContextUiElement((struct TextureContext *)gMenuSaveSlots[gSelectedSaveSlot].image);
            switch (wipeStep) {
            case 1:
                wipe += 2.0f * dt;
                if (wipe > 1.0f) {
                    wipe = 1.0f;
                    queueSaveSlotImage(gSelectedSaveSlot, "empty");
                    wipeStep = 2;
                }
                break;
            case 2:
                if (gMenuSaveSlots[gSelectedSaveSlot].imageReady != 0 && gMenuSaveSlots[gSelectedSaveSlot].imageFade == 1.0f) {
                    wipeStep = 3;
                }
                break;
            }
            if (gAccountTransitionTimer > 0.0f) {
                gAccountTransitionTimer -= dt;
                if (gAccountTransitionTimer < 0.0f) {
                    gAccountTransitionTimer = 0.0f;
                }
                t = (gAccountTransitionTimer > 0.5f) ? 1.0f - gAccountTransitionTimer : gAccountTransitionTimer;
                t = 1.0f - 2.0f * t;
                for (i = (*(u8 *)&gEraseConfirmShown != 0) * 2; i < 5; i++) {
                    setFontTextAlpha(5, i, (u32)(t * 254.0f));
                }
                setAccountScreenAlpha(1.0f - gAccountTransitionTimer, 1, 0, 0, 0);
                setFontTextAlpha(5, 8, (u32)(fade * 85.0f * ((f32)getFontTextElement(5, view->cursor)->rgba.a / 255.0f)));
                if (gAccountTransitionTimer < 0.5f && *(u8 *)&gEraseRowsRestored == 0) {
                    setupAccountSelectRows(view);
                    updateMenuPerFrame(view, dt, fade, 0, 1);
                    gEraseRowsRestored = 1;
                }
            }
            if (gAccountTransitionTimer == 0.0f && (wipeStep == 0 || wipeStep == 3)) {
                state = 6;
                wipeStep = 0;
                gEraseConfirmShown = 0;
                if (*(u8 *)&gAccountErased != 0) {
                    state = 0xC;
                }
                gAccountErased = 0;
            }
            break;
        case 10:
            loadT -= dt * 3.0f;
            if (loadT < 0.0f) {
                loadT = 0.0f;
            }
            setAccountScreenAlpha(loadT, 1, 0, 1, loadSlot ^ 1);
            if (loadT == 0.0f) {
                if (newGame == 0) {
                    view->backMenu = 0;
                    goto previous;
                }
                goto launch;
            }
            break;
        case 11:
            sel = runEraseAccountConfirm(0, state, dt, view, fade, port);
            if (sel != 0xFFFF) {
                state = sel;
                break;
            }
            goto menu;
        case 12:
            switch (*(u8 *)&gErasedSlotStep) {
            case 0:
                *(f32 *)&gErasedSlotFade += 2.0 * dt;
                if (*(f32 *)&gErasedSlotFade > 1.0f) {
                    *(f32 *)&gErasedSlotFade = 1.0f;
                }
                e = getTextureContextUiElement((struct TextureContext *)gMenuSaveSlots[gSelectedSaveSlot].image);
                e->flags |= 1;
                e->rgba.a = (u32)((1.0f - *(f32 *)&gErasedSlotFade) * 255.0f);
                if (*(f32 *)&gErasedSlotFade == 1.0f) {
                    queueSaveSlotImage(gSelectedSaveSlot, "empty");
                    gErasedSlotStep = 1;
                }
                break;
            case 1:
                if (gMenuSaveSlots[gSelectedSaveSlot].imageReady != 0 && gMenuSaveSlots[gSelectedSaveSlot].imageFade == 1.0f) {
                    state = 6;
                }
                break;
            }
            break;
        case 13:
            nameT += dt;
            if (nameT > 1.0f) {
                nameT = 1.0f;
            }
            if (view->cursor == 0) {
                c = updateLetterWheel((void **)&gMenuCameraSetup, gLetterWheel, port, quadraticEaseInOut(nameT), dt, 1, state, 1);
                if (gLetterWheel->rollVel == 0.0f) {
                    if (getControllerNewButtonsPressed(port) & 0x9000) {
                        if (nameLen2 < 8) {
                            view->text[0][nameLen2++] = letterWheelChars[c];
                            sndFXStart(0x31, 0x50, 0x40);
                            layoutMenuRowTexts(view, 1, 0);
                        } else {
                            sndFXStart(0x19, 0x64, 0x40);
                        }
                    }
                    if (getControllerNewButtonsPressed(port) & 0x4000) {
                        if (nameLen2 != 0) {
                            sndFXStart(0x7C, 0x7F, 0x40);
                            view->text[0][--nameLen2] = '-';
                            layoutMenuRowTexts(view, 1, 0);
                        } else {
                            sndFXStart(0x19, 0x64, 0x40);
                        }
                    }
                }
                unsetControllerNewButtonsPressed(port, 0xC04300);
            } else {
                unsetControllerNewButtonsPressed(port, 0xC00300);
                updateLetterWheel((void **)&gMenuCameraSetup, gLetterWheel, port, quadraticEaseInOut(nameT), dt, 0, state, 0);
                gLetterWheel->timer = 0.0f;
            }
            goto menu;
        case 14:
            nameT -= dt;
            if (nameT < 0.0f) {
                nameT = 0.0f;
            }
            updateLetterWheel((void **)&gMenuCameraSetup, gLetterWheel, port, quadraticEaseInOut(nameT), dt, 0, state, 0);
            if (nameT != 0.0f) {
                break;
            }
            goto previous;
        case 15:
            scores = getHighscoreTable();
            gEliteRoguesFade += gEliteRoguesFadeDir * dt;
            if (gEliteRoguesFade > 1.0f) {
                gEliteRoguesFade = 1.0f;
                rs64_milestone("elite_rogues");
            }
            if (gEliteRoguesFade < 0.0f) {
                gEliteRoguesFade = 0.0f;
            }
            eliteRoguesMenuHandler(scores, elite, port, dt, gEliteRoguesFade);
            if ((getControllerNewButtonsPressed(port) & 0xD000) && gEliteRoguesFade == 1.0f) {
                gEliteRoguesFadeDir = -1.0f;
                sndFXStart(0x6D, 0x64, 0x40);
            }
            if (gEliteRoguesFade == 0.0f && gEliteRoguesFadeDir < 0.0f) {
                setLookupEntryActive(gMenuUiElementTable, getTextureContextUiElement(gMenuHighlightTexture), 0);
            previous:
                next = view->backMenu;
                goto startTransition;
            }
            unsetControllerNewButtonsPressed(port, 0xD000);
            if (gEliteRoguesFadeDir < 0.0f) {
                fade = gEliteRoguesFade;
            }
            goto menu;
        case 16:
            switch (optStep) {
            case 0:
                colorT += dt;
                if (colorT > 1.0f) {
                    colorT = 1.0f;
                }
                updateMenuPerFrame(view, dt, 1.0f - colorT, 1, 0);
                color.r = (u32)(from.r * (1.0f - colorT) + mainMenuBrightYellowColor.r * colorT);
                color.g = (u32)(from.g * (1.0f - colorT) + mainMenuBrightYellowColor.g * colorT);
                color.b = (u32)(from.b * (1.0f - colorT) + mainMenuBrightYellowColor.b * colorT);
                color.a = (u32)(from.a * (1.0f - colorT) + mainMenuBrightYellowColor.a * colorT);
                setFontTextColor(5, optSel, &color);
                setFontTextAlpha(5, optSel, color.a);
                setFontTextAlpha(5, 0xA, 0x55);
                setFontTextAlpha(5, 9, 0xFE);
                if (colorT == 1.0f) {
                    saved = saveMenuAndShowConfirmPrompt(view);
                    optStep = 1;
                    view->activeRows |= 1 << optSel;
                    view->kind[optSel] = 0;
                }
                break;
            case 1:
                colorT -= dt;
                if (colorT < 0.0f) {
                    colorT = 0.0f;
                }
                updateMenuPerFrame(view, dt, 1.0f - colorT, 1, 0);
                setFontTextAlpha(5, optSel, 0xFE);
                setFontTextAlpha(5, 0xA, 0x55);
                setFontTextAlpha(5, 9, 0xFE);
                if (colorT == 0.0f) {
                    colorT = 0.0f;
                    optStep = 2;
                }
                break;
            case 2:
                goto menu;
            case 3:
                colorT += dt;
                if (colorT > 1.0f) {
                    colorT = 1.0f;
                }
                updateMenuPerFrame(view, dt, 1.0f - colorT, 1, 0);
                setFontTextAlpha(5, optSel, 0xFE);
                setFontTextAlpha(5, 0xA, 0x55);
                setFontTextAlpha(5, 9, 0xFE);
                if (colorT == 1.0f) {
                    zmemcpy(view, saved, sizeof(struct MenuView));
                    colorT = 0.0f;
                    layoutMenuRowTexts(view, view->activeRows, 0);
                    optStep = 4;
                    refreshSettingToggleTexts(view, port);
                }
                break;
            case 4:
                colorT += dt;
                if (colorT > 1.0f) {
                    colorT = 1.0f;
                }
                updateMenuPerFrame(view, dt, colorT, 1, 0);
                setFontTextAlpha(5, optSel, 0xFE);
                setFontTextAlpha(5, 0xA, 0x55);
                setFontTextAlpha(5, 9, 0xFE);
                if (colorT == 1.0f) {
                    view->highlightPhase = 0.0f;
                    state = 0;
                }
                break;
            }
            break;
        case 17:
            vol = &gGameSettings.musicVolume;
            y = view->cursor * 0x24 - view->count * 18 + view->baseY + view->pos[view->cursor].y + 7;
            switch (volStep) {
            case 0:
                sfxVol = gGameSettings.soundFxVolume;
                speechVol = gGameSettings.speechVolume;
                txt = getGameOrFrontText(0xB7);
                volT = 0.0f;
                setFontText(8, txt, 1, -0x155, y + 2.0f);
                volStep = 1;
                setFontText(8, getGameOrFrontText(0xB8), 2, -0xA8, y + 2.0f);
                setFontTextColor(8, 1, &mainMenuGreyColor);
                scaleFontTextAboutCenter(8, 1, 1.0f);
                setFontTextColor(8, 2, &mainMenuGreyColor);
                scaleFontTextAboutCenter(8, 2, 1.0f);
            case 1:
                volT += dt * 3.0f;
                if (volT > 1.0f) {
                    volT = 1.0f;
                }
                updateVolumeSlider(gMenuUiElementTable, volT, y, vol[volSel]);
                setFontTextAlpha(5, view->cursor, (u32)((1.0f - volT * 0.75f) * 254.0f));
                setFontTextAlpha(8, 1, (u32)(volT * 254.0f));
                setFontTextAlpha(8, 2, (u32)(volT * 254.0f));
                if (volT == 1.0f) {
                    volStep = 2;
                }
                break;
            case 2:
                if (sfxVol != vol[1] && !(readControllerInputs(port) & 0xC00300)) {
                    sndFXStart((rand() & 1) ? 0x1A : 0xB, 0x7F, 0x40);
                    sfxVol = vol[1];
                }
                if (speechVol != vol[2] && !(readControllerInputs(port) & 0xC00300) && gMenuVoiceLine == NULL) {
                    keep = rand();
                    gVolumeSampleVoiceLine[0] = gVolumeSampleVoiceClips[keep & 3];
                    gMenuVoiceLine = mallocVoiceLineStruct(gVolumeSampleVoiceLine, 0.7f, 0x7F);
                    speechVol = vol[2];
                }
                if (readControllerInputs(port) & 0x800200) {
                    if (vol[volSel] != 0) {
                        vol[volSel]--;
                        applyVolumeSettingsToMixer();
                    }
                }
                if (readControllerInputs(port) & 0x400100) {
                    if ((s8)vol[volSel] >= 0) {
                        vol[volSel]++;
                        applyVolumeSettingsToMixer();
                    }
                }
                updateVolumeSlider(gMenuUiElementTable, volT, y, vol[volSel]);
                gSpeechMuted = vol[2] == 0;
                refreshSettingToggleTexts(view, port);
                if (getControllerNewButtonsPressed(port) & 0xD000) {
                    sndFXStart(0x18, 0x6E, 0x40);
                    volT = 0.0f;
                    volStep = 3;
                }
                break;
            case 3:
                volT += dt * 3.0f;
                if (volT > 1.0f) {
                    volT = 1.0f;
                }
                t = 1.0f - volT;
                updateVolumeSlider(gMenuUiElementTable, t, y, vol[volSel]);
                t *= 0.75f;
                t = 1.0f - t;
                setFontTextAlpha(5, view->cursor, (u32)(t * 254.0f));
                setFontTextAlpha(8, 1, (u32)((1.0f - volT) * 254.0f));
                setFontTextAlpha(8, 2, (u32)((1.0f - volT) * 254.0f));
                if (volT == 1.0f) {
                    state = 0;
                }
                break;
            }
            unsetControllerNewButtonsPressed(port, 0xD000);
            unsetControllerNewButtonsPressed(port, 0xC00300);
            unsetControllerNewButtonsPressed(port, 0x300C00);
            goto menu;
        }
        updateSaveSlotImages(0, NULL, dt);
        // original game bug, kept to match: called with an extra argument, so its fade is always 1.0f
        ((void (*)(void *, f32, f32))drawSaveSlotLogos)(&gMenuCameraSetup, 1.0f, gMenuAnimTime);
        updateNoControllerNotice(0);
        crossfadeMenuTitle(view, dt);
        e = getTextureContextUiElement((struct TextureContext *)gMenuSaveSlots[gSelectedSaveSlot].image);
        if (getLookupEntryActive(gMenuUiElementTable, (struct ui_element_mk2 *)e) & 0xFF) {
            setMedalCountTextAlpha(((struct ui_element_mk2 *)e)->rgba.a / 255.0f * gSaveCarouselAlpha);
        }
        for (i = 0; i < 3; i++) {
            updateDropShadow(gMenuUiElementTable, gMenuUiElementTable, (u8 *)gMenuSaveSlots[i].image, -2.0f);
        }
        if (gMenuVoiceLine != NULL && tickMultiPartVoiceLine(gMenuVoiceLine, dt) == 1) {
            sndSeqVolume(0x78, 0x1F4, gMenuSongHandle, 0);
            gMenuVoiceLine = NULL;
        }
        if (state == 2) {
            buildScaleMat34(preview->mesh->node.mtx, 0.35664f, 0.14275f, 1.0f);
            translateMat34(preview->mesh->node.mtx, -0.00168f, -0.00081f, 2.41421f);
            rs64_fit_screen_wipe(preview->mesh->node.mtx);
            // needed to match: the list insert as its own block (a scheduling boundary, as in the sibling handlers)
            do {
                if ((preview->mesh->node.next_meshdef0_pointer = gMenuCameraSetup.scene) != NULL) {
                    preview->mesh->node.next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)&preview->mesh->node;
                }
                preview->mesh->node.prev_meshdef0_pointer = NULL;
                gMenuCameraSetup.scene = &preview->mesh->node;
            } while (0);
        }
        if (!(flags & 2) || idle < 0.0f) {
            e = getTextureContextUiElement(gMenuLogoTexture);
            ((struct ui_element_mk2 *)e)->rgba.a = (u32)(fade * 255.0f);
            setLookupEntryActive(gMenuUiElementTable, e, view->menuId == 0);
            gMenuLogoShadow.rgba.a = (u32)(fade * 128.0f);
            setLookupEntryActive(gMenuUiElementTable, &gMenuLogoShadow, view->menuId == 0);
            e = getTextureContextUiElement(gMenuPilotHeadTexture);
            ((struct ui_element_mk2 *)e)->rgba.a = (u32)(fade * 255.0f);
            setLookupEntryActive(gMenuUiElementTable, e, view->menuId == 0);
            drawTitleTrademarks(view, fade);
        }
        if (state == 4) {
            thruster += dt;
            if (thruster > 1.0f) {
                thruster = 1.0f;
            }
        } else {
            if (thruster > 0.0f && thruster - dt <= 0.025f) {
                setFontTextAlpha(8, 0, 0);
            }
            thruster -= dt;
            if (thruster < 0.0f) {
                thruster = 0.0f;
            }
        }
        t = ctrlT;
        if (t > 0.5f) {
            t = 1.0f - t;
        }
        if (thruster > 0.025f) {
            drawControllerModel((void **)&gMenuCameraSetup, thruster, gMenuAnimTime, ctrlT);
            drawControllerLabelLines((void **)&gMenuCameraSetup, ctrl, thruster * (1.0f - 2.0f * t));
        }
        rs64MenuMilestones(state, view->menuId, fade);
        if (done == 1) {
            break;
        }
        gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuBackUiElementTable);
        gMenuCameraSetup.early = rebuildActiveDisplayObjectList(gMenuUiElementTable);
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        if (gSaveSlotLogoRenderList != NULL) {
            initRenderStateArrays();
            gMenuCameraSetup.late = 0;
            gMenuCameraSetup.early = 0;
            gMenuCameraSetup.scene = gSaveSlotLogoRenderList;
            setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        }
        initRenderStateArrays();
        gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuFrontUiElementTable);
        gMenuCameraSetup.early = 0;
        gMenuCameraSetup.scene = 0;
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    shutdownMenuMessagingAndSpeech(1);
    bufferArbiterProducerScanWait();
    endScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup);
    sndSilence();
    while (!sndIsIdle()) {
    }
    runMusyXTaskLocked();
}
























































INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuTrademarkGlyph);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuRegisteredGlyph);

extern char strMenuTrademarkGlyph[];
extern char strMenuRegisteredGlyph[];

void drawTitleTrademarks(struct MenuView *view, f32 fade) {
    u8 pal;
    struct ui_element_mk2 *a;
    struct ui_element_mk2 *b;
    f32 scale;
    static int rs64_title_seen;

    pal = isViModeTypePal();
    if (view->menuId != 0) {
        rs64_title_seen = 0;
    }
    if (view->menuId == 0) {
        if (!rs64_title_seen && fade >= 1.0f) {
            rs64_title_seen = 1;
            rs64_milestone("title_screen");
        }
        setFontText(8, pal ? strMenuTrademarkGlyph : strMenuRegisteredGlyph, 1, pal ? -0x41 : -0x4B, pal ? -0xBE : -0xC1);
        setFontText(8, strMenuTrademarkGlyph, 2, -0x46, -0x93);
        a = getFontTextElement(8, 1);
        b = getFontTextElement(8, 2);
        a->rgba = mainMenuBlackColor;
        b->rgba = mainMenuGreyColor;
        scale = 0.6f;
        if (pal) {
            scale = 0.75f;
        }
        scaleFontTextAboutCenter(8, 1, scale);
        scaleFontTextAboutCenter(8, 2, 0.6f);
        a->height_scale = 0.625f;
        b->height_scale = 0.55f;
        setFontTextAlpha(8, 1, (u8)(fade * 254.0f));
        setFontTextAlpha(8, 2, (u8)(fade * 254.0f));
        a->width_scale = a->width_scale * 0.8f;
        b->width_scale = b->width_scale * 0.8f;
    }
}

void loadLogoAndPilotHead(void) {
    char headName[0x10];
    u16 row;
    u16 col;
    s32 headIndex;
    struct ui_element *elem;

    gMenuLogoTexture = loadNamedTextureDescriptor("logo", 0x40U, 0x20U, 0U);
    elem = getTextureContextUiElement(gMenuLogoTexture);
    elem->flags |= 3;
    elem->width_scale = elem->height_scale = 1.075f;
    setTextureContextPos(gMenuLogoTexture, -0xD0, -0xC5);
    insertLookupEntry(gMenuUiElementTable, elem, 0x23U);
    zmemcpy(&gMenuLogoShadow, elem, sizeof(struct ui_element));
    gMenuLogoShadow.xpos = elem->xpos + 5.0f;
    gMenuLogoShadow.ypos = elem->ypos + 5.0f;
    gMenuLogoShadow.rgba.r = 0;
    gMenuLogoShadow.rgba.g = 0;
    gMenuLogoShadow.rgba.b = 0;
    gMenuLogoShadow.rgba.a = 0;
    gMenuLogoShadow.texture_id_pointer = rs_malloc(elem->texture_count * 2 * elem->tileRows, 0U);
    zmemcpy(gMenuLogoShadow.texture_id_pointer, elem->texture_id_pointer, elem->texture_count * 2 * elem->tileRows);
    for (row = 0; row < elem->tileRows - 1; row++) {
        for (col = 0; col < elem->texture_count - 1; col++) {
            gMenuLogoShadow.texture_id_pointer[(row * elem->texture_count) + col] = 0xFFFF;
        }
    }
    insertLookupEntry(gMenuUiElementTable, &gMenuLogoShadow, 0x25U);
    // I wish it was written like this
    // headIndex = 0;
    // if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_ICHHELD) {
    //     headIndex = 1;
    // }
    headIndex = (gGameSettings.cheatCodeFlags[0] >> 7) & 1;
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_PSYLOCK) {
        headIndex = 2;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_WUTZI) {
        headIndex = 3;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_BERGLOWE) {
        headIndex = 4;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_TIECK) {
        headIndex = 5;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_RUDIBUBI) {
        headIndex = 6;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_CHIPPIE) {
        headIndex = 7;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_TOBIASS) {
        headIndex = 8;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_SIRHISS) {
        headIndex = 9;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_HARDROCK) {
        headIndex = 0xA;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_THBPILOT) {
        headIndex = 0xB;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_FLYDODGE) {
        headIndex = 0xC;
    }
    sprintf(headName, "the_head%d", (int)headIndex);
    gMenuPilotHeadTexture = loadNamedTextureDescriptor(headName, 0x20U, 0x20U, 0U);
    elem = getTextureContextUiElement(gMenuPilotHeadTexture);
    elem->flags |= 3;
    elem->width_scale = 0.8f;
    setTextureContextPos(gMenuPilotHeadTexture, 0x83, -0x86);
    insertLookupEntry(gMenuUiElementTable, elem, 0x22U);
}

void readAccountForSelectionScreen(void) {
    u8 imageName[0x20];
    u8 medals[0x18];
    u8 mask;
    s32 k;
    u32 i;
    u8 *acct;
    u8 lvl;
    u8 *arg;

    mask = getActiveAccountsBitmask();
    k = getLastSelectedAccount();
    gSelectedSaveSlot = k;
    gSaveCarouselIndex = (3 - (s8)k) % 3;
    i = 0;
    do {
        if ((mask >> i) & 1) {
            acct = (u8 *)getAccountDataPtr(i);
            gMenuSaveSlots[i].account = (struct account_data *)acct;
            lvl = acct[5];
            if (lvl > 0xF) {
                lvl = 0xF;
            }
            sprintf((char *)imageName, "level%d", lvl);
            rs_strcpy(gMenuSaveSlots[i].name, (char *)gMenuSaveSlots[i].account);
            if (strlen(gMenuSaveSlots[i].name) != 3) {
                *(struct AccountNameBytes *)gMenuSaveSlots[i].name = *(struct AccountNameBytes *)"---";
            }
            gMenuSaveSlots[i].rank = ((u8 *)gMenuSaveSlots[i].account)[4];
            parseAccountDataBytes(gMenuSaveSlots[i].account, medals);
            arg = medals;
        } else {
            gMenuSaveSlots[i].account = 0;
            gMenuSaveSlots[i].rank = 0;
            *(struct AccountNameBytes *)gMenuSaveSlots[i].name = *(struct AccountNameBytes *)"---";
            sprintf((char *)imageName, "empty");
            arg = NULL;
        }
        showAccountMedalCounts(arg);
        copyTextureContextTiles((struct TextureContext *)gMenuSaveSlots[i].image, gMenuImageLoader, i * 20);
        queueSaveSlotImage(i, (char *)imageName);
        gMenuSaveSlots[i].imageFade = 0;
        gMenuSaveSlots[i].alpha = 1.0f;
        i++;
    } while (i < 3);
    placeSaveSlotCarousel((f32)gSaveCarouselIndex / 3.0f);
}

void resetMenuSaveSlots(void) {
    u8 i;

    for (i = 0; i < 3; i++) {
        gMenuSaveSlots[i].image = 0;
        gMenuSaveSlots[i].screenX = 0;
        gMenuSaveSlots[i].screenY = 0;
        gMenuSaveSlots[i].scale = 1.0f;
        gMenuSaveSlots[i].account = 0;
        gMenuSaveSlots[i].rank = 0;
        gMenuSaveSlots[i].imageReady = 0;
        gMenuSaveSlots[i].imageFade = 0;
        gMenuSaveSlots[i].imageRequest = 0;
        gMenuSaveSlots[i].pendingImage[0] = 0;
        gMenuSaveSlots[i].imageState = 3;
        gMenuSaveSlots[i].alpha = 1.0f;
        gMenuSaveSlots[i].isEmpty = 1;
        gMenuSaveSlots[i].logoSpin = 0;
    }
}

void updateSaveSlotImages(u8 slotIndex, char *imageName, f32 dt) {
    u8 replyId UB_INIT(0);
    u8 i;
    s32 j;
    s32 k;
    s32 m;
    u32 gotReply;
    struct MenuSaveSlot *slot;
    struct MenuSaveSlot *cur;
    struct MenuSaveSlot *fading;
    struct ui_element *dst;
    f32 fade;
    f32 next;
    u32 alpha;

    if (imageName != 0) {
        rs_strcpy(gMenuSaveSlots[slotIndex].pendingImage, imageName);
        gMenuSaveSlots[slotIndex].imageState = 4;
        return;
    }
    gotReply = 0;
    i = 0;
    do {
        if (gMenuSaveSlots[(u8)i].imageState == 0) {
            gotReply = pollBackdropDecodeReply(&replyId);
            break;
        }
        i++;
    } while ((u8)i < 3);
    j = 0;
    do {
        k = (gSelectedSaveSlot + (u8)j);
        k %= 3;
        i = k;
        switch (gMenuSaveSlots[(u8)i].imageState) {
        case 4:
            slot = &gMenuSaveSlots[(u8)i];
            if (0.0f < slot->imageFade) {
                slot->imageFade = slot->imageFade - dt;
            }
            if (slot->imageFade <= 0.0f) {
                slot->imageFade = 0.0f;
                slot->imageRequest = requestBackdropDecode(slot->image, gMenuSaveSlots[(u8)i].pendingImage);
                slot->imageReady = 0;
                slot->imageState = 0;
            }
            break;
        case 0:
            if ((u8)gotReply == 1) {
                m = 0;
                do {
                    slot = &gMenuSaveSlots[(u8)m];
                    if (slot->imageRequest == replyId) {
                        goto found;
                    }
                    m++;
                } while ((u8)m < 3);
            }
            break;
        case 1:
            fading = &gMenuSaveSlots[(u8)i];
            next = fading->imageFade - dt;
            fading->imageFade = next;
            if (next < 0.0f) {
                fading->imageFade = 0.0f;
                fading->imageState = 3;
            }
            break;
        // reached only from case 0; the label sits here to match the target block order
        found:
            slot->imageReady = 1;
            slot->imageState = 2;
            slot->isEmpty = rs_strcmp(gMenuSaveSlots[(u8)m].pendingImage, "empty") == 0;
            break;
        case 2:
            fading = &gMenuSaveSlots[(u8)i];
            next = fading->imageFade + dt;
            fading->imageFade = next;
            if (1.0f < next) {
                fading->imageFade = 1.0f;
                fading->imageState = 3;
            }
            break;
        case 3:
        default:
            break;
        }
        j++;
    } while ((u8)j < 3);
    i = 0;
    do {
        cur = &gMenuSaveSlots[(u8)i];
        dst = getTextureContextUiElement((struct TextureContext *)cur->image);
        dst->flags &= ~3;
        fade = cur->imageFade * cur->alpha;
        if (0.0f < fade) {
            if (fade < 1.0f) {
                dst->flags |= 3;
            }
        }
        alpha = (u32)(fade * 255.0f);
        i++;
        dst->rgba.a = alpha;
        setLookupEntryActive(gMenuUiElementTable, dst, (alpha & 0xFF) != 0);
    } while ((u8)i < 3);
}

void updateSaveCarouselTurn(struct MenuView *view, f32 dt) {
    f32 alphaF;
    f32 turn;
    f32 dist;
    f32 alpha;
    u8 i;

    alpha = 1.0f;
    if (gSaveCarouselDir != 0.0f) {
        turn = gSaveCarouselTurn + ((gSaveCarouselDir * dt) / 1.2717f);
        gSaveCarouselTurn = turn;
        if ((turn <= 0.0f) || (turn >= 1.0f)) {
            gSaveCarouselDir = 0.0f;
            gSaveCarouselTurn = 0.0f;
        }
        if (gSaveCarouselTurn > 0.5f) {
            dist = 1.0f - (2.0f * (1.0f - gSaveCarouselTurn));
        } else {
            dist = 1.0f - (2.0f * gSaveCarouselTurn);
        }
        i = 0;
        alpha = quadraticEaseInOut(dist);
        alphaF = alpha * 254.0f;
        do {
            setFontTextAlpha(5, i, (u8)alphaF);
            i++;
        } while (i < 4);
        if ((((gSaveCarouselTurn > 0.5f) && (gSaveCarouselDir > 0.0f)) || ((gSaveCarouselTurn < 0.5f) && (gSaveCarouselDir < 0.0f))) && (gSaveCarouselSwapped == 0)) {
            gSelectedSaveSlot = cycleAccountLabelText(view);
            layoutMenuRowTexts(view, 0xF, 0);
            gSaveCarouselSwapped = 1;
        }
    }
    gSaveCarouselAlpha = alpha;
}

void showAccountMedalCounts(u8 *);

s32 cycleAccountLabelText(struct MenuView *view) {
    u8 medals[0x18];
    s8 front;
    struct MenuSaveSlot *slot;
    struct account_data *account;
    u8 *medalPtr;

    front = (3 - gSaveCarouselIndex) % 3;
    view->text[0] = gMenuSaveSlots[front].name;
    slot = &gMenuSaveSlots[front];
    view->text[1] = getGameOrFrontText(slot->rank + 0x92);
    view->text[2] = gMenuSaveSlots[(front + 1) % 3].name;
    view->text[3] = gMenuSaveSlots[(front + 2) % 3].name;
    account = slot->account;
    if (account != 0) {
        parseAccountDataBytes(account, medals);
        medalPtr = medals;
    } else {
        medalPtr = NULL;
    }
    showAccountMedalCounts(medalPtr);
    return front & 0xFF;
}

void placeSaveSlotCarousel(f32 turn) {
    struct MenuSaveSlot *slot;
    f32 angle;
    f32 phase;
    u32 i;
    struct ui_element *e;

    phase = turn;
    if (gSaveCarouselDir > 0.0f) {
        phase -= 0.33333334f;
    }
    i = 0;
    do {
        slot = &gMenuSaveSlots[i];
        e = getTextureContextUiElement((struct TextureContext *)slot->image);
        angle = 2.0f * (phase + 0.5f) * 3.1415927f;
        slot->screenX = (s16)(s32)(sinf(angle + (f32)i * 2.0944057f) * 180.0f - 128.0f);
        slot->screenY = (s16)(s32)(cosf(angle + (f32)i * 2.0944057f) * 140.0f - 20.0f);
        slot->scale = (cosf(2.0f * phase * 3.1415927f + (f32)i * 2.0944057f) * 0.37f + 1.0f) - 0.37f;
        e->xpos = (f32)slot->screenX + (1.0f - slot->scale * 512.0f / 640.0f) * 0.5f * 256.0f;
        e->ypos = (f32)slot->screenY + (1.0f - slot->scale) * 0.5f * 160.0f;
        e->width_scale = slot->scale * 512.0f / 640.0f;
        e->height_scale = slot->scale;
        i++;
    } while (i < 3U);
}

void showAccountMedalCounts(u8 *medals) {
    char text[0x40];
    u8 counts[4];
    u8 level;

    counts[0] = counts[1] = counts[2] = counts[3] = 0;
    if (medals != NULL) {
        for (level = 0; level < 0x13; level++) {
            counts[medals[level]]++;
        }
    }
    sprintf(text, "~%d\n\n~~~~~~~~~%d\n\n~~~~~~~~%d", counts[3], counts[2], counts[1]);
    // wtf is up with this string?
    setFontText(8U, "\04\n\n\n\03\n\n\n\02", 1U, -0x74, -0x7F);
    setFontText(8U, text, 2U, -0x7C, -0x7F);
    setFontText(8U, text, 3U, -0x7B, -0x7D);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(8U, 1U), 0xFU);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(8U, 2U), 0xAU);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(8U, 3U), 0xCU);
    setFontTextColor(8U, 1U, &mainMenuGreyColor);
    setFontTextColor(8U, 2U, &mainMenuGreyColor);
    setFontTextColor(8U, 3U, &mainMenuBlackColor);
    scaleFontTextAboutCenter(8U, 1U, 1.0f);
    scaleFontTextAboutCenter(8U, 2U, 1.2f);
    scaleFontTextAboutCenter(8U, 3U, 1.2f);
    setMedalCountTextAlpha(0.0f);
}

struct VoiceLineSequence;
struct TypewriterText;

void initMainMenuGraphics(void) {
    gMenuCameraSetup.width = 0x200;
    gMenuCameraSetup.height = 0x1C0;
    gMenuCameraSetup.centerX = 0x100;
    gMenuCameraSetup.lights = 0;
    gMenuCameraSetup.late = 0;
    gMenuCameraSetup.early = 0;
    gMenuCameraSetup.centerY = 0xE0;
    gMenuCameraSetup.fov = 45.0f;
    gMenuCameraSetup.nearPlane = 0.1171875f;
    gMenuCameraSetup.farPlane = 93.75f;
    setClearEnabled(0);
    selectRenderPresetByIndex(0);
    selectSecondaryPresetByIndex(0);
    setMat34Identity(gMenuCameraSetup.mtx);
    gMenuUiElementTable = allocateSlotTable(0x40);
    gMenuBackUiElementTable = allocateSlotTable(8);
    gMenuFrontUiElementTable = allocateSlotTable(8);
    gFrameCounter = 0;
    allocAnimationPhasePool(4);
    gGoldTmImage = load_full_header_image("frontend/gold_TM");
    loadFontIcons(1);
    loadFont((u32)gMenuUiElementTable, 5, 0xD, 0x20);
    loadFont((u32)gMenuUiElementTable, 8, 0x11, 0x400);
    loadFont((u32)gMenuFrontUiElementTable, 0xB, 8, 0x200);
    insertFontTextElements(0xB, 0x14);
    setFontTextColor(5, 8, &mainMenuBlackColor);
    setFontTextColor(5, 0xA, &mainMenuBlackColor);
    setFontTextColor(5, 0xC, &mainMenuBlackColor);
    insertFontTextElements(8, 0x14);
    insertFontTextElements(5, 0x14);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 8), 0x19);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 0xA), 0x19);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 0xC), 0x19);
    setTextLineStartCallback(getBiographyLineIndent);
    gBiographyTypewriter = createTypewriterText(8, 0x28, 0xE, -0xC8, -0x80, 0xB4, 1.35f);
    setFontTextColor(8, 0xE, &mainMenuGreyColor);
    setTextLayout(2, 0x200, 0);
    initMeshObjectTables();
    initSpeechSubsystem(0, gGameSettings.speechVolume);
    gMenuVoiceLine = 0;
    buildGradientTextures(150.0f);
    initBackdropDecodeWorker(5);
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuControllerHob);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuController);

struct MenuModelObject;
struct RogueLogoWindowNode {
    struct meshdef1 *mesh;
};

struct UnkModelChildOwner;

void loadRogueLogoModels(u8 perSaveSlot, u8 useGoldTm) {
    u8 i;
    struct RogueLogoWindowNode *node;

    load_hmt_and_hob("gnrc_stuff/r_logo_ref", NULL, 0, 0);
    for (i = 0; i < (perSaveSlot ? 3 : 1); i++) {
        gRogueLogoModels[i] = (struct MenuModelObject *)instantiateHobObjectByName("r_logo_ref");
        setMeshInstanceFlags((void *)gRogueLogoModels[i], NULL, 0x460008, 0);
        if (perSaveSlot) {
            setMeshInstanceFlags((void *)gRogueLogoModels[i], NULL, 0x200000, 0);
        }
    }
    if (useGoldTm) {
        node = (struct RogueLogoWindowNode *)findModelChildNodeByName((void *)gRogueLogoModels[0], (u8 *)"wnd_a");
        node->mesh->flags &= ~8;
        node->mesh->flags |= 0x1000000;
        gRogueLogoWindowNode = node;
        remapMeshFaceMaterial(node->mesh, 0xFFFF, gGoldTmImage);
    } else {
        gRogueLogoWindowNode = NULL;
    }
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuHelmetHob);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuHelmet);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuLayer0);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuLayerFmt);

struct MenuMatCopy {
    f32 m[12];
};

void drawHelmetModel(void **list, f32 fade) {
    char buf[16];
    struct MenuMatCopy mat;
    f32 scaleXZ;
    u8 i;
    u8 *m;
    u8 *prev;

    setupCameraMatrices((struct CameraSetup *)list);
    initRenderStateArrays();
    *list = NULL;
    if (fade > 0.05f) {
        scaleXZ = fade * 0.12f;
        fade = fade * 0.11f;
        buildScaleMat34((f32 (*)[3])&mat, scaleXZ, fade, scaleXZ);
        rotateMat34X((f32 (*)[3])&mat, (sinf(gMenuAnimTime / 45.0f) * 2.0f) + 2.5f);
        rotateMat34Y((f32 (*)[3])&mat, sinf(gMenuAnimTime / 35.0f) * 4.5f);
        translateMat34((f32 (*)[3])&mat, 0, 0.1f, 2.41421f);
        i = 0;
        do {
            sprintf(buf, strMenuLayerFmt, 1 - (i & 0xFF));
            m = (u8 *)findMeshInstanceNodeByName(gHelmetModel, buf, NULL);
            do {
                *((struct MenuMatCopy *)((struct meshdef0_inner *)m)->mtx) = mat;
                prev = *list;
                ((struct meshdef0_inner *)m)->next_meshdef0_pointer = (struct meshdef0 *)prev;
                if (prev != 0) {
                    ((struct meshdef0_inner *)prev)->prev_meshdef0_pointer = (struct meshdef0 *)m;
                }
                ((struct meshdef0_inner *)m)->prev_meshdef0_pointer = NULL;
                *list = m;
            } while (0);
            i += 1;
        } while (i < 2U);
        setupCameraMatrices((struct CameraSetup *)list);
        initRenderStateArrays();
        i = 0;
        *list = NULL;
        do {
            sprintf(buf, strMenuLayerFmt, 3 - (i & 0xFF));
            m = (u8 *)findMeshInstanceNodeByName(gHelmetModel, buf, NULL);
            do {
                *((struct MenuMatCopy *)((struct meshdef0_inner *)m)->mtx) = mat;
                prev = *list;
                ((struct meshdef0_inner *)m)->next_meshdef0_pointer = (struct meshdef0 *)prev;
                if (prev != 0) {
                    ((struct meshdef0_inner *)prev)->prev_meshdef0_pointer = (struct meshdef0 *)m;
                }
                ((struct meshdef0_inner *)m)->prev_meshdef0_pointer = NULL;
                *list = m;
            } while (0);
            i += 1;
        } while (i < 2U);
    }
}

void drawControllerModel(void **list, f32 fade, f32 animTime, f32 turn) {
    char buf[16];
    struct MenuMatCopy mat;
    f32 scale;
    f32 squash;
    s32 i;
    u8 *m;
    u8 *prev;

    if (fade > 0.05f) {
        scale = fade * 0.75f;
        buildScaleMat34((f32 (*)[3])&mat, scale, scale, scale);
        squash = quadraticEaseInOut(turn);
        if (squash > 0.5f) {
            squash = 1.0f - squash;
        }
        squash = 1.0f - (squash / 1.4f);
        applyScaleToMat3x4((f32 (*)[3])&mat, squash, squash, squash);
        rotateMat34X((f32 (*)[3])&mat, (sinf(animTime / 29.0f) * 3.5f) + 90.0f);
        rotateMat34Y((f32 (*)[3])&mat, sinf(animTime / 37.0f) * 3.5f);
        i = 0;
        rotateMat34Z((f32 (*)[3])&mat, quadraticEaseInOut(fade) * 360.0f);
        rotateMat34Z((f32 (*)[3])&mat, quadraticEaseInOut(turn) * 360.0f);
        translateMat34((f32 (*)[3])&mat, 0, 0.5f, 15.0f);
        do {
            sprintf(buf, strMenuLayerFmt, 4 - (i & 0xFF));
            m = (u8 *)findMeshInstanceNodeByName(gControllerModel, buf, NULL);
            do {
                *((struct MenuMatCopy *)((struct meshdef0_inner *)m)->mtx) = mat;
                prev = *list;
                ((struct meshdef0_inner *)m)->next_meshdef0_pointer = (struct meshdef0 *)prev;
                if (prev != 0) {
                    ((struct meshdef0_inner *)prev)->prev_meshdef0_pointer = (struct meshdef0 *)m;
                }
                ((struct meshdef0_inner *)m)->prev_meshdef0_pointer = NULL;
                *list = m;
            } while (0);
            i += 1;
        } while (((u32)(i & 0xFF)) < 5U);
    }
}

struct MenuRenderLink {
    struct MenuRenderLink *next;
    struct MenuRenderLink *prev;
};

struct MenuModelObject {
    struct object_entry *object_entry;
    UNIDENTIFIED_TYPE *lodDistances;
    u16 flags;
    u8 currentLod;
    u8 id;
    struct MenuRenderLink link;
    struct meshdef0 *parent;
    struct meshdef0 *firstChild;
    struct meshdef1 *mesh;
    f32 twoFloats[2];
    Mat4x3 mat; /* 0x28: the model transform */
};

struct MenuRenderList {
    struct MenuRenderLink *head;
    void *lights;
};

#define ROGUE_LOGO_MAT (gRogueLogoModels[0]->mat)
#define MODEL_MAT_OF(o) ((o)->mat)

void drawRogueLogoModel(struct MenuRenderList *list, f32 fade, f32 animTime) {
    f32 eye[3];
    f32 phase;
    f32 value;
    f32 s39;
    f32 s47;
    f32 s67;
    f32 s53;
    struct MenuRenderLink *head;

    if (fade > 0.05f) {
        phase = animTime / 45.0f;
        value = sinf(phase); // temp needed: keeps the 800CCC58 address load after the call
        gRogueLogoLight.light[1].dir[0] = value;
        gRogueLogoLight.light[1].dir[1] = cosf(phase);
        gRogueLogoLight.light[1].dir[2] = 0;
        normalize_vector(gRogueLogoLight.light[1].dir);
        eye[0] = cosf((animTime * 1.1f * 3.1415927f) / 180.0f) * 0.4f;
        eye[1] = sinf((animTime * 1.3f * 3.1415927f) / 180.0f) * 0.4f;
        eye[2] = (sinf((animTime * 3.1415927f) / 180.0f) * 0.1f) + 8.0f;
        computeEnvMapUvs((struct OverlayMeshModel *)gRogueLogoWindowNode->mesh, gRogueLogoModels[0]->mat[0], eye);
        value = fade * 1.65f * 1.075f;
        buildScaleMat34(ROGUE_LOGO_MAT, value, value, value);
        s39 = sinf(animTime / 39.0f);
        s67 = sinf(animTime / 67.0f); // both sinf calls before the multiplies, as in the target
        rotateMat34X(ROGUE_LOGO_MAT, (s39 * 2.5f) + 180.0f + (s67 * 1.2f));
        s47 = sinf(animTime / 47.0f);
        s53 = sinf(animTime / 53.0f); // both sinf calls before the multiplies, as in the target
        rotateMat34Y(ROGUE_LOGO_MAT, (s47 * 2.5f) + (s53 * 1.1f));
        rotateMat34Z(ROGUE_LOGO_MAT, (quadraticEaseInOut(fade) * 360.0f) + 180.0f);
        translateMat34(ROGUE_LOGO_MAT, 0.0f, -0.099999994f, 15.0f);
        list->lights = &gRogueLogoLight;
        setMeshInstanceFlags((void *)gRogueLogoModels[0], NULL, 0x20, 0x100000);
        gRogueLogoModels[0]->link.next = head = list->head; // chained form needed to match (load order)
        if (head != NULL) {
            gRogueLogoModels[0]->link.next->prev = &gRogueLogoModels[0]->link;
        }
        gRogueLogoModels[0]->link.prev = NULL;
        list->head = &gRogueLogoModels[0]->link;
    }
}


static inline void linkSaveSlotLogo(struct MenuModelObject *obj, struct MenuRenderLink *link) {
    obj->link.next = gSaveSlotLogoRenderList;
    if (gSaveSlotLogoRenderList != 0) {
        gSaveSlotLogoRenderList->prev = link;
    }
    link->prev = 0;
    gSaveSlotLogoRenderList = link;
}

void drawSaveSlotLogos(void *list UNUSED, f32 fade) {
    u8 i;
    struct MenuSaveSlot *slot;
    struct MenuModelObject *obj;
    u8 *mat;
    struct MenuRenderLink *link;
    f32 fx;
    f32 ang;
    f32 fy;
    f32 scale;
    f32 absAngle;

    if (fade > 0.05f) {
        i = 0;
        do {
            slot = &gMenuSaveSlots[i];
            if (slot->isEmpty != 0) {
                scale = fade * 0.4f * slot->scale * slot->imageFade * slot->alpha;
                if (scale > 0.005f) {
                    fx = ((f32)slot->screenX + 128.0f) * 0.0352f;
                    fy = ((f32)slot->screenY + 160.0f) * 0.02842f - 2.3f;
                    obj = gRogueLogoModels[i];
                    mat = (u8 *)obj->mat;
                    buildScaleMat34((f32 (*)[3])mat, scale, scale, scale);
                    rotateMat34X((f32 (*)[3])mat, 180.0f);
                    slot->logoSpin = slot->logoSpin + (slot->scale * 0.5f + 2.0f);
                    ang = floatModulo(slot->logoSpin, 180.0f) - 90.0f;
                    link = &obj->link;
                    absAngle = fabsfAsm(ang);
                    slot->logoSpin = slot->logoSpin + quadraticEaseInOut(absAngle / 90.0f) * 3.5f;
                    rotateMat34Y((f32 (*)[3])mat, ang);
                    rotateMat34Z((f32 (*)[3])mat, 180.0f);
                    translateMat34((f32 (*)[3])mat, fx, fy, 15.0f);
                    linkSaveSlotLogo(obj, link);
                }
            }
            i++;
        } while (i < 3);
    }
}

u8 handleGameSettingsMenu(u8, struct MenuView *, u8, u8, u8);

struct MenuView *setupMenuData(u8 kind, u8 port, u8 flags) {
    u8 n;
    struct ui_element_mk2 *v;

    n = 0;
    gCurrentMenuData.backMenu = kind;
    gCurrentMenuData.menuId = kind;
    gCurrentMenuData.baseY = 0x28;
    gCurrentMenuData.titleFade = 0.0f;
    gCurrentMenuData.pendingTitle = NULL;
    do {
        gCurrentMenuData.pos[n].x = 0;
        gCurrentMenuData.pos[n].y = 0;
        gCurrentMenuData.scale[n] = 1.0f;
        n++;
    } while (n < 8);
    gCurrentMenuData.pos[8].y = 0;
    gCurrentMenuData.pos[8].x = 0;
    gCurrentMenuData.cursor = 0;
    n = 0;
    switch (kind) {
    case 0:
        gCurrentMenuData.title = "";
        gCurrentMenuData.baseY = 0xA5;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA2);
        gCurrentMenuData.kind[n] = 1;
        gCurrentMenuData.entry[n] = 1;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA3);
        gCurrentMenuData.kind[n] = 1;
        gCurrentMenuData.entry[n] = 2;
        n++;
        gCurrentMenuData.pos[0].x = -0x9C;
        gCurrentMenuData.pos[1].x = -0x8F;
        break;
    case 1:
        gCurrentMenuData.title = getGameOrFrontText(0xA8);
        gCurrentMenuData.baseY = -0x23;
        gCurrentMenuData.text[n] = "";
        gCurrentMenuData.kind[n] = 3;
        n++;
        gCurrentMenuData.text[n] = "";
        gCurrentMenuData.kind[n] = 0;
        n++;
        gCurrentMenuData.text[n] = "";
        gCurrentMenuData.kind[n] = 0;
        n++;
        gCurrentMenuData.text[n] = "";
        gCurrentMenuData.kind[n] = 0;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA9);
        gCurrentMenuData.kind[n] = 9;
        n++;
        cycleAccountLabelText(&gCurrentMenuData);
        gCurrentMenuData.pos[2].x = -0x46;
        gCurrentMenuData.pos[3].x = 0x46;
        gCurrentMenuData.pos[0].y = 0x8C;
        gCurrentMenuData.pos[1].y = 0x87;
        gCurrentMenuData.pos[2].y = 0xBB;
        gCurrentMenuData.pos[3].y = 0x97;
        gCurrentMenuData.pos[4].y = 0x9F;
        gCurrentMenuData.scale[0] = 0.9f;
        gCurrentMenuData.scale[1] = 0.6f;
        gCurrentMenuData.scale[2] = 0.6f;
        gCurrentMenuData.scale[3] = 0.6f;
        break;
    case 2:
        gCurrentMenuData.backMenu = 0;
        gCurrentMenuData.title = getGameOrFrontText(0xA3);
        if (gGameSettings.cheatCodeFlags[0] & 0x180000) {
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAB);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 8;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAC);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 4;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xDB);
            gCurrentMenuData.kind[n] = 0x1A;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAD);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 7;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAE);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 3;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAF);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 6;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xB0);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 5;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
            gCurrentMenuData.kind[n] = 0x19;
            n++;
            gCurrentMenuData.baseY = 0x14;
            gCurrentMenuData.pos[8].y = 0xA;
            gCurrentMenuData.pos[7].y = 0x14;
            gCurrentMenuData.pos[6].y = 0x14;
            gCurrentMenuData.pos[5].y = 0x14;
            gCurrentMenuData.pos[4].y = 0x14;
        } else {
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAB);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 8;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAC);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 4;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAD);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 7;
            n++;
            gCurrentMenuData.text[n] = "ENHANCEMENTS";
            gCurrentMenuData.kind[n] = 0x1E;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAE);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 3;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xAF);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 6;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xB0);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 5;
            n++;
            gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
            gCurrentMenuData.kind[n] = 0x19;
            n++;
            gCurrentMenuData.baseY = 0x1E;
            gCurrentMenuData.pos[8].y = 0xA;
        }
        break;
    case 3:
        gCurrentMenuData.backMenu = 2;
        gCurrentMenuData.title = getGameOrFrontText(0xAE);
        n = handleGameSettingsMenu(port, &gCurrentMenuData, 3, n, 0);
        sprintf(gControllerSettingsTitle, "%s: %s", getGameOrFrontText(0xB2),
                getGameOrFrontText(languageTextIds[gGameSettings.languageSelect]));
        if ((u8)isViModeTypePal()) { // the caller masks the s32 result to u8
            gCurrentMenuData.text[n] = getGameOrFrontText(0xB2);
            gCurrentMenuData.kind[n] = 1;
            gCurrentMenuData.entry[n] = 9;
            n++;
        } else if (gGameSettings.cheatCodeFlags[0] & 0x180000) {
            gCurrentMenuData.text[n] = "ENHANCEMENTS";
            gCurrentMenuData.kind[n] = 0x1E;
            n++;
        } else {
            gCurrentMenuData.text[n] = "";
            n++;
        }
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB3);
        gCurrentMenuData.kind[n] = 0xE;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x19;
        n++;
        break;
    case 4:
        gCurrentMenuData.backMenu = 2;
        gCurrentMenuData.title = getGameOrFrontText(0xAC);
        gCurrentMenuData.baseY = -0x5A;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x19;
        n++;
        gCurrentMenuData.pos[0].y = 0xFA;
        break;
    case 8:
        gCurrentMenuData.backMenu = 2;
        gCurrentMenuData.title = getGameOrFrontText(biographies[gBiographyIndex].nameTextId);
        gCurrentMenuData.baseY = -0x28;
        if (gBiographyIndex > 0) {
            gCurrentMenuData.text[n] = "<<<";
            gCurrentMenuData.kind[n] = 7;
            n++;
        } else {
            gCurrentMenuData.text[n] = "";
            gCurrentMenuData.kind[n] = 0;
            n++;
        }
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 6;
        n++;
        if (gBiographyIndex < (u8)hasKasanMoorDefected(gMissionState.maxUnlockedLevel)) { // masked to u8 by the caller
            gCurrentMenuData.text[n] = ">>>";
            gCurrentMenuData.kind[n] = 8;
            n++;
        } else {
            gCurrentMenuData.text[n] = "";
            gCurrentMenuData.kind[n] = 0;
            n++;
        }
        gCurrentMenuData.pos[0].x = -0x80;
        gCurrentMenuData.pos[2].x = 0x80;
        gCurrentMenuData.pos[0].y = 0x10B;
        gCurrentMenuData.pos[1].y = 0xE7;
        gCurrentMenuData.pos[2].y = 0xC3;
        gCurrentMenuData.pos[8].x = biographies[gBiographyIndex].nameX + 0x80;
        gCurrentMenuData.pos[8].y = -0xA;
        {
            struct MenuView *m = &gCurrentMenuData;
            u8 sel;

            if (gBiographySlideDir != -1 && strlen(m->text[gBiographySlideDir]) != 0) {
                sel = gBiographySlideDir;
            } else {
                sel = 1;
            }
            m->cursor = sel;
        }
        break;
    case 5:
        gCurrentMenuData.backMenu = 2;
        getControllerSettingsTitle(gControllerSettingsTitle);
        gCurrentMenuData.title = gControllerSettingsTitle;
        gCurrentMenuData.baseY = -0x5A;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x19;
        n++;
        gCurrentMenuData.pos[0].y = 0x109;
        break;
    case 6:
        gCurrentMenuData.backMenu = 2;
        gCurrentMenuData.title = getGameOrFrontText(0xAF);
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB4);
        gCurrentMenuData.kind[n] = 0x15;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB5);
        gCurrentMenuData.kind[n] = 0x16;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB6);
        gCurrentMenuData.kind[n] = 0x17;
        n++;
        n = handleGameSettingsMenu(port, &gCurrentMenuData, 6, n, 0);
        gCurrentMenuData.text[n] = "";
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB3);
        gCurrentMenuData.kind[n] = 0xF;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x19;
        n++;
        break;
    case 7: {
        static char passcodeText[] = "12345678";

        gCurrentMenuData.backMenu = 2;
        gCurrentMenuData.title = getGameOrFrontText(0xAD);
        gCurrentMenuData.baseY = -0x19;
        gCurrentMenuData.text[n] = passcodeText;
        gCurrentMenuData.kind[n] = 0x14;
        n++;
        *(struct MenuDashString *)gCurrentMenuData.text[0] = *(struct MenuDashString *)"--------";
        gCurrentMenuData.text[n] = "";
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xB9);
        gCurrentMenuData.kind[n] = 0x12;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x13;
        n++;
        gCurrentMenuData.pos[2].y = 0x8E;
        gCurrentMenuData.pos[3].x = -4;
        gCurrentMenuData.pos[3].y = 0xA5;
        gCurrentMenuData.scale[0] = 1.4f;
        break;
    }
    case 9:
        gCurrentMenuData.backMenu = 3;
        gCurrentMenuData.title = getGameOrFrontText(0xB2);
        gCurrentMenuData.text[n] = getGameOrFrontText(0x7A);
        gCurrentMenuData.kind[n] = 0x18;
        gCurrentMenuData.entry[n] = 0;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0x7B);
        gCurrentMenuData.kind[n] = 0x18;
        gCurrentMenuData.entry[n] = 1;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0x7C);
        gCurrentMenuData.kind[n] = 0x18;
        gCurrentMenuData.entry[n] = 2;
        n++;
        if (!(flags & 8)) {
            gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
            gCurrentMenuData.kind[n] = 0x19;
            n++;
        }
        break;
    case 10:
        gCurrentMenuData.title = getGameOrFrontText(0xDB);
        gCurrentMenuData.text[n] = getGameOrFrontText(0xDC);
        gCurrentMenuData.kind[n] = 1;
        gCurrentMenuData.entry[n] = 0xB;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xDD);
        gCurrentMenuData.kind[n] = 1;
        gCurrentMenuData.entry[n] = 0xC;
        n++;
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 0x19;
        n++;
        gCurrentMenuData.scale[0] = 0.9f;
        gCurrentMenuData.scale[1] = 0.9f;
        gCurrentMenuData.scale[2] = 0.9f;
        break;
    case 11:
        gCurrentMenuData.title = "";
        gCurrentMenuData.backMenu = 0xA;
        gCurrentMenuData.text[n] = "<<<";
        gCurrentMenuData.kind[n] = 0x1B;
        n++;
        gCurrentMenuData.text[n] = gConcertHallSongTitle;
        gCurrentMenuData.kind[n] = 0x1D;
        n++;
        gCurrentMenuData.text[n] = ">>>";
        gCurrentMenuData.kind[n] = 0x1C;
        n++;
        rs_strcpy((char *)gCurrentMenuData.text[1], (char *)concertHallSongs[gConcertHallDisplayIndex].name);
        gCurrentMenuData.pos[0].x = -0xC8;
        gCurrentMenuData.pos[0].y = 0x7D;
        gCurrentMenuData.pos[1].y = 0x59;
        gCurrentMenuData.pos[2].x = 0xC8;
        gCurrentMenuData.pos[2].y = 0x35;
        gCurrentMenuData.cursor = 2;
        gCurrentMenuData.scale[0] = 0.9f;
        gCurrentMenuData.scale[1] = 0.9f;
        gCurrentMenuData.scale[2] = 0.9f;
        break;
    case 12:
        gCurrentMenuData.title = "";
        gCurrentMenuData.text[n] = getGameOrFrontText(0xA4);
        gCurrentMenuData.kind[n] = 1;
        gCurrentMenuData.entry[n] = 0xA;
        n++;
        break;
    }
    gCurrentMenuData.count = n;
    gCurrentMenuData.activeRows = 0;
    n = 0;
    if (gCurrentMenuData.count != 0) {
        do {
            if (strlen(gCurrentMenuData.text[n]) != 0) {
                gCurrentMenuData.activeRows |= 1 << n;
            }
            n++;
        } while (n < gCurrentMenuData.count);
    }
    while (!((gCurrentMenuData.activeRows >> gCurrentMenuData.cursor) & 1) ||
           gCurrentMenuData.kind[gCurrentMenuData.cursor] == 0) {
        gCurrentMenuData.cursor++;
    }
    n = 0;
    if (gCurrentMenuData.count != 0) {
        do {
            if ((gCurrentMenuData.activeRows >> n) & 1) {
                s32 y = gCurrentMenuData.pos[n].y;

                if (gCurrentMenuData.kind[n] == 0x19) {
                    y += 0x12;
                }
                gCurrentMenuData.pos[n].y = y;
            }
            n++;
        } while (n < gCurrentMenuData.count);
    }
    layoutMenuRowTexts(&gCurrentMenuData, (1 << gCurrentMenuData.count) - 1, 1);
    setFontText(5, gCurrentMenuData.title, 9, (s16)(gCurrentMenuData.pos[8].x - 0x100),
                               (s16)(gCurrentMenuData.pos[8].y +
                                     ((u16)gCurrentMenuData.baseY - 0x48 - gCurrentMenuData.count * 0x12)));
    setFontTextColor(5, 9, &mainMenuBrightYellowColor);
    v = getFontTextElement(5, 9);
    gCurrentMenuData.titleX = v->xpos;
    gCurrentMenuData.titleY = v->ypos;
    gCurrentMenuData.shadowOffset = 0.0f;
    setFontText(5, gCurrentMenuData.text[0], 8,
                               (s16)((f32)gCurrentMenuData.pos[0].x + -256.0f),
                               (s16)((f32)(gCurrentMenuData.baseY - gCurrentMenuData.count * 0x12) +
                                          gCurrentMenuData.shadowOffset + (f32)gCurrentMenuData.pos[0].y));
    setFontTextAlpha(5, 8, 0);
    setFontText(5, gCurrentMenuData.title, 0xA, (s16)(gCurrentMenuData.pos[8].x - 0x100),
                               (s16)(gCurrentMenuData.pos[8].y +
                                     ((u16)gCurrentMenuData.baseY - 0x48 - gCurrentMenuData.count * 0x12)));
    setFontTextAlpha(5, 0xA, 0);
    return &gCurrentMenuData;
}

u8 handleGameSettingsMenu(u8 port, struct MenuView *view, u8 group, u8 row, u8 page) {
    u32 i;
    struct SettingsMenuEntry *entry;
    u16 text;
    char *str;
    s32 slot;

    i = 0;
    do {
        entry = &gameSettingsMenuEntries[i];
        if ((entry->bit != 0 || entry->useGlobalFlags == 0 || gGameSettings.expansionPakPresent != 0) && entry->group == group && page == entry->page) {
            if (entry->useGlobalFlags == 0) {
                if (gGameSettings.unlockAndSettingsFlags[port] & (1 << entry->bit)) {
                    text = entry->onTextId;
                } else {
                    text = entry->offTextId;
                }
            } else {
                if (gGameSettings.unlockAndSettingsFlags[1] & (1 << entry->bit)) {
                    text = entry->onTextId;
                } else {
                    text = entry->offTextId;
                }
            }
            str = getGameOrFrontText(text);
            slot = row;
            row++;
            view->text[slot] = str;
            view->kind[slot] = 5;
            view->entry[slot] = i;
        }
        i++;
    } while (i < 7);
    return row;
}

#define CLAMP_BYTE(x) (((x) >= 0) ? (((x) > 255) ? 255 : (x)) : 0)

void updateMenuPerFrame(struct MenuView *view, f32 dt, f32 fade, u8 setAlpha, u8 slideIn) {
    struct rgba color;
    struct rgba *rowColor;
    struct ui_element_mk2 *e;
    struct ui_element_mk2 *src;
    struct ui_element *back;
    s16 red;
    s16 green;
    s16 blue;
    u8 alpha;
    u8 flip;
    u16 i;
    f32 slide;
    f32 wave;
    f32 ease;
    f32 shade;

    view->highlightPhase += dt + dt;
    wave = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
    red = mainMenuBrightYellowColor.r + fade * wave * 20.0f - 20.0f;
    wave = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
    green = mainMenuBrightYellowColor.g + fade * wave * 55.0f - 55.0f;
    wave = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
    blue = mainMenuBrightYellowColor.b + fade * wave * 10.0f;
    red = CLAMP_BYTE(red);
    green = CLAMP_BYTE(green);
    blue = CLAMP_BYTE(blue);
    color.r = red;
    color.g = green;
    color.b = blue;
    slide = 250.0f;
    flip = 0;
    alpha = quadraticEaseInOut(fade) * 254.0f;
    if (slideIn == 1) {
        // needed to match: the do/while(0) raises e's global-alloc priority (one loop-depth weight) above
        // src's, so e takes s1 and src s2 in the drop-shadow copies below
        do {
            e = getFontTextElement(5, 9);
            ease = quadraticEaseInOut(1.0f - fade);
            e->xpos = view->titleX + (flip ? -ease : ease) * slide;
        } while (0);
        flip ^= 1;
        slide += 50.0f;
        if (view->menuId == 8) {
            shade = (1.0f - quadraticEaseInOut(gBiographyPaging ? 1.0f : fade) / 1.75f) * 255.0f;
            back = getTextureContextUiElement(gMenuBackgroundImage);
            back->flags |= 2;
            back->rgba.r = shade;
            back->rgba.g = shade;
            back->rgba.b = shade;
            back->rgba.a = 255;
        }
    }
    for (i = 0; i < view->count; i++) {
        if ((view->activeRows >> i) & 1) {
            rowColor = &mainMenuDimYellowColor;
            if (i == view->cursor) {
                rowColor = &color;
            }
            if (view->kind[i] == 0) {
                rowColor = &mainMenuBrightYellowColor;
            }
            if (view->menuId == 1 && view->cursor == 0 && i == 1) {
                rowColor = &color;
            }
            setFontTextColor(5, i, rowColor);
            if (setAlpha == 1) {
                setFontTextAlpha(5, i, alpha);
                if (slideIn == 1) {
                    e = getFontTextElement(5, i);
                    ease = quadraticEaseInOut(1.0f - fade);
                    e->xpos = view->animX[i] + (flip ? -ease : ease) * slide;
                    flip ^= 1;
                    slide += 50.0f;
                }
            }
        }
    }
    if (view->shadowOffset < 5.0f || fade < 1.0f) {
        view->shadowOffset += dt * 14.0f;
        if (view->shadowOffset >= 5.0f) {
            view->shadowOffset = 5.0f;
        }
        e = getFontTextElement(5, 10);
        src = getFontTextElement(5, 9);
        zmemcpy(e, src, sizeof(*e));
        wave = fade * 5.0f;
        e->xpos = src->xpos + wave;
        e->ypos = src->ypos + wave;
        e->rgba = mainMenuBlackColor;
        e = getFontTextElement(5, 8);
        src = getFontTextElement(5, view->cursor);
        zmemcpy(e, src, sizeof(*e));
        e->xpos = src->xpos + view->shadowOffset;
        e->ypos = src->ypos + view->shadowOffset;
        e->rgba = mainMenuBlackColor;
    }
    setFontTextAlpha(5, 8, fade * 85.0f * (getFontTextElement(5, view->cursor)->rgba.a / 255.0f));
    setFontTextAlpha(5, 10, fade * 85.0f);
    setFontTextAlpha(5, 9, alpha);
}

// Both label pairs go through this helper: the inlined copy of the call result is what lets the
// scheduler put `li a0,5` before `move s0,v0` as the target has it.
static inline void setTitleTextPair(struct MenuView *view, u16 textId, u16 shadowId) {
    struct ui_element_mk2 *title = getFontTextElement(5, 9);

    setFontText(5, view->pendingTitle, textId, -0x100, title->ypos);
    setFontText(5, view->pendingTitle, shadowId, -0xFB, title->ypos + 5.0f);
}

void crossfadeMenuTitle(struct MenuView *view, f32 dt) {
    if (view->pendingTitle != NULL && view->titleFade == 0.0f) {
        setTitleTextPair(view, 0xB, 0xC);
        scaleFontTextAboutCenter(5, 0xB, 1.0f);
        setFontTextColor(5, 0xB, &mainMenuBrightYellowColor);
        view->titleFade = 1.0f;
    }
    if (view->titleFade > 0.0f) {
        view->titleFade -= dt;
        if (view->titleFade < 0.0f) {
            view->titleFade = 0.0f;
        }
        setFontTextAlpha(5, 9, view->titleFade * 254.0f);
        setFontTextAlpha(5, 10, view->titleFade * 85.0f);
        setFontTextAlpha(5, 11, (1.0f - view->titleFade) * 254.0f);
        setFontTextAlpha(5, 12, (1.0f - view->titleFade) * 85.0f);
        if (view->titleFade == 0.0f) {
            setTitleTextPair(view, 9, 10);
            setFontTextAlpha(5, 9, 0xFE);
            setFontTextAlpha(5, 10, 0x55);
            setFontTextAlpha(5, 11, 0);
            setFontTextAlpha(5, 12, 0);
            view->pendingTitle = NULL;
        }
    }
}

void setupConfirmPromptRows(struct MenuView *view, u16 promptKind, u8 defaultYes) {
    u32 i;
    u16 idx;
    struct ui_element_mk2 *elem;
    s32 bit;

    view->text[2] = getGameOrFrontText(0xBA);
    view->text[3] = getGameOrFrontText(0xBC);
    view->text[4] = getGameOrFrontText(0xBD);
    view->kind[3] = 0xB;
    view->kind[4] = 0xC;
    view->pos[3].x = -0x34;
    view->pos[4].x = 0x34;
    view->pos[2].y = 0x98;
    view->pos[3].y = 0xA2;
    view->kind[0] = promptKind;
    view->kind[2] = 0;
    view->pos[2].x = 0;
    view->pos[4].y = 0x7E;
    view->scale[2] = 1.0f;
    view->scale[3] = 0.8f;
    view->scale[4] = 0.8f;
    view->cursor = defaultYes ? 3 : 4;
    view->activeRows |= 0x1C;
    for (i = 0; i < view->count; i++) {
        bit = 1 << i;
        if (bit & 0x1C) {
            idx = i;
            setFontText(5, view->text[i], idx, (s16)((u16)view->pos[i].x - 0x100), (s16)((u16)view->pos[i].y + (view->baseY + (i * 0x24 - view->count * 0x12))));
            scaleFontTextAboutCenter(5, idx, view->scale[i]);
            elem = getFontTextElement(5, idx);
            view->animX[i] = elem->xpos;
            view->animY[i] = elem->ypos;
        }
    }
    view->shadowOffset = 0;
}

struct MenuView *saveMenuAndShowConfirmPrompt(struct MenuView *view) {
    u32 i;
    s32 mask;
    struct ui_element_mk2 *elem;

    zmemcpy(&gSavedMenuData, view, sizeof(gSavedMenuData));
    view->text[0] = getGameOrFrontText(0xBA);
    view->text[1] = getGameOrFrontText(0xBC);
    view->text[2] = getGameOrFrontText(0xBD);
    view->kind[1] = 0x10;
    view->kind[2] = 0x11;
    view->pos[1].x = -0x34;
    view->pos[2].x = 0x34;
    view->pos[0].y = 0x25;
    view->pos[1].y = 0x2F;
    view->pos[2].y = 0xB;
    view->cursor = 2;
    view->kind[0] = 0;
    view->pos[0].x = 0;
    view->activeRows = 7;
    view->scale[0] = 1.1f;
    view->scale[1] = 0.9f;
    view->scale[2] = 0.9f;
    mask = 7;
    for (i = 0; i < view->count; i++) {
        if (mask & (1 << i)) {
            setFontText(5, view->text[i], (u16)i, (s16)((u16)view->pos[i].x - 0x100), (s16)((u16)view->pos[i].y + (view->baseY + (i * 0x24 - view->count * 0x12))));
            scaleFontTextAboutCenter(5, (u16)i, view->scale[i]);
            setFontTextAlpha(5, (u16)i, 0);
            elem = getFontTextElement(5, (u16)i);
            view->animX[i] = elem->xpos;
            view->animY[i] = elem->ypos;
        }
    }
    view->shadowOffset = 0;
    return &gSavedMenuData;
}

void setupAccountSelectRows(struct MenuView *view) {
    u32 row;
    u16 id;
    struct ui_element_mk2 *elem;
    u32 bit;

    view->text[4] = getGameOrFrontText(0xA9);
    cycleAccountLabelText(view);
    view->kind[0] = 3;
    view->kind[4] = 9;
    view->pos[2].x = -0x46;
    view->pos[3].x = 0x46;
    view->pos[2].y = 0xBB;
    view->pos[3].y = 0x97;
    view->kind[2] = 0;
    view->kind[3] = 0;
    view->pos[4].x = 0;
    view->pos[4].y = 0x9F;
    view->cursor = 0;
    view->scale[2] = 0.6f;
    view->scale[3] = 0.6f;
    view->scale[4] = 1.0f;
    for (row = 0; row < view->count; row++) {
        bit = 1 << row;
        if (bit & 0x1F) {
            id = row;
            setFontText(5, view->text[row], id, (s16)((u16)view->pos[row].x - 0x100), (s16)((u16)view->pos[row].y + (view->baseY + (row * 0x24 - view->count * 0x12))));
            scaleFontTextAboutCenter(5, id, view->scale[row]);
            elem = getFontTextElement(5, id);
            view->animX[row] = elem->xpos;
            view->animY[row] = elem->ypos;
        }
    }
    view->shadowOffset = 0;
}

void refreshSettingToggleTexts(struct MenuView *view, u8 port) {
    u32 i;
    u32 idx;
    s32 text;
    u8 isOn;

    for (i = 0; i < 8; i++) {
        if (view->kind[i] == 5) {
            idx = view->entry[i];
            if (gameSettingsMenuEntries[idx].useGlobalFlags == 1) {
                isOn = gGameSettings.unlockAndSettingsFlags[1] & (1 << gameSettingsMenuEntries[idx].bit);
                if (gameSettingsMenuEntries[idx].bit == 4) {
                    if (gSpeechMuted != 0) {
                        isOn = 1;
                    }
                }
                if (isOn) {
                    text = gameSettingsMenuEntries[idx].onTextId;
                } else {
                    text = gameSettingsMenuEntries[idx].offTextId;
                }
            } else {
                if (gGameSettings.unlockAndSettingsFlags[port] & (1 << gameSettingsMenuEntries[idx].bit)) {
                    text = gameSettingsMenuEntries[idx].onTextId;
                } else {
                    text = gameSettingsMenuEntries[idx].offTextId;
                }
            }
            view->text[i] = getGameOrFrontText(text);
            setFontText(5, view->text[i], (u16)i, -0x100, (s16)(view->baseY + (i * 0x24 - view->count * 0x12)));
        }
    }
}

struct ScreenWipeGrid {
    u8 pad0[offsetof(struct ui_element, texture_count)];
    u16 tileCols;
    u16 tileRows;
    u16 *tileTextureIds;
};

struct ScreenWipeImage {
    u8 pad0[offsetof(struct TextureContext, uiElement)];
    struct ScreenWipeGrid *uiElement;
    u8 pad10[offsetof(struct TextureContext, tileTextureIds) - offsetof(struct TextureContext, uiElement) - sizeof(void *)];
    u16 *tileTextureIds;
};

struct ScreenWipe {
    f32 progress;
    struct ScreenWipeImage *oldImage;
    struct ScreenWipeImage *newImage;
    u8 direction;
    u8 padD[3];
    s32 lastColumn;
};

struct ScreenWipeState;
void updateScreenWipeMesh(struct ScreenWipeState *);

static s32 rs64WipeSwapColumn(s32 column, s32 columns, s32 sides, u8 direction) {
    s32 last = direction == 0 ? columns - 1 : 0;
    s32 past = direction == 0 ? column - last : last - column;

    if (sides == 0 || past < 0) {
        return column;
    }
    return past == sides ? last : -1;
}

static void rs64WipeMilestone(f32 progress, f32 step, s32 columns) {
    if (progress < 1.5f && progress + step >= 1.5f) {
        rs64_milestone("wipe_entering");
    }
    if (progress < 3.625f && progress + step >= 3.625f) {
        rs64_milestone("wipe_moving");
    }
    if (progress < columns + 1.5f && progress + step >= columns + 1.5f) {
        rs64_milestone("wipe_leaving");
    }
}

s32 stepScreenWipe(struct ScreenWipe *wipe, f32 dt) {
    s32 columns;
    u8 finished;
    s32 column;
    s32 sides;
    f32 step;
    u16 i;
    u16 t;

    columns = wipe->oldImage->uiElement->tileCols;
    finished = 0;
    updateScreenWipeMesh((struct ScreenWipeState *)wipe);
    sides = rs64_wipe_side_columns(columns);
    step = dt * 10.5f;
    if (sides != 0) {
        step *= (f32)(columns + 2 + 2 * sides) / (f32)(columns + 2);
        step = step > 1.0f ? 1.0f : step;
    }
    rs64WipeMilestone(wipe->progress - sides, step, columns);
    wipe->progress += step;
    switch (wipe->direction) {
    case 0:
        column = rs64WipeSwapColumn((s32)wipe->progress - 2 - sides, columns, sides, 0);
        if (column != wipe->lastColumn && column >= 0 && column < columns) {
            for (i = 0; i < wipe->oldImage->uiElement->tileRows; i++) {
                t = wipe->oldImage->uiElement->tileTextureIds[i * columns + column];
                wipe->oldImage->uiElement->tileTextureIds[i * columns + column] = wipe->newImage->uiElement->tileTextureIds[i * columns + column];
                wipe->newImage->uiElement->tileTextureIds[i * columns + column] = t;
                t = wipe->oldImage->tileTextureIds[i * columns + column];
                wipe->oldImage->tileTextureIds[i * columns + column] = wipe->newImage->tileTextureIds[i * columns + column];
                wipe->newImage->tileTextureIds[i * columns + column] = t;
            }
            wipe->lastColumn = column;
        }
        if ((s32)wipe->progress - 2 >= columns + 2 * sides) {
            finished = 1;
        }
        break;
    case 1:
        { s32 m = columns + 1; column = rs64WipeSwapColumn(m + sides - (s32)wipe->progress, columns, sides, 1); }
        if (column != wipe->lastColumn && column >= 0 && column < columns) {
            for (i = 0; i < wipe->oldImage->uiElement->tileRows; i++) {
                t = wipe->oldImage->uiElement->tileTextureIds[i * columns + column];
                wipe->oldImage->uiElement->tileTextureIds[i * columns + column] = wipe->newImage->uiElement->tileTextureIds[i * columns + column];
                wipe->newImage->uiElement->tileTextureIds[i * columns + column] = t;
                t = wipe->oldImage->tileTextureIds[i * columns + column];
                wipe->oldImage->tileTextureIds[i * columns + column] = wipe->newImage->tileTextureIds[i * columns + column];
                wipe->newImage->tileTextureIds[i * columns + column] = t;
            }
            wipe->lastColumn = column;
        }
        if ((s32)wipe->progress - 2 >= columns + 2 * sides) {
            finished = 1;
        }
        break;
    }
    return finished;
}

struct ScreenWipeMeshBlob *allocScreenWipeMesh(void) {
    struct ScreenWipeMeshBlob *obj;
    struct ScreenWipeQuad *quad;
    u32 i;

    obj = rs_malloc(sizeof(*obj), 0);
    rs_memset(obj, 0, sizeof(*obj));
    setMat34Identity(obj->node.mtx);
    obj->node.meshdef1_pointer = &obj->mesh;
    obj->mesh.facegroup_pointer = &obj->group;
    obj->mesh.vertex_pointers[0] = (struct vertex *)obj->verts;
    obj->mesh.vertex_counts[0] = 0xC0;
    obj->group.face_offset = (struct face *)obj->quads;
    obj->mesh.flags = 0x08260001;
    obj->group.face_count = 0x30;
    for (i = 0; i < 0x30; i++) {
        quad = &obj->quads[i];
        quad->vert1 = i * 4 + 1;
        quad->vert2 = i * 4 + 3;
        quad->vert3 = i * 4 + 2;
        quad->flags = 0x9E;
        quad->layout = 0x0D0C9005;
        quad->material = 0xFFFF0000;
        quad->vert0 = i * 4;
        quad->texT0 = 0;
        quad->texT1 = 0;
        quad->texT2 = 0x1000;
        quad->texT3 = 0x1000;
        quad->color0 = quad->color1 = quad->color2 = quad->color3 = mainMenuWhiteColor;
    }
    return obj;
}

static void rs64WipeSides(struct ScreenWipeQuad *rec, struct ScreenWipeVec3 *v, s32 part, s32 column, s32 columns, s32 sides, u8 direction) {
    s32 tile = column < 0 ? 0 : column >= columns ? columns - 1 : column;
    s16 s = (column - tile) * 0x1000;
    s32 from = column;
    s32 to = column + 1;

    rec->texS0 += s;
    rec->texS1 += s;
    rec->texS2 += s;
    rec->texS3 += s;
    if (part != 2) {
        return;
    }
    if (direction == 0) {
        if (column <= 0) {
            from = column < -sides ? column : -sides;
        } else if (column >= columns && column < columns + sides) {
            from = columns - 1;
        }
        v[0].x = v[2].x = from - columns * 0.5f;
        rec->texS0 = rec->texS3 = (from - tile) * 0x1000;
    } else {
        if (column >= columns - 1) {
            to = column >= columns + sides ? column + 1 : columns + sides;
        } else if (column < 0 && column >= -sides) {
            to = 1;
        }
        v[1].x = v[3].x = to - columns * 0.5f;
        rec->texS1 = rec->texS2 = (to - tile) * 0x1000;
    }
}

void updateScreenWipeMesh(struct ScreenWipeState *state) {
    struct ScreenWipeHandle *obj = (struct ScreenWipeHandle *)state;
    u32 start;
    u32 count;
    f32 rowY;
    f32 colX;
    s32 step;
    struct ScreenWipeMeshBlob *mesh;
    struct ui_element *grid;
    struct ui_element *src;
    u32 n;
    s32 vi;
    s32 mode;
    s32 sides;
    f32 progress;

    start = 0;
    rowY = 0.0f;
    step = 0;
    count = 0;
    mesh = obj->mesh;
    grid = ((struct TextureContext *)obj->oldImage)->uiElement;
    colX = rowY;
    src = ((struct TextureContext *)obj->newImage)->uiElement;
    mode = obj->direction;
    sides = rs64_wipe_side_columns(grid->texture_count);
    progress = obj->progress - sides;
    if (mode != 1) {
        if (mode < 2) {
            if (mode == 0) {
                u16 h = grid->tileRows;
                rowY = -(f32)h * 0.5f;
                step = 1;
                count = h * 3;
                start = (s32)obj->progress - sides;
                start -= 1;
                colX = ((-(f32)grid->texture_count * 0.5f) + progress) - 1.0f;
            }
        }
    } else {
        u16 h = grid->tileRows;
        u16 w = grid->texture_count;
        rowY = -(f32)h * 0.5f;
        step = -1;
        colX = ((f32)w * 0.5f) - progress;
        count = h * 3;
        start = (s32)obj->progress - sides;
        start = w - start;
    }
    vi = 0;
    n = vi;
    mesh->count = count;
    mesh->mesh.vertex_counts[0] = count * 4;
    mesh->group.face_count = count;
    if (count != 0) {
        struct ScreenWipeQuad *rec;
        do {
            u32 idx = start;
            u32 q = n / 3;
            s32 column;
            u16 w;
            s32 i;
            s32 k;
            f32 fr;
            s16 x;
            u8 y;

            rec = &mesh->quads[n];
            if (n % 3 == 1) {
                idx += step;
            }
            w = grid->texture_count;
            column = idx;
            if (sides != 0 && column < 0) {
                idx = 0;
            } else if (idx >= w) {
                idx = w - 1;
            }
            idx += q * w;
            rec->material = src->texture_id_pointer[idx] << 16;
            for (i = 0; i < 2; i++) {
                for (k = 0; k < 2; k++) {
                    mesh->verts[vi + k + i * 2].y = rowY + (f32)i;
                    mesh->verts[vi + k + i * 2].z = 0.0f;
                    mesh->verts[vi + k + i * 2].x = colX + (f32)k;
                }
            }
            if (colX < 0.0f) {
                k = (s32)colX;
            } else {
                k = (s32)(colX + 1.0f);
            }
            fr = (colX - (f32)k) + 1.0f;
            switch (obj->direction) {
            case 0:
                x = (u32)(fr * 4096.0f);
                y = (u32)(fr * 255.0f);
                switch (n % 3) {
                case 2:
                    mesh->verts[vi].x = (f32)(k - 1);
                    mesh->verts[vi + 2].x = (f32)(k - 1);
                    mesh->verts[vi + 1].x -= 1.0f;
                    mesh->verts[vi + 3].x -= 1.0f;
                    rec->texS0 = 0;
                    rec->texS1 = x;
                    rec->texS2 = x;
                    rec->texS3 = 0;
                    rec->color3.a = 0xFF;
                    rec->color2.a = 0xFF;
                    rec->color1.a = 0xFF;
                    rec->color0.a = 0xFF;
                    break;
                case 0:
                    mesh->verts[vi + 1].x = (f32)k;
                    mesh->verts[vi + 3].x = (f32)k;
                    rec->texS0 = x;
                    rec->texS1 = 0x1000;
                    rec->texS2 = 0x1000;
                    rec->texS3 = x;
                    rec->color0.a = 0xFF;
                    rec->color1.a = y;
                    rec->color2.a = y;
                    rec->color3.a = 0xFF;
                    break;
                case 1:
                    mesh->verts[vi].x = (f32)k;
                    mesh->verts[vi + 2].x = (f32)k;
                    rec->texS0 = 0;
                    rec->texS1 = x;
                    rec->texS2 = x;
                    rec->texS3 = 0;
                    rec->color0.a = y;
                    rec->color1.a = 0;
                    rec->color2.a = 0;
                    rec->color3.a = y;
                    break;
                }
                break;
            case 1:
                x = (u32)((1.0f - fr) * 4096.0f);
                y = (u32)((1.0f - fr) * 255.0f);
                switch (n % 3) {
                case 2:
                    mesh->verts[vi + 1].x = (f32)(k + 1);
                    mesh->verts[vi + 3].x = (f32)(k + 1);
                    mesh->verts[vi].x += 1.0f;
                    mesh->verts[vi + 2].x += 1.0f;
                    rec->texS0 = 0x1000 - x;
                    rec->texS1 = 0x1000;
                    rec->texS2 = 0x1000;
                    rec->texS3 = 0x1000 - x;
                    rec->color3.a = 0xFF;
                    rec->color2.a = 0xFF;
                    rec->color1.a = 0xFF;
                    rec->color0.a = 0xFF;
                    break;
                case 0:
                    mesh->verts[vi].x = (f32)k;
                    mesh->verts[vi + 2].x = (f32)k;
                    rec->texS0 = 0;
                    rec->texS1 = 0x1000 - x;
                    rec->texS2 = 0x1000 - x;
                    rec->texS3 = 0;
                    rec->color0.a = y;
                    rec->color1.a = 0xFF;
                    rec->color2.a = 0xFF;
                    rec->color3.a = y;
                    break;
                case 1:
                    mesh->verts[vi + 1].x = (f32)k;
                    mesh->verts[vi + 3].x = (f32)k;
                    rec->texS0 = 0x1000 - x;
                    rec->texS1 = 0x1000;
                    rec->texS2 = 0x1000;
                    rec->texS3 = 0x1000 - x;
                    rec->color0.a = 0;
                    rec->color1.a = y;
                    rec->color2.a = y;
                    rec->color3.a = 0;
                    break;
                }
                break;
            }
            if (sides != 0) {
                rs64WipeSides(rec, &mesh->verts[vi], n % 3, column, w, sides, obj->direction);
            }
            if (n % 3 == 2) {
                colX += 0.0f; // matching artifact: no effect, but the target has the add
                rowY += 1.0f;
            }
            vi += 4;
            n++;
        } while (n < count);
    }
}

struct ControllerLabel *allocControllerLabelLines(void) {
    f32 side[4];
    f32 dir[4];
    f32 zAxis[4];
    f32 start[4];
    f32 end[4];
    struct ControllerLabel *labels;
    struct ControllerLabel *label;
    struct ControllerLabelLayout *layout;
    struct ControllerLabelFace *face;
    f32 (*quad)[3];
    f32 (*line)[3];
    u32 n;
    s32 i;

    labels = rs_malloc(sizeof(*labels) * 14, 0);
    rs_memset(labels, 0, sizeof(*labels) * 14);
    for (n = 0; n < 14; n++) {
        layout = &controllerLabelLayout[n];
        label = &labels[n];
        label->node.meshdef1_pointer = &label->mesh;
        label->mesh.flags = 0x60009;
        label->mesh.vertex_counts[0] = 8;
        label->mesh.facegroup_pointer = &label->group;
        label->mesh.vertex_pointers[0] = (struct vertex *)label->verts;
        label->group.face_offset = (struct face *)label->faces;
        label->group.face_count = 2;
        label->textX = layout->textX;
        label->textY = layout->textY - 224.0f + 64.0f;
        label->endX = layout->endX;
        label->endY = layout->endY;
        label->startX = layout->startX;
        label->startY = layout->startY;
        start[0] = label->startX;
        start[1] = label->startY;
        end[0] = label->textX * 0.015625f + label->endX;
        end[1] = label->textY * 0.03125f + label->endY;
        dir[0] = (end[0] - start[0]) * 0.35664f;
        dir[1] = (end[1] - start[1]) * 0.14275f;
        dir[2] = 0.0f;
        normalize_vector(dir);
        zAxis[0] = 0.0f;
        zAxis[1] = 0.0f;
        zAxis[2] = 1.0f;
        vec3Cross(side, dir, zAxis);
        side[0] = side[0] * 0.005f * 2.803948f;
        side[1] = side[1] * 0.005f * 7.0052543f;
        line = &label->verts[4];
        line[0][0] = start[0] - side[0];
        line[0][1] = start[1] - side[1];
        line[1][0] = start[0] + side[0];
        line[1][1] = start[1] + side[1];
        line[2][0] = end[0] - side[0];
        line[2][1] = end[1] - side[1];
        line[3][0] = end[0] + side[0];
        line[3][1] = end[1] + side[1];
        quad = label->verts;
        quad[0][0] = start[0] - 0.04f;
        quad[0][1] = start[1] - 0.08f;
        quad[1][0] = start[0] + 0.04f;
        quad[1][1] = start[1] - 0.08f;
        quad[2][0] = start[0] - 0.04f;
        quad[2][1] = start[1] + 0.08f;
        quad[3][0] = start[0] + 0.04f;
        quad[3][1] = start[1] + 0.08f;
        buildScaleMat34(label->node.mtx, 0.35664f, 0.14275f, 1.0f);
        translateMat34(label->node.mtx, 0.0f, 0.083333336f, 2.41421f);
        for (i = 0; i < 2; i++) {
            face = &label->faces[i];
            face->flags = 0x9E & ~0x14;
            face->layout = 0x0D0C9005;
            face->material = 0;
            face->vert[0] = i * 4;
            face->vert[1] = i * 4 + 1;
            face->vert[2] = i * 4 + 3;
            face->vert[3] = i * 4 + 2;
            face->color[0] = mainMenuGreyColor;
            face->color[1] = mainMenuGreyColor;
            face->color[2] = mainMenuGreyColor;
            face->color[3] = mainMenuGreyColor;
        }
    }
    return labels;
}

void buildControllerButtonLabels(struct ControllerLabel *labels, u8 setting) {
    s32 usedActions[14];
    u32 i;
    s32 *p;
    struct ControllerLabel *q;
    struct ControllerLabel *labelBase;
    u16 *buttons;
    u32 n;
    u16 action;
    u16 labelIdx;
    u16 button;
    s32 actionIdx;
    u32 j;
    struct ControllerButtonLabelSlot *map;
    s32 *used;
    s32 actionBit;
    char *text;
    s32 len;
    u16 id;
    s32 mask;
    s16 glyphTotal;
    struct ui_element_mk2 *first;
    struct ui_element_mk2 *cur;
    s32 k;
    f32 dy;
    f32 labelY;
    f32 labelX;
    f32 dx;
    s16 *offset;
    u32 glyphs;
    s32 glyphStart;

    labelBase = labels;
    buttons = controllerSettingTables[setting]->asArray;
    i = 0;
    p = usedActions;
    do {
        *p = 0;
        labels->text[0] = 0;
        labels++;
        i++;
        p++;
    } while (i < 14);
    setTextLayout(1, 0, 0);

    n = 0;
    while (1) {
        action = controllerLabelActionOrder[n];
        n++;
        if (action == 0xFFFF) {
            break;
        }
        labelIdx = 0xFFFF;
        button = buttons[action];
        for (j = 0; j < 14; j++) {
            map = &controllerButtonLabelSlots[j];
            if (map->buttonMask == button) {
                labelIdx = map->labelSlot;
                break;
            }
        }
        actionIdx = action;
        actionBit = 1 << actionIdx;
        used = &usedActions[labelIdx];
        if (actionBit & *used) {
            continue;
        }
        text = labelBase[labelIdx].text;
        len = strlen(text);
        if (len != 0) {
            text[len] = '/';
            len++;
        }
        rs_strcpy((char *)(text + len), (char *)getGameOrFrontText(controllerActionTextIds[actionIdx]));
        mask = *used | actionBit;
        *used = mask;
        if ((0xE00 >> actionIdx) & 1) {
            *used = mask | 0xE00;
        }
    }
    i = 0;
    do {
        id = i;
        q = &labelBase[i];
        labelX = q->textX;
        labelY = q->textY + 16.0f;
        setFontText(8, q->text, id, (s16)(s32)labelX, (s16)(s32)labelY);
        setFontTextColor(8, id, &mainMenuGreyColor);
        setFontTextAlpha(8, id, 0);
        scaleFontTextAboutCenter(8, id, 1.0f);
        i++;
    } while (i < 14);
    glyphTotal = 0;
    first = getFontTextElement(8, 0);

    i = 0;
    do {
        cur = getFontTextElement(8, i);
        glyphStart = (u16)glyphTotal;
        glyphs = cur->texture_count;
        zmemcpy((u8 *)gControllerLabelGlyphIds + glyphStart * 2, (u8 *)cur->texture_id_pointer, glyphs * 2);
        zmemcpy((u8 *)gControllerLabelGlyphOffsets + glyphStart * 4, (u8 *)cur->xy_offset_pointer, cur->texture_count * 4);
        if (i != 0) {
            dx = cur->xpos - first->xpos;
            dy = cur->ypos - first->ypos;
            glyphs = 0;
            if (cur->texture_count != 0) {
                k = glyphStart;
                do {
                    offset = gControllerLabelGlyphOffsets + (k + glyphs) * 2;
                    offset[0] = (s32)((f32)offset[0] + dx);
                    offset[1] = (s32)((f32)offset[1] + dy);
                    glyphs++;
                } while (glyphs < cur->texture_count);
            }
        }
        i++;
        glyphTotal = glyphTotal + cur->texture_count;
    } while (i < 14);
    first->texture_id_pointer = (u16 *)gControllerLabelGlyphIds;
    first->xy_offset_pointer = (struct xy_offset *)gControllerLabelGlyphOffsets;
    first->texture_count = glyphTotal;
    setTextLayout(2, 0x200, 0);
}

void drawControllerLabelLines(void **list, struct ControllerLabel *labels, f32 fade) {
    u8 lineAlpha;
    u8 boxAlpha;
    u32 i;
    u32 k;
    struct ControllerLabel *label;
    struct meshdef0_inner *head;

    if (fade > 0.05f && fade < 1.0f) {
        lineAlpha = (u32)(quadraticEaseInOut(fade) * 0.35f * 255.0f);
        boxAlpha = (u32)(quadraticEaseInOut(fade) * 0.65f * 255.0f);
        for (i = 0; i < 14; i++) {
            label = &labels[i];
            for (k = 0; k < 4; k++) {
                label->faces[1].color[k].a = lineAlpha;
                label->faces[0].color[k].a = boxAlpha;
            }
            if ((gFrameCounter + i) & 1) {
                label->mesh.flags |= 0x20;
            }
        }
    }
    if (fade > 0.05f) {
        for (i = 0; i < 14; i++) {
            label = &labels[i];
            head = *list;
            label->node.next_meshdef0_pointer = (struct meshdef0 *)head;
            label->node.prev_meshdef0_pointer = NULL;
            if (head != NULL) {
                head->prev_meshdef0_pointer = (struct meshdef0 *)&label->node;
            }
            *list = &label->node;
        }
    }
    setFontTextAlpha(8, 0, (u8)(u32)(fade * 254.0f));
}

// One cockpit-panel segment of the T16 craft preview (allocLetterWheel fills them in).

// A group header: points at one of the two entry arrays.

// A mesh header: the shared vertex and normal arrays and one group.

// The 0x1504-byte context allocLetterWheel returns.

void resetLetterWheel(struct LetterWheel *, f32, f32);
void placeLetterWheelGlyph(u8 *, u8, f32);

struct LetterWheel *allocLetterWheel(void) {
    struct LetterWheel *ctx;
    struct LetterWheelFace *e0;
    struct LetterWheelFace *e1;
    s32 i;
    s32 key;

    ctx = rs_malloc(sizeof(*ctx), 0);
    rs_memset(ctx, 0, sizeof(*ctx));
    setMat34Identity(ctx->mat0);
    setMat34Identity(ctx->mat1);
    ctx->mesh0 = &ctx->meshA;
    ctx->mesh1 = &ctx->meshB;
    ctx->meshA.facegroup_pointer = &ctx->groupA;
    ctx->meshA.vertex_pointers[0] = (struct vertex *)ctx->verts;
    ctx->meshA.vertex_counts[0] = 0x74;
    ctx->meshA.vertex_pointers[1] = (struct vertex *)ctx->normals;
    ctx->meshA.vertex_counts[1] = 0x1D;
    ctx->meshA.flags = 0x06C6000B;
    ctx->meshB.facegroup_pointer = &ctx->groupB;
    ctx->meshB.vertex_pointers[0] = (struct vertex *)ctx->verts;
    ctx->meshB.vertex_counts[0] = 0x74;
    ctx->meshB.vertex_pointers[1] = (struct vertex *)ctx->normals;
    ctx->meshB.vertex_counts[1] = 0x1D;
    ctx->meshB.flags = 0x06D6000B;
    ctx->groupA.face_offset = (struct face *)ctx->front;
    ctx->groupA.face_count = 0x1D;
    ctx->groupB.face_offset = (struct face *)ctx->back;
    ctx->groupB.face_count = 0x1D;
    for (i = 0; i < 29; i++) {
        e0 = &ctx->front[i];
        e1 = &ctx->back[i];
        e0->flags = 0x5E;
        e0->layout = 0x0E0C9345;
        e0->material = 0;
        e1->flags = 0x5E;
        e1->layout = 0x0E0C9345;
        e1->material = 0;
        key = getGlyphTextureIdA(5, letterWheelChars[i]) << 16;
        e0->material = key;
        e1->material = key;
        e0->vert0 = i * 4;
        e0->vert1 = i * 4 + 2;
        e0->vert2 = i * 4 + 3;
        e0->vert3 = i * 4 + 1;
        e1->vert1 = i * 4 + 1;
        e1->vert2 = i * 4 + 3;
        e1->vert3 = i * 4 + 2;
        e1->vert0 = i * 4;
        e1->normalIndex = i;
        e0->normalIndex = i;
        e0->texS3 = 0x1000;
        e0->texT2 = 0x1000;
        e0->texS2 = 0x1000;
        e0->texT1 = 0x1000;
        e1->texS1 = 0x1000;
        e1->texT2 = 0x1000;
        e1->texS2 = 0x1000;
        e1->texT3 = 0x1000;
        e0->color3 = mainMenuLightBlueColor;
        e0->color0 = e0->color3;
        e0->color2 = mainMenuDarkBlueColor;
        e0->color1 = e0->color2;
        e1->color3 = mainMenuBlackColor;
        e1->color2 = e1->color3;
        e1->color1 = e1->color2;
        e1->color0 = e1->color1;
        placeLetterWheelGlyph((u8 *)ctx, i, 1.0f);
    }
    resetLetterWheel(ctx, 0.65f, -14.0f);
    return ctx;
}

void placeLetterWheelGlyph(u8 *wheel, u8 glyph, f32 scale) {
    struct LetterWheel *w = (struct LetterWheel *)wheel;
    f32 radial[3];
    f32 up[3];
    f32 side[3];
    f32 angle;
    f32 halfWidth;
    f32 ringX;
    f32 ringZ;
    f32 value;
    s32 vert;
    s32 col;
    s32 row;
    u8 *normal;

    angle = ((((f32)glyph) * 6.2831855f) / 29.0f) - 0.108330786f;
    halfWidth = getGlyphWidth(5, letterWheelChars[glyph]);
    ringX = 2.0f * cosf(angle);
    ringZ = 2.0f * sinf(angle);
    up[0] = 0;
    up[2] = 0;
    radial[1] = 0;
    up[1] = 1.0f;
    radial[0] = ringX;
    radial[2] = ringZ;
    normalize_vector(radial);
    vec3Cross(side, radial, up);
    halfWidth = halfWidth / 80.0f;
    vert = glyph * 4;
    side[0] *= halfWidth;
    side[1] *= halfWidth;
    side[2] *= halfWidth;
    for (row = 0; row < 2; row++) {
        for (col = 0; col < 2; col++) {
            value = side[0];
            if (col == 0) {
                value = -value;
            }
            value = ringX + (value * scale);
            w->verts[vert][0] = value;
            value = row;
            value = ((value + (-0.5f)) * 0.5f) * scale;
            w->verts[vert][1] = value;
            value = side[2];
            if (col == 0) {
                value = -value;
            }
            value = ringZ + (value * scale);
            do {
                w->verts[vert][2] = value;
                vert++;
            } while (0);
        }
    }

    normal = (u8 *)w->normals[glyph];
    w->normals[glyph][0] = -ringX;
    w->normals[glyph][1] = 0;
    w->normals[glyph][2] = -ringZ;
    normalize_vector((f32 *)normal);
    w->meshA.flags |= 0x40;
}

u8 updateLetterWheel(void **list, struct LetterWheel *ctx, u8 pad, f32 fade, f32 dt, u8 inputOn, u16 craft,
                          u8 wobble) {
    f32 v;
    f32 a;
    f32 t;
    f32 k;
    f32 ph;
    u8 slot;
    s32 i;
    u8 c;
    struct LetterWheelLink *head;
    struct LetterWheelLink *node;
    struct LetterWheelFace *e;

    if (inputOn && (readControllerInputs(pad) & 0x400100)) {
        ctx->rollVel += 7.5f;
        if (ctx->rollVel > 150.0f) {
            ctx->rollVel = 150.0f;
        }
    } else if (inputOn && (readControllerInputs(pad) & 0x800200)) {
        ctx->rollVel -= 7.5f;
        if (ctx->rollVel < -150.0f) {
            ctx->rollVel = -150.0f;
        }
    } else {
        v = ctx->rollVel;
        if (v != 0.0f) {
            if (v < 0.0f) {
                ctx->rollVel = v + fabsfAsm(v) * 5.0f / 25.0f;
                if (ctx->rollVel > -20.0f) {
                    ctx->rollVel = -20.0f;
                }
            } else if (v > 0.0f) {
                ctx->rollVel = v - fabsfAsm(v) * 5.0f / 25.0f;
                if (ctx->rollVel < 20.0f) {
                    ctx->rollVel = 20.0f;
                }
            }
            a = floatModulo(ctx->angle, 12.413794f);
            a = ctx->angle - a;
            t = a + 10.0f;
            if (fabsfAsm(ctx->rollVel) < 25.0f) {
                a = ctx->angle;
                if ((a < t) ? (t - a < 0.5f) : (a - t < 0.5f)) {
                    ctx->angle = t;
                    ctx->rollVel = 0.0f;
                }
            }
        }
    }
    ctx->angle += dt * ctx->rollVel;
    if (ctx->angle < 0.0f) {
        ctx->angle += 360.0f;
    }
    if (ctx->angle >= 360.0f) {
        ctx->angle -= 360.0f;
    }
    if (fade > 0.05f) {
        ph = gMenuAnimTime / 30.0f * 3.2f;
        buildScaleMat34(ctx->mat0, 0.34f, 0.34f, 0.34f);
        k = 1.0f - fade;
        rotateMat34Y(ctx->mat0, ctx->angle + k * 69.69f);
        rotateMat34X(ctx->mat0, ctx->pitch);
        translateMat34(ctx->mat0, 0.0f, ctx->height, 2.41421f - k * 0.8172f);
        zmemcpy(ctx->mat1, ctx->mat0, 0x30);
        ctx->meshA.flags &= ~0x60;
        ctx->meshB.flags &= ~0x60;
        list[1] = &gLetterWheelLight;
        gLetterWheelLight.pos[0] = 0.0f;
        gLetterWheelLight.pos[1] = ctx->height;
        gLetterWheelLight.pos[2] = 0.41421008f;
        gLetterWheelLight.colorR = sinf(ph) * 0.35f + 1.1f;
        gLetterWheelLight.colorG = sinf(ph) * 0.3f + 1.1f;
        gLetterWheelLight.colorB = sinf(ph) * 0.25f + 1.1f;
        gLetterWheelLight.range = sinf(gMenuAnimTime / 30.0f * 7.2f) * 7.5f + 20.0f;
        ctx->meshA.flags |= 0x20;
        if (fade < 1.0f) {
            for (i = 0; i < 29; i++) {
                e = &ctx->front[i];
                c = fade * 255.0f;
                e->color0.a = e->color1.a = e->color2.a = e->color3.a = c;
                e = &ctx->back[i];
                c = fade * 255.0f;
                e->color0.a = e->color1.a = e->color2.a = e->color3.a = c;
            }
            ctx->meshA.flags |= 0x20;
            ctx->meshB.flags |= 0x20;
        }
        do { // list insert as a block: keeps the prev = NULL store ahead of the craft test
            head = list[0];
            node = &ctx->link2;
            ctx->link2.next = head;
            if (head != NULL) {
                head->prev = node;
            }
            ctx->link2.prev = NULL;
            list[0] = node;
        } while (0);
        if (craft == 13 || craft == 14) {
            drawHelmetModel(list, fade);
        }
        do {
            head = list[0];
            node = &ctx->link;
            ctx->link.next = head;
            if (head != NULL) {
                head->prev = node;
            }
            ctx->link.prev = NULL;
            list[0] = node;
        } while (0);
    } else {
        ctx->slot = 0xFF;
        ctx->timer = 0.0f;
    }
    slot = floatModulo(ctx->angle + 270.0f + 0.04027778f, 360.0f) / 360.0f * 29.0f + 0.75f;
    if (slot >= 29) {
        slot -= 29;
    }
    if (slot != ctx->slot) {
        if (ctx->slot != 0xFF) {
            placeLetterWheelGlyph((u8 *)ctx, ctx->slot, 1.0f);
            sndFXStart(0x7A, 0x6E, 0x40);
        }
        ctx->slot = slot;
        ctx->timer = 0.0f;
    }
    placeLetterWheelGlyph((u8 *)ctx, slot, wobble ? (sinf(ctx->timer * 6.2f) * 0.2f + 0.1f) * fade + 1.0f : 1.0f);
    ctx->timer += dt;
    return slot;
}

void updateMenuPerFrame(struct MenuView *, f32, f32, u8, u8);

u16 runEraseAccountConfirm(u8 reset, s32 state, f32 dt, struct MenuView *view, f32 fade, u8 port) {
    f32 t;
    f32 others;
    f32 alpha;
    u8 j;
    s32 mask;
    u8 firstAsk;
    u32 i;
    char *txt;
    s32 ret;

    ret = state;
    if (reset == 1) {
        gEraseConfirmCount = 0;
        gEraseConfirmStep = 0;
        gEraseConfirmFade = 0.0f;
        return 0;
    }
    switch (gEraseConfirmStep) {
    case 0:
        t = gEraseConfirmFade + 2.0f * dt;
        gEraseConfirmFade = t;
        if (t > 1.0f) {
            gEraseConfirmFade = 1.0f;
        }
        j = 2;
        others = 1.0f - gEraseConfirmFade;
        firstAsk = gEraseConfirmCount == 0;
        alpha = others * 254.0f;
        do {
            setFontTextAlpha(5, j, (u8)alpha);
            j++;
        } while (j < 5);
        if (firstAsk) {
            j = 0;
            do {
                if (j != gSelectedSaveSlot) {
                    gMenuSaveSlots[j].alpha = others;
                }
                j++;
            } while (j < 3);
        }
        t = fade * 85.0f * ((f32)getFontTextElement(5, view->cursor)->rgba.a / 255.0f);
        setFontTextAlpha(5, 8, (u8)t);
        if (gEraseConfirmFade == 1.0f) {
            setupConfirmPromptRows(view, 0xD, 0);
            if (gEraseConfirmCount != 0) {
                view->text[2] = getGameOrFrontText(0xBB);
                view->scale[2] = 1.2f;
                for (i = 0; i < view->count; i++) {
                    mask = 1;
                    if (((mask << i) & 4) != 0) {
                        struct ui_element_mk2 *v;

                        setFontText(5, view->text[i], (u16)i, (s16)((u16)view->pos[i].x - 0x100), (s16)((u16)view->pos[i].y + (view->baseY + (i * 0x24 - view->count * 0x12))));
                        scaleFontTextAboutCenter(5, (u16)i, view->scale[i]);
                        v = getFontTextElement(5, (u16)i);
                        view->animX[i] = v->xpos;
                        view->animY[i] = v->ypos;
                    }
                }
            }
            updateMenuPerFrame(view, dt, fade, 0, 0);
            gEraseConfirmStep = 1;
        }
        break;
    case 1:
        t = gEraseConfirmFade - 2.0f * dt;
        gEraseConfirmFade = t;
        if (t < 0.0f) {
            gEraseConfirmFade = 0.0f;
            gEraseConfirmStep = 2;
        }
        j = 2;
        alpha = (1.0f - gEraseConfirmFade) * 254.0f;
        do {
            setFontTextAlpha(5, j, (u8)alpha);
            j++;
        } while (j < 5);
        t = fade * 85.0f * ((f32)getFontTextElement(5, view->cursor)->rgba.a / 255.0f);
        setFontTextAlpha(5, 8, (u8)t);
        break;
    case 2:
        if (getControllerNewButtonsPressed(port) & 0x9000) {
            if (view->cursor == 3) {
                if (gEraseConfirmCount == 0) {
                    sndFXStart(0x6A, 0x64, 0x40);
                    gEraseConfirmStep = 0;
                    gEraseConfirmCount++;
                    break;
                }
                sndFXStart(0x18, 0x5F, 0x40);
                clearAccountRecordAndMarkInactive(*(u8 *)&gSelectedSaveSlot);
                gMenuSaveSlots[gSelectedSaveSlot].account = 0;
                gMenuSaveSlots[gSelectedSaveSlot].rank = 0;
                gErasedSlotFade = 0;
                gErasedSlotStep = 0;
                gAccountErased = 1;
                *(struct AccountNameBytes *)gMenuSaveSlots[gSelectedSaveSlot].name = *(struct AccountNameBytes *)"---";
            } else {
                sndFXStart(0x19, 0x64, 0x40);
            }
            gEraseRowsRestored = 0;
            gEraseConfirmShown = 1;
            gAccountTransitionTimer = 1.0f;
            txt = getGameOrFrontText(0xA8);
            if (view->titleFade == 0.0f) {
                view->pendingTitle = txt;
            }
            ret = 9;
        } else {
            unsetControllerNewButtonsPressed(port, 0xD000);
            ret = 0xFFFF;
        }
        break;
    }
    return ret & 0xFFFF;
}

void eliteRoguesMenuHandler(struct EliteRogueData *scores, struct EliteRoguesState *st, u8 port, f32 dt, f32 fade) {
    char buf[128];
    char medals[3][48];
    u16 xs[6] = { 0x2D, 0x5A, 0x140, 0x168, 0x190, 0 };
    u16 ys[4] = { 0x13D, 0x165, 0x18D, 0 };
    struct rgba col;
    char name[4];
    f32 level;
    f32 t;
    f32 u;
    f32 off;
    f32 v;
    f32 w;
    f32 y;
    f32 d;
    char *p;
    char *sfx;
    s8 i;
    s8 j; // row counter of the name loop, reused by the bright-yellow loop
    s8 k; // the name loop has its own counter (s4); sharing i puts it in i's register
    s8 dir;
    u32 rank;
    s32 n;
    u32 q;
    struct ui_element_mk2 *el;
    struct ui_element *hl;

    level = 0.0f;
    switch (st->state) {
    case 0:
        setFontTabStops(0xB, xs, 5);
        setFontTabStops(5, xs, 5);
        setTextLayout(1, 0, 0);
        buf[0] = 0;
        gEliteRoguesText[0] = 0;
        medals[2][0] = 0;
        medals[1][0] = 0;
        medals[0][0] = 0;
        j = 0;
        for (k = st->start; k < st->start + 5; k++) {
            // rank = (bronze + 2 * silver + 4 * gold) / 4; the (u8) cast gives the target's lbu of the low byte
            rank = (u32)(((u8)scores[k].medals.as_short & 0x1F) + ((scores[k].medals.as_short >> 5) & 0x1F) * 2 +
                    ((scores[k].medals.as_short >> 10) & 0x1F) * 4) >> 2;
            if (rank >= 16) {
                rank = 15;
            }
            sprintf(gEliteRoguesText + strlen(gEliteRoguesText), "\t\t%s\t\t\t\n\t\t%s",
                    getGameOrFrontText(scores[k].current_level), getGameOrFrontText(rank + 0x92) + 1);
            gEliteRoguesText[strlen(gEliteRoguesText) - 1] = 0;
            sprintf(gEliteRoguesText + strlen(gEliteRoguesText), "\n\n");
            p = buf + strlen(buf);
            // a call in each arm (cross-jumped into one jal); a plain id variable lets jump2 fold the arms
            if (k == 0) {
                sfx = getGameOrFrontText(0xBF);
            } else if (k == 1) {
                sfx = getGameOrFrontText(0xC0);
            } else if (k == 2) {
                sfx = getGameOrFrontText(0xC1);
            } else {
                sfx = getGameOrFrontText(0xC2);
            }
            sprintf(p, "%d%s\n\n\n", k + 1, sfx);
            sprintf(medals[0] + strlen(medals[0]), "%d\n\n\n", scores[k].medals.as_bit_field.golds);
            sprintf(medals[1] + strlen(medals[1]), "%d\n\n\n", scores[k].medals.as_bit_field.silvers);
            sprintf(medals[2] + strlen(medals[2]), "%d\n\n\n", scores[k].medals.as_bit_field.bronzes);
            name[0] = scores[k].name[0];
            name[1] = scores[k].name[1];
            name[2] = scores[k].name[2];
            name[3] = 0;
            setFontText(5, name, j + 1, -0xB4, j * 51 - 110);
            j++;
        }
        setFontText(0xB, gEliteRoguesText, 1, -0xDC, -0x6E);
        setFontText(0xB, buf, 2, -0xD1, -0x66);
        setTextLayout(2, 0x200, 0);
        for (i = 0; i < 3; i++) {
            // the third column sits one pixel further right; `+ (i == 2)` becomes the target's set-then-overwrite
            setFontText(0xB, medals[i], i + 3, ys[i] - 0x1C5 + (i == 2), -0x66);
        }
        setTextLayout(1, 0, 0);
        for (j = 0; j < 5; j++) {
            scaleFontTextAboutCenter(5, j + 1, 0.71f);
            setFontTextColor(5, j + 1, &mainMenuBrightYellowColor);
        }
        for (i = 1; i < 6; i++) {
            setFontTextColor(0xB, i, &mainMenuGreyColor);
            scaleFontTextAboutCenter(0xB, i, 1.0f);
        }
        setFontTabStops(8, ys, 7);
        setFontText(8, "\t\4\t\3\t\2\n\n\n\t\4\t\3\t\2\n\n\n\t\4\t\3\t\2\n\n\n\t\4\t\3\t\2\n\n\n\t\4\t\3\t\2",
                                   1, -0xC4, -0x5E);
        setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(8, 1), 0x19);
        setFontTextColor(8, 1, &mainMenuWhiteColor);
        scaleFontTextAboutCenter(8, 1, 1.0f);
        setTextLayout(2, 0x200, 0);
        clearFontTabStops(0xB);
        clearFontTabStops(8);
        clearFontTabStops(5);
        for (i = 0; i < 5; i++) {
            el = getFontTextElement(0xB, i + 1);
            st->x[i] = el->xpos;
            st->y[i] = el->ypos;
            el = getFontTextElement(5, i + 1);
            st->x[i + 5] = el->xpos;
            st->y[i + 5] = el->ypos;
            if (i < 1) {
                el = getFontTextElement(8, i + 1);
                st->x[i + 10] = el->xpos;
                st->y[i + 10] = el->ypos;
            }
        }
        st->state = 1;
    case 1:
        v = st->timer + dt * 1.2717f;
        st->timer = v;
        if (v > 1.0f) {
            st->timer = 1.0f;
        }
        level = st->timer * 254.0f;
        if (st->timer == 1.0f) {
            st->timer = 0.0f;
            st->state = 2;
        }
        break;
    case 2:
        dir = 1;
        st->timer += dt;
        level = 254.0f;
        if (getControllerNewButtonsPressed(port) & 0xA00A00) {
            dir = -1;
            st->timer = 10.0f;
        }
        if (getControllerNewButtonsPressed(port) & 0x500500) {
            st->timer = 10.0f;
        }
        if (st->timer >= 10.0f) {
            sndFXStart(0x7B, 0x3C, 0x40);
            st->dir = dir;
            st->timer = 0.0f;
            st->state = 3;
        }
        break;
    case 3:
        v = st->timer + dt * 1.2717f;
        st->timer = v;
        if (v > 1.0f) {
            st->timer = 1.0f;
        }
        level = (1.0f - st->timer) * 254.0f;
        if (st->timer == 1.0f) {
            st->start += st->dir * 5;
            if (st->start >= 10) {
                st->start = 0;
            }
            if (st->start < 0) {
                st->start = 5;
            }
            st->timer = 0.0f;
            st->state = 0;
        }
        break;
    }
    for (i = 0; i < 8; i++) {
        setLookupEntryActive(gMenuFrontUiElementTable, getFontTextElement(0xB, i), 0);
    }
    t = level * fade / 254.0f;
    for (i = 0; i < 5; i++) {
        off = quadraticEaseInOut(1.0f - t) * 350.0f;
        if (st->state == 3) {
            off = -off;
        }
        setFontTextAlpha(0xB, i + 1, 0xFF);
        el = getFontTextElement(0xB, i + 1);
        y = st->y[i];
        if (i < 2) {
            d = -off; // a separate negation: `y + -off` folds to sub.s, the target has neg.s + add.s
            el->ypos = y + d;
        } else {
            el->ypos = y + off;
        }
        setFontTextAlpha(5, i + 1, 0xFE);
        getFontTextElement(5, i + 1)->ypos = st->y[i + 5] + off;
        if (i < 1) {
            setFontTextAlpha(8, i + 1, 0xFE);
            getFontTextElement(8, i + 1)->ypos = st->y[i + 10] + off;
        }
    }
    for (i = 0; i < 5; i++) {
        w = quadraticEaseInOut(sinf(gMenuAnimTime / 10.0f + (f32)(4 - i) * 3.1415927f / 3.0f) * 0.5f + 0.5f);
        u = 1.0f - w;
        col.r = mainMenuDimYellowColor.r * w + u * 255.0f;
        col.g = mainMenuDimYellowColor.g * w + u * 255.0f;
        col.b = mainMenuDimYellowColor.b * w + u * 255.0f;
        setFontTextColor(5, i + 1, &col);
    }
    if (gGameSettings.eliteRogueRank != 0) {
        hl = getTextureContextUiElement(gMenuHighlightTexture);
        n = gGameSettings.eliteRogueRank - 1;
        if (n >= st->start && n < st->start + 5) {
            hl->flags |= 3;
            hl->rgba = gEliteRoguesHighlightColor;
            hl->width_scale = 3.9f;
            hl->height_scale = 2.55f;
            hl->xpos = hl->width_scale * -64.0f;
            hl->ypos = hl->height_scale * -16.0f - 93.0f + (f32)(gGameSettings.eliteRogueRank - st->start - 1) * 51.0f;
            q = (sinf(gMenuAnimTime / 5.5f) * 15.0f + 75.0f) * level / 254.0f * fade;
            hl->rgba.a = q;
            setLookupEntryActive(gMenuUiElementTable, hl, (q & 0xFF) != 0);
        } else {
            setLookupEntryActive(gMenuUiElementTable, hl, 0);
        }
    }
}

void updateNoControllerNotice(u8 small) {
    u8 id;
    u8 font;
    f32 x;
    f32 scale;
    struct ui_element_mk2 *elem;

    if (small != 0) {
        font = 9;
    } else {
        font = 8;
    }
    if (small != 0) {
        id = 0xA;
    } else {
        id = 0x10;
    }
    if (small != 0) {
        scale = 0.48f;
    } else {
        scale = 1.0f;
    }
    if (small != 0) {
        x = 212.0f;
    } else {
        x = 160.0f;
    }
    if (gGameSettings.noControllerAtBoot != 0) {
        elem = getFontTextElement(font, id);
        setTextLayout(2, 0x200, 0);
        setFontText(font, getGameOrFrontText(0xBE), id, (x + -256.0f), 0xBE);
        setFontTextColor(font, id, &mainMenuBrightYellowColor);
        scaleFontTextAboutCenter(font, id, scale);
        if (small != 0) {
            elem->height_scale *= 1.2f;
        }
        setFontTextAlpha(font, id, 0xFE);
    } else {
        setFontTextAlpha(font, id, 0);
    }
}

u8 tickMultiPartVoiceLine(struct VoiceLineSequence *, f32);
void createMissionResultBanner(u8);
u8 postLevelStatScreen(struct mission_stats *, u8, u8);
void loadMedalModel(void **);
void drawMedalModel(void **, f32, f32, f32);
void setMedalLightColors(s32, u8);

void runMissionResultsScreen(u8 port, struct mission_stats *stats, u8 level, u8 result) {
    char buf[16];
    s32 tracks[4] = { 0x35, 0x36, 0x36, 0x37 };
    u8 done;
    f32 dir; // a spilled variable: reload re-reads its 1.0 from .rodata at the test, as the target does
    f32 zoom;
    f32 musicWait;
    f32 timer;
    f32 dt;
    f32 scene;
    f32 frame;
    f32 fadeIn;
    f32 e;
    u32 state;
    u8 restarted;
    u8 skip;
    s32 kind;

    done = 0;
    initMainMenuGraphics();
    preloadMenuMusicSetA();
    loadMedalModel((void **)&gMenuCameraSetup);
    scene = 0.0f;
    zoom = scene;
    musicWait = 1.0f;
    dir = 1.0f;
    timer = scene;
    sprintf(buf, "back%d", (s16)((s16)rand() % 7) + 1);
    skip = 0;
    restarted = skip;
    state = 0;
    gMenuBackgroundImage = loadBackdropTextureContext(buf, 2, 0x40, 0x20, 0, gMainLoopWorkerId);
    insertLookupEntry(gMenuBackUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 0xA);
    frame = scene;
    setLookupEntryActive(gMenuBackUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 1);
    setTextureContextPos(gMenuBackgroundImage, -0x100, -0xE0);
    fadeIn = scene;
    createMissionResultBanner(result);
    loadMedalInfo();
    kind = postLevelStatScreen(stats, level, result);
    setMedalLightColors((s32)gMedalModel, kind);
    createEmblemShadowSprites(kind == 0);
    setResultsTextAlpha(scene, scene);
    gMenuSongHandle = sndSeqPlay(0x1D, tracks[result], (struct SNG_file_header *)findLoadedSongFile(tracks[result]), 0);
    gMenuAnimTime = scene;
    for (;;) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gMenuAnimTime += dt * 30.0f;
        rand();
        gMenuCameraSetup.scene = 0;
        switch (state) {
        case 0:
            if (scene == 1.0f) {
                fadeIn += dt;
                if (fadeIn > 1.0f) {
                    fadeIn = 1.0f;
                }
                gMissionResultBanner->rgba.a = fadeIn * 255.0f;
                if (fadeIn == 1.0f) {
                    state = 1;
                    rs64_milestone("results_screen");
                }
            }
            break;
        case 1:
            if ((getControllerNewButtonsPressed(port) & 0x9000) || restarted) {
                state = 2;
            }
            break;
        case 2:
            frame += dt;
            if (frame > 1.0f) {
                frame = 1.0f;
            }
            setResultsTextAlpha(frame, dt);
            gMissionResultBanner->rgba.a = (1.0f - frame) * 255.0f;
            if (frame == 1.0f) {
                setLookupEntryActive(gMenuUiElementTable, gMissionResultBanner, 0);
                state = 3;
            }
            break;
        case 3:
            timer += dt;
            if (!skip && timer > 1.5f && !result) {
                skip = 1;
            }
            if (getControllerNewButtonsPressed(port) & 0x9000) {
                if (gMenuVoiceLine != NULL) {
                    requestVoiceLineFadeOut(gMenuVoiceLine);
                }
                sndFXStart(0x44, 0x6E, 0x40);
                sndSeqVolume(0, 0x6D6, gMenuSongHandle, 1);
                state = 5;
                requestViFlagsClear(8);
            }
            setResultsTextAlpha(frame, dt);
            break;
        case 5:
            zoom += dt * 0.5f;
            if (zoom > 1.0f) {
                zoom = 1.0f;
                done = 1;
            }
            gMedalShSprite->width_scale = quadraticEaseInOut(zoom) * 3.2f * 512.0f / 640.0f;
            gMedalShSprite->height_scale = quadraticEaseInOut(zoom) * 3.2f;
            gMedalShSprite->xpos = gMedalShSprite->width_scale * -128.0f;
            gMedalShSprite->ypos = gMedalShSprite->height_scale * -128.0f;
            setLookupEntryActive(gMenuUiElementTable, gMedalShSprite, 1);
            break;
        }
        if (!sndSeqGetValid(gMenuSongHandle)) {
            musicWait -= dt;
            if (musicWait < 0.0f) {
                gMenuSongHandle = sndSeqPlay(0xC, 0x1C, (struct SNG_file_header *)findLoadedSongFile(0x1C), 0);
                restarted = 1;
            }
        }
        if (gMenuVoiceLine != NULL && tickMultiPartVoiceLine(gMenuVoiceLine, dt) == 1) {
            sndSeqVolume(0x78, 0x1F4, gMenuSongHandle, 0);
            gMenuVoiceLine = NULL;
        }
        if (dir > 0.0f) {
            scene += dt * 0.5f;
            if (scene > 1.0f) {
                scene = 1.0f;
            }
        } else {
            scene -= dt;
            if (scene < 0.0f) {
                scene = 0.0f;
            }
        }
        if (kind) {
            f32 t = quadraticEaseInOut(scene); // own variable: puts the a0 setup ahead of the move

            drawMedalModel((void **)&gMenuCameraSetup, t, gMenuAnimTime, 0);
            scaleEmblemShadowSprite(t, 0);
        } else {
            e = quadraticEaseInOut(scene);
            drawRogueLogoModel((struct MenuRenderList *)&gMenuCameraSetup, e, gMenuAnimTime);
            scaleEmblemShadowSprite(e, 1);
        }
        if (done == 1) {
            break;
        }
        waitForPrevFrameDone();
        frameStartReset();
        {
            void *saved = gMenuCameraSetup.scene;

            gMenuCameraSetup.scene = 0;
            gMenuCameraSetup.early = rebuildActiveDisplayObjectList(gMenuBackUiElementTable);
            gMenuCameraSetup.late = 0;
            setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
            initRenderStateArrays();
            gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuUiElementTable);
            gMenuCameraSetup.early = 0;
            gMenuCameraSetup.scene = saved;
            setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        }
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    bufferArbiterProducerScanWait();
    shutdownBackdropDecodeWorker();
    finalizeCurrentSpeechBuffer();
    sndSilence();
    while (!sndIsIdle()) {
    }
}

void loadMedalModel(void **list UNUSED) {
    char buf[12];
    u8 i;
    struct meshdef1 *mat;

    load_hmt_and_hob("frontend/medal/medal", NULL, 0, 0);
    gMedalModel = instantiateHobObjectByName("medal");
    setMeshInstanceFlags(gMedalModel, NULL, 0x01060000, 0);
    for (i = 0; i < 3; i++) {
        sprintf(buf, strMenuLayerFmt, i);
        mat = ((struct meshdef0_inner *)findMeshInstanceNodeByName(gMedalModel, buf, NULL))->meshdef1_pointer->sourceMesh;
        gMedalLayerMeshes[i] = mat;
        mat->flags &= ~8;
        remapMeshFaceMaterial(gMedalLayerMeshes[i], 0xFFFF, gGoldTmImage);
    }
    loadRogueLogoModels(0, 1);
}

#define MEDAL_MAT (((struct MeshInstance *)gMedalModel)->meshdef0[0].mtx)
struct EnvMapMesh;
void computeScaledEnvMapUvs(struct EnvMapMesh *, Mat4x3, Vec3f, f32);

void drawMedalModel(void **list, f32 fade, f32 animTime, f32 turn) {
    char buf[16];
    Vec3f eye;
    struct MenuMatCopy mat;
    f32 phase;
    f32 squash;
    f32 scale;
    s32 i;
    u8 *m;
    u8 *prev;

    if (fade > 0.05f) {
        phase = animTime / 45.0f;
        gMedalLight.light[0].dir[2] = 0.5f;
        gMedalLight.light[1].dir[0] = sinf(phase);
        gMedalLight.light[1].dir[1] = cosf(phase);
        gMedalLight.light[1].dir[2] = 0.5f;
        normalize_vector(gMedalLight.light[0].dir);
        normalize_vector(gMedalLight.light[1].dir);
        list[1] = &gMedalLight;
        setMeshInstanceFlags(gMedalModel, NULL, 0x20, 0x100000);
        eye[0] = cosf((animTime * 1.1f * 3.1415927f) / 180.0f) * 0.9f;
        eye[1] = sinf((animTime * 1.3f * 3.1415927f) / 180.0f) * 0.8f;
        eye[2] = (sinf((animTime * 3.1415927f) / 180.0f) * 0.5f) + 6.0f;
        computeScaledEnvMapUvs((struct EnvMapMesh *)gMedalLayerMeshes[0], MEDAL_MAT, eye, 0.5f);
        computeScaledEnvMapUvs((struct EnvMapMesh *)gMedalLayerMeshes[1], MEDAL_MAT, eye, 2.5f);
        computeScaledEnvMapUvs((struct EnvMapMesh *)gMedalLayerMeshes[2], MEDAL_MAT, eye, 1.0f);
        scale = fade * 1.54f; // own variable: reusing phase costs fade its callee-saved register
        buildScaleMat34((f32 (*)[3])&mat, scale, scale, scale);
        squash = quadraticEaseInOut(turn);
        if (squash > 0.5f) {
            squash = 1.0f - squash;
        }
        squash = 1.0f - (squash / 1.4f);
        applyScaleToMat3x4((f32 (*)[3])&mat, squash, squash, squash);
        rotateMat34X((f32 (*)[3])&mat, (sinf(animTime / 29.0f) * 2.5f) + 180.0f);
        rotateMat34Y((f32 (*)[3])&mat, sinf(animTime / 37.0f) * 2.5f);
        rotateMat34Z((f32 (*)[3])&mat, (quadraticEaseInOut(fade) * 360.0f) + 180.0f);
        i = 0;
        rotateMat34Z((f32 (*)[3])&mat, quadraticEaseInOut(turn) * 360.0f);
        translateMat34((f32 (*)[3])&mat, 0, 0, 15.0f);
        do {
            sprintf(buf, strMenuLayerFmt, 2 - (i & 0xFF));
            m = (u8 *)findMeshInstanceNodeByName(gMedalModel, buf, NULL);
            do {
                *((struct MenuMatCopy *)((struct meshdef0_inner *)m)->mtx) = mat;
                prev = *list;
                ((struct meshdef0_inner *)m)->next_meshdef0_pointer = (struct meshdef0 *)prev;
                if (prev != 0) {
                    ((struct meshdef0_inner *)prev)->prev_meshdef0_pointer = (struct meshdef0 *)m;
                }
                ((struct meshdef0_inner *)m)->prev_meshdef0_pointer = NULL;
                *list = m;
            } while (0);
            i += 1;
        } while (((u32)(i & 0xFF)) < 3U);
    }
}

void setMedalLightColors(s32 unused UNUSED, u8 medal) {
    switch (medal) {
    case 0:
        gRogueLogoLight.light[0].color[0] = 0.20769233f;
        gRogueLogoLight.light[0].color[1] = 0.2f;
        gRogueLogoLight.light[0].color[2] = 0.1923077f;
        gRogueLogoLight.light[1].color[0] = 1.4f;
        gRogueLogoLight.light[1].color[1] = 1.344f;
        gRogueLogoLight.light[1].color[2] = 1.316f;
        return;
    case 1:
        gMedalLight.light[0].color[0] = 0.1f;
        gMedalLight.light[0].color[1] = 0.078f;
        gMedalLight.light[0].color[2] = 0.078f;
        gMedalLight.light[1].color[0] = 1.17f;
        gMedalLight.light[1].color[1] = 0.7f;
        gMedalLight.light[1].color[2] = 0.49f;
        return;
    case 2:
        gMedalLight.light[0].color[0] = 0.1f;
        gMedalLight.light[0].color[1] = 0.1f;
        gMedalLight.light[0].color[2] = 0.1f;
        gMedalLight.light[1].color[0] = 1.4f;
        gMedalLight.light[1].color[1] = 1.4f;
        gMedalLight.light[1].color[2] = 1.4f;
        return;
    case 3:
        gMedalLight.light[0].color[0] = 0;
        gMedalLight.light[0].color[1] = 0;
        gMedalLight.light[0].color[2] = 0;
        gMedalLight.light[1].color[2] = 0;
        gMedalLight.light[1].color[0] = 1.7f;
        gMedalLight.light[1].color[1] = 1.19f;
        return;
    }
}

extern char strMenuMedalSh[];

// The alpha is passed as a signed char: the target loads -1 / -56 (li v0,-1), which a
// direct u8 store of 0xFF / 0xC8 does not give.
static inline void setUiElementAlpha(struct ui_element *e, s8 alpha) {
    e->rgba.a = alpha;
}

void createEmblemShadowSprites(u8 noMedal) {
    char *name;
    struct ui_element *label;

    if (noMedal) {
        name = "rebel_sh";
    } else {
        name = strMenuMedalSh;
    }
    gEmblemShadowTexture = loadNamedTextureDescriptor(name, 0x40U, 0x40U, 1U);
    gEmblemShadowSprite = getTextureContextUiElement(gEmblemShadowTexture);
    gEmblemShadowSprite->flags |= 0x08C00003;
    gEmblemShadowSprite->rgba.r = 0xA;
    gEmblemShadowSprite->rgba.g = 0;
    gEmblemShadowSprite->rgba.b = 0;
    // A store in each arm (through the local pointer) keeps cse's skip-blocks from carrying the
    // %hi of gEmblemShadowSprite across this branch; cross-jumping merges the two stores later.
    label = gEmblemShadowSprite;
    if (!noMedal) {
        setUiElementAlpha(label, -0x38);
    } else {
        setUiElementAlpha(label, -1);
    }
    insertLookupEntry(gMenuBackUiElementTable, gEmblemShadowSprite, 0xFU);
    gMedalShSprite = getTextureContextUiElement(loadNamedTextureDescriptor(strMenuMedalSh, 0x40U, 0x40U, 1U));
    gMedalShSprite->flags |= 0x02400003;
    gMedalShSprite->rgba.r = 0;
    gMedalShSprite->rgba.g = 0;
    gMedalShSprite->rgba.b = 0;
    gMedalShSprite->rgba.a = 0xFF;
    insertLookupEntry(gMenuUiElementTable, gMedalShSprite, 0xFU);
}

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuMedalSh);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuTyComplete);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuTyFailed);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_screens", strMenuTyOver);

extern char strMenuTyComplete[];
extern char strMenuTyFailed[];
extern char strMenuTyOver[];

void createMissionResultBanner(u8 result) {
    char buf[0x20];
    char *names[4] = { strMenuTyComplete, strMenuTyFailed, strMenuTyFailed, strMenuTyOver };
    f32 scales[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

    rs_strcpy((char *)buf, (char *)names[result]);
    if (result != 3) {
        if (gGameSettings.languageSelect == 1) {
            sprintf(buf, "%s_d", names[result]);
        }
        if (gGameSettings.languageSelect == 2) {
            sprintf(buf, "%s_f", names[result]);
        }
    }
    gMissionResultBanner = getTextureContextUiElement(loadNamedTextureDescriptor(buf, 0x40, 0x40, 1));
    gMissionResultBanner->flags |= 0x06C00003;
    gMissionResultBanner->rgba = gMissionResultBannerColor;
    gMissionResultBanner->rgba.a = 0;
    // the global itself (no local copy) and scales[result] in place are both needed to match
    gMissionResultBanner->width_scale = (scales[result] * 512.0f) / 640.0f;
    gMissionResultBanner->height_scale = scales[result];
    gMissionResultBanner->xpos = gMissionResultBanner->width_scale * -224.0f;
    gMissionResultBanner->ypos = gMissionResultBanner->height_scale * -96.0f;
    insertLookupEntry(gMenuUiElementTable, gMissionResultBanner, 0xF);
    setLookupEntryActive(gMenuUiElementTable, gMissionResultBanner, 1);
}

char *generateUnlockString(u8);
struct account_data *loadAccountDataIntoStruct(u8);
void registerSaveService(u8);
void stopSaveServiceWorker(void);

u8 postLevelStatScreen(struct mission_stats *stats, u8 level, u8 failed) {
    char buf[256];
    char buf2[256];
    s16 xs[3] = { 0xA0, 0xDC, 0xE6 };
    u8 rank;
    u8 next;
    u8 newBest;
    u8 oldRank;
    u8 acc;
    u8 metMask;
    u8 medal;
    struct game_medal_info *info;
    char *unlock;
    char *fmt;
    char *p;
    u16 i;
    u32 len;
    u32 len2;

    newBest = 0;
    oldRank = gMissionState.playerRank;
    if (failed) {
        stats->completion_time = 0;
    } else {
        medal = getMissionMedal(level, stats);
        if (gMissionState.medalPerLevel[level] < medal) {
            gMissionState.medalPerLevel[level] = medal;
            highScoreBubbleSort(level);
            newBest = 1;
        }
        unlockMissleUpgradeOnLevelCompletion(level);
    }
    next = (gMissionState.medalPerLevel[level] == 3) ? 3 : gMissionState.medalPerLevel[level] + 1;
    info = getMedalInfo(level, next);
    metMask = compareStatstoMedalInfo(info, stats);
    acc = calculateShotAccuracy(stats);
    rank = calculatePlayerRank(gMissionState.medalPerLevel);
    if (failed) {
        unlock = NULL;
    } else {
        unlock = generateUnlockString(level);
    }
    gMissionState.playerRank = rank;
    stopSaveServiceWorker();
    unlockLevelsAndCraftsBasedOnMedalsEarned(gMissionState.medalPerLevel);
    loadAccountDataIntoStruct(gGameSettings.saveSlot);
    registerSaveService(4);
    setFontText(8, getGameOrFrontText(missionResultTextIds[failed]), 0xE, -0x100, -0x64);
    setFontText(8, getGameOrFrontText(missionResultTextIds[failed]), 0xF, -0xFF, -0x62);
    setFontText(5, getGameOrFrontText(level), 0, -0x100, -0x8C);
    setFontText(5, getGameOrFrontText(level), 1, -0xFF, -0x8A);
    if ((s8)gMissionState.numLives[0] <= 0 || !failed) {
        buf[0] = 0;
    } else {
        sprintf(buf, ((s8)gMissionState.numLives[0] != 1) ? getGameOrFrontText(0xD0) : getGameOrFrontText(0xD1), (s8)gMissionState.numLives[0]);
    }
    if (unlock != NULL) {
        rs_strcpy((char *)buf, (char *)unlock);
    }
    setFontText(8, buf, 2, -0x100, -0x48);
    setFontText(8, buf, 3, -0xFF, -0x46);
    sprintf(buf, getGameOrFrontText(0xC3), getGameOrFrontText((u8)next + 0x57));
    setFontText(8, buf, 4, -0x94, (level == 16) ? -0x16 : -0x32);
    setFontText(8, buf, 5, -0x93, (level == 16) ? -0x14 : -0x30);
    setFontTabStops(8, xs, 3);
    setTextLayout(1, 0, 0);
    // A call in each arm (cross-jumping merges the two jals). A ternary inside the argument becomes a
    // conditional set in jump.c, and CSE then keeps (u8)level and 16 in saved registers across the calls.
    setFontText(8, (level == 16) ? getGameOrFrontText(0xC5) : getGameOrFrontText(0xC4), 6, -0x8A, -0xF);
    setFontText(8, (level == 16) ? getGameOrFrontText(0xC5) : getGameOrFrontText(0xC4), 7, -0x89, -0xD);
    if (level == 16) {
        u16 medalIds[4] = { 0x63, 0x63, 0x62, 0x61 };

        if (gMissionState.medalPerLevel[level] != 3) {
            sprintf(buf, "\n\n\t\t\t%s", getGameOrFrontText(medalIds[(u8)next]));
            sprintf(buf2, "\n\n\t%s", getGameOrFrontText(medalIds[gMissionState.medalPerLevel[level]]));
        } else {
            fmt = getGameOrFrontText(medalIds[3]);
            sprintf(buf, "\n\n\t%s\t\t%s", fmt, getGameOrFrontText(medalIds[3]));
            buf2[0] = 0;
        }
    } else {
        len2 = 0;
        len = 0;
        buf2[0] = 0;
        buf[0] = 0;
        for (i = 0; i < 5; i++) {
            if ((metMask >> i) & 1) {
                p = buf + (u16)len;
            } else {
                p = buf2 + (u16)len2;
            }
            switch (i) {
            case 0:
                sprintf(p, getGameOrFrontText(0xC6), stats->completion_time / 60, stats->completion_time % 60);
                sprintf(buf + strlen(buf), getGameOrFrontText(0xCB), info->completion_time / 60, info->completion_time % 60);
                break;
            case 1:
                sprintf(p, getGameOrFrontText(0xC7), stats->enemies_destroyed);
                sprintf(buf + strlen(buf), getGameOrFrontText(0xCC), info->enemies_destroyed);
                break;
            case 2:
                sprintf(p, getGameOrFrontText(0xC8), acc);
                sprintf(buf + strlen(buf), getGameOrFrontText(0xCD), info->accuracy);
                break;
            case 3:
                sprintf(p, getGameOrFrontText(0xC9), stats->friendlies_saved);
                sprintf(buf + strlen(buf), getGameOrFrontText(0xCE), info->friendlies_saved);
                break;
            case 4:
                sprintf(p, getGameOrFrontText(0xCA), stats->bonus_collected);
                sprintf(buf + strlen(buf), getGameOrFrontText(0xCF), info->bonus_collected);
                break;
            }
            sprintf(buf2 + strlen(buf2), "\n");
            len = strlen(buf);
            len2 = strlen(buf2);
        }
    }
    setFontText(8, buf, 8, -0x8A, -0xF);
    setFontText(8, buf, 9, -0x89, -0xD);
    setFontText(8, buf2, 0xA, -0x8A, -0xF);
    setFontText(8, buf2, 0xB, -0x89, -0xD);
    clearFontTabStops(8);
    setTextLayout(2, 0x200, 0);
    if (newBest == 1) {
        sprintf(buf2, getGameOrFrontText(0xD4), getGameOrFrontText(gMissionState.medalPerLevel[level] + 0x57));
    } else {
#ifdef AVOID_UB
        sprintf(buf2, "%s", getGameOrFrontText(0xD5));
#else
        sprintf(buf2, getGameOrFrontText(0xD5));
#endif
    }
    sprintf(buf, (rank != oldRank) ? getGameOrFrontText(0xD6) : getGameOrFrontText(0xD7), buf2);
    setFontText(8, buf, 0xC, -0x100, 0x50);
    setFontText(8, buf, 0xD, -0xFF, 0x52);
    setFontText(5, getGameOrFrontText(rank + 0x92), 2, -0x100, newBest ? 0x96 : 0x84);
    setFontText(5, getGameOrFrontText(rank + 0x92), 3, -0xFF, newBest ? 0x98 : 0x86);
    for (i = 2; i < 16; i++) {
        scaleFontTextAboutCenter(8, i, 1.0f);
        setFontTextColor(8, i, &mainMenuBlackColor);
        if (i & 1) {
            setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(8, i), 0x19);
        }
    }
    setFontTextColor(8, 2, &mainMenuGreyColor);
    scaleFontTextAboutCenter(8, 2, 1.1f);
    scaleFontTextAboutCenter(8, 3, 1.1f);
    setFontTextColor(8, 4, &mainMenuBrightYellowColor);
    setFontTextColor(8, 6, &mainMenuBrightYellowColor);
    setFontTextColor(8, 8, &mainMenuGreenColor);
    setFontTextColor(8, 0xA, &mainMenuRedColor);
    setFontTextColor(8, 0xC, &mainMenuGreyColor);
    setFontTextColor(8, 0xE, &mainMenuBrightYellowColor);
    for (i = 0; i < 4; i++) {
        if (i & 1) {
            setFontTextColor(5, i, &mainMenuBlackColor);
            setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, i), 0x19);
        } else {
            setFontTextColor(5, i, &mainMenuGreyColor);
        }
        scaleFontTextAboutCenter(5, i, (i < 2) ? 0.8f : 0.75f);
    }
    D_menu_overlay_800CFA6E = 0;
    D_menu_overlay_800CFA70 = 0;
    D_menu_overlay_800CFB00 = 5.0f;
    return gMissionState.medalPerLevel[level];
}

struct CreditsState;
struct CreditsState *allocCreditsState(void);
void updateCreditsText(struct CreditsState *credits, f32 fade, f32 dt);
void cueMenuScreenAudioC(void);
void initMenuScreenRenderContext(void);

void runCreditsScreen(s32 unused UNUSED) {
    struct CreditsState *text;
    f32 dt;
    f32 elapsed;
    f32 alpha;
    f32 scale;
    u32 state;
    u8 musicStarted;
    u8 done;

    initMenuScreenRenderContext();
    musicStarted = 0;
    gMenuBackgroundImage = loadBackdropTextureContext("credits", 2, 0x40, 0x1E, 0, gMainLoopWorkerId);
    cueMenuScreenAudioC();
    alpha = 1.0f;
    insertLookupEntry(gMenuUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 0xA);
    scale = 1.0f;
    setLookupEntryActive(gMenuUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 1);
    setTextureContextPos(gMenuBackgroundImage, -0x140, -0x96);
    gMedalShSprite = getTextureContextUiElement(loadNamedTextureDescriptor(strMenuMedalSh, 0x40, 0x40, 1));
    gMedalShSprite->flags |= 0x02400003;
    gMedalShSprite->rgba.r = 0;
    gMedalShSprite->rgba.g = 0;
    gMedalShSprite->rgba.b = 0;
    gMedalShSprite->rgba.a = 0xFF;
    insertLookupEntry(gMenuBackUiElementTable, gMedalShSprite, 0xF);
    text = allocCreditsState();
    gMenuAnimTime = 0.0f;
    elapsed = gMenuAnimTime;
    gCreditsFinished = 0;
    done = 0;
    state = 0;
    for (;;) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gMenuAnimTime += dt * 30.0f;
        elapsed += dt;
        rand();
        if (elapsed > 0.5f && !musicStarted) {
            gMenuSongHandle = sndSeqPlay(0x20, 0x5E, (struct SNG_file_header *)findLoadedSongFile(0x5E), 0);
            musicStarted = 1;
        }
        gMenuCameraSetup.scene = 0;
        switch (state) {
        case 0:
            scale -= dt * 1.5f;
            if (scale < 0.0f) {
                scale = 0.0f;
            }
            updateCreditsText(text, alpha, dt);
            if (gCreditsFinished != 0) {
                state = 1;
            }
            break;
        case 1:
            alpha -= dt;
            if (alpha < 0.0f) {
                alpha = 0.0f;
            }
            updateCreditsText(text, 1.0f, dt);
            if (alpha == 0.0f && !isScreenFadeActive()) {
                startScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup, 16.0f);
                state = 2;
                sndSeqVolume(0, 400, gMenuSongHandle, 1);
            }
            break;
        case 2:
            if (stepScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup, dt)) {
                done = 1;
            }
            break;
        }
        if (scale > 0.05f) {
            gMedalShSprite->width_scale = quadraticEaseInOut(scale) * 3.2f;
            gMedalShSprite->height_scale = quadraticEaseInOut(scale) * 3.2f;
            gMedalShSprite->xpos = gMedalShSprite->width_scale * -128.0f;
            gMedalShSprite->ypos = gMedalShSprite->height_scale * -128.0f;
        }
        setLookupEntryActive(gMenuBackUiElementTable, gMedalShSprite, scale > 0.05f);
        if (done == 1) {
            break;
        }
        waitForPrevFrameDone();
        frameStartReset();
        gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuUiElementTable);
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        initRenderStateArrays();
        gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuBackUiElementTable);
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    bufferArbiterProducerScanWait();
    endScreenFade(gMenuBackUiElementTable, &gMenuCameraSetup);
    shutdownBackdropDecodeWorker();
    sndSilence();
    while (!sndIsIdle()) {
    }
    runMusyXTaskLocked();
}

void initMenuScreenRenderContext(void) {
    struct MenuCameraSetup *ctx = &gMenuCameraSetup;

    ctx->lights = 0;
    ctx->late = 0;
    ctx->early = 0;
    ctx->width = 640;
    ctx->height = 300;
    ctx->centerX = 320;
    ctx->centerY = 150;
    ctx->fov = 45.0f;
    ctx->nearPlane = 0.1171875f;
    ctx->farPlane = 93.75f;
    setClearEnabled(0);
    selectRenderPresetByIndex(0);
    selectSecondaryPresetByIndex(0);
    setMat34Identity(ctx->mtx);
    gMenuUiElementTable = allocateSlotTable(0x40);
    gMenuBackUiElementTable = allocateSlotTable(8);
    gFrameCounter = 0;
    initBackdropDecodeWorker(5);
}

struct CreditsState {
    u8 *cursor;
    u8 *textStart;
    f32 holdTime;
    f32 fade;
    s32 lineMask;
    u8 state;
    u8 scrollMode;
    u8 pad16[2];
    char *leftColumn;
    char *rightColumn;
    char *lineBuffers[14];
    f32 scrollY;
    f32 scrollSpeed;
    u8 lastPage;
    u8 pad61[3];
};

void allocCreditsLineBuffers(struct CreditsState *);
void freeCreditsLineBuffers(struct CreditsState *);
s32 layoutNextCreditsPage(struct CreditsState *);
u8 scrollCreditsPage(struct CreditsState *, f32);

void updateCreditsText(struct CreditsState *credits, f32 fade, f32 dt) {
    f32 value;
    s32 lineMask;
    u16 key; // u16 (not u32/u8) gives the target's convert-into-a2-then-move sequence
    f32 alpha;
    u8 i;

    switch (credits->state) {
    case 0:
        lineMask = layoutNextCreditsPage(credits);
        credits->lineMask = lineMask;
        if (lineMask != 0) {
            for (i = 0; i < 0x10; i++) {
                if (!(credits->lineMask & (1 << i))) {
                    setLookupEntryActive(gMenuUiElementTable, getFontTextElement(9, i), 0);
                }
            }
            credits->fade = 0.0f;
            credits->state = 1;
        } else if (credits->scrollMode == 1) {
            allocCreditsLineBuffers(credits);
            credits->fade = 0.0f;
            credits->state = 4;
            break;
        }
    case 1:
        value = credits->fade + (dt * 3.0f);
        credits->fade = value;
        if (value > 1.0f) {
            credits->fade = 1.0f;
            credits->state = 2;
            credits->holdTime = 6.0f;
        }
        break;
    case 2:
        credits->holdTime -= dt;
        if (credits->holdTime < 0.0f) {
            if (credits->lastPage != 0) {
                gCreditsFinished = 1;
            } else {
                credits->state = 3;
            }
        }
        break;
    case 3:
        value = credits->fade - (dt * 3.0f);
        credits->fade = value;
        if (value < 0.0f) {
            credits->fade = 0.0f;
            credits->state = 0;
        }
        break;
    case 4:
        value = credits->fade + (dt / 3.0f);
        credits->fade = value;
        if (value > 1.0f) {
            credits->fade = 1.0f;
        }
        if (scrollCreditsPage(credits, dt) & 0xFF) {
            while (*credits->cursor++ != 0x7E) {
            }
            credits->fade = 0.0f;
            credits->state = 0;
        }
        break;
    }
    alpha = credits->fade * fade * 254.0f;
    key = (u32)alpha;
    for (i = 0; i < 0x10; i++) {
        if (credits->lineMask & (1 << i)) {
            setFontTextAlpha(9, i, key);
        }
    }
}

s32 layoutNextCreditsPage(struct CreditsState *credits) {
    char buf[128];
    s32 style = 0;
    f32 scales[16] = {0.75f, 0.5f, 0.4f};
    s32 line;
    s32 len;
    s16 cols;
    s16 col;
    s32 prev;
    u8 done;
    u8 c;
    u32 n;
    s32 k;
    s32 mask;
    u32 i;
    f32 y;
    f32 savedY;
    f32 x;
    f32 r;
    f32 minY;
    f32 maxY;
    f32 b;
    struct ui_element_mk2 *e;

    savedY = 0.0f;
    done = 0;
    line = -1;
    len = -1;
    cols = -1;
    col = 0;
    setTextLayout(2, 0x280, 0);
    y = savedY;
    while (!done) {
        c = *credits->cursor++;
        if (c == 0) {
            credits->cursor = credits->textStart;
            credits->holdTime = 5.0f;
            break;
        }
        if (c == '#') {
            c = *credits->cursor++;
            switch (c) {
            case 's':
                prev = style;
                // The separator is read into c (then dead): a post-increment keeps the cursor register
                // incremented in place, where a plain credits->cursor++ lets combine fold both steps into +2.
                c = *credits->cursor++;
                style = *credits->cursor++ - '0';
            flush:
                if (line != -1) {
                    x = -320.0f;
                    if (cols == 2) {
                        if (col == 1) {
                            x = -448.0f;
                        }
                        if (col == 2) {
                            x += 128.0f;
                        }
                    }
                    if (cols == 3) {
                        if (col == 1) {
                            x -= 213.0f;
                        }
                        if (col == 3) {
                            x += 213.0f;
                        }
                    }
                    setFontText(9, buf, line, x, y);
                    r = scaleFontTextAboutCenter(9, line, scales[prev]);
                    e = getFontTextElement(9, line);
                    e->ypos -= r;
                    y = e->ypos + (f32)(e->xy_offset_pointer[e->texture_count - 1].y + getFontTextureHeight(9)) * e->height_scale;
                    y += 5.0f;
                }
                line++;
                len = 0;
                break;
            case 'p':
                c = *credits->cursor++;
                k = *credits->cursor++ - '0';
                y += (f32)(k * getFontTextureHeight(9)) * 0.5f;
                break;
            case 'g':
                savedY = y;
                c = *credits->cursor++;
                cols = *credits->cursor++ - '0';
                break;
            case 'e':
                y = savedY;
                c = *credits->cursor++;
                col = *credits->cursor++ - '0';
                break;
            case 'l':
                setTextLayout(1, 0x280, 0);
                col = 0;
                break;
            case 'r':
                setTextLayout(0x10, 0x280, 0);
                col = 0;
                break;
            case 'q':
                credits->lastPage = 1;
                break;
            case 'c':
                setTextLayout(2, 0x280, 0);
                col = 0;
                break;
            case 'm':
                c = *credits->cursor++;
                credits->scrollMode = *credits->cursor++ - '0';
                if (credits->scrollMode == 1) {
                    return 0;
                }
                break;
            case '#':
                credits->cursor++;
                n = 0;
                for (;;) {
                    u8 d; // a block-scoped local stops jump.c from moving the exit test to the bottom

                    c = *credits->cursor++;
                    d = c - '0';
                    if (d >= 10) {
                        break;
                    }
                    n = n * 10 + d;
                }
                credits->cursor--;
                credits->holdTime = n;
                done = 1;
                prev = style;
                goto flush;
            }
        } else {
            buf[len++] = c;
            buf[len] = 0;
        }
    }
    if (line != 0) { // nested: `line == 0 || line == -1` is folded into one range test
        if (line != -1) {
            mask = (1 << line) - 1;
        } else {
            mask = 0;
        }
    } else {
        mask = 0;
    }
    minY = 2000.0f;
    maxY = 0.0f;
    for (i = 0; i < 16; i++) {
        if (mask & (1 << i)) {
            e = getFontTextElement(9, i);
            b = e->ypos;
            minY = (minY < b) ? minY : b;
            b = (f32)(e->xy_offset_pointer[e->texture_count - 1].y + getFontTextureHeight(9)) * e->height_scale + e->ypos;
            maxY = (b < maxY) ? maxY : b;
        }
    }
    for (i = 0; i < 16; i++) {
        if (mask & (1 << i)) {
            e = getFontTextElement(9, i);
            e->ypos -= (maxY - minY) * 0.5f;
        }
    }
    return mask;
}

u8 scrollCreditsPage(struct CreditsState *credits, f32 dt) {
    char *lines[16];
    u16 lens[16];
    f32 ypos[16];
    u8 i;
    u8 line;
    u8 count;
    u8 nshown;
    u8 visible;
    u8 done;
    u8 started;
    u8 c;
    u8 *p;
    f32 y;
    f32 firstY;
    struct ui_element_mk2 *e;

    firstY = 0.0f;
    lines[0] = credits->leftColumn;
    lines[1] = credits->rightColumn;
    for (i = 2; i < 16; i++) {
        lines[i] = credits->lineBuffers[i - 2];
    }
    for (i = 0; i < 16; i++) {
        setLookupEntryActive(gMenuUiElementTable, getFontTextElement(9, i), 0);
        lines[i][0] = 0;
        lens[i] = 0;
    }
    line = 0;
    nshown = 2;
    count = 2;
    visible = 0;
    started = 0;
    done = 0;
    p = credits->cursor;
    y = -credits->scrollY - 170.0f;
    while (!done) {
        c = *p++;
        if (c == 0) {
            break;
        }
        if (c == '~') {
            credits->scrollMode = 0;
            freeCreditsLineBuffers(credits);
            return 1;
        }
        if (c == '\t') {
            line = 1;
        } else if (c == '#') {
            line = count;
            if (visible == 1) {
                count = count + 1;
                nshown = count;
            }
            ypos[line] = y;
        } else if (c == '\n') {
            if (visible == 1) {
                for (i = 0; i < 2; i++) {
                    lines[i][lens[i]++] = '\n';
                    lines[i][lens[i]] = 0;
                }
            }
            line = 0;
            y += getFontLineHeight(9) * 0.5f;
            if (y >= -170.0f && y <= 170.0f) {
                if (!started) {
                    firstY = y;
                    started = 1;
                }
                visible = 1;
            } else {
                visible = 0;
                if (y > 170.0f) {
                    done = 1;
                }
            }
        } else if (visible == 1) {
            lines[line][lens[line]++] = c;
            lines[line][lens[line]] = 0;
        }
    }
    setTextLayout(0x10, 0, 0);
    setFontText(9, credits->leftColumn, 0, -7, (s16)firstY);
    e = getFontTextElement(9, 0);
    e->height_scale = 0.5f;
    e->width_scale = 0.5f;
    setTextLayout(1, 0, 0);
    setFontText(9, credits->rightColumn, 1, 7, (s16)firstY);
    e = getFontTextElement(9, 1);
    e->height_scale = 0.5f;
    e->width_scale = 0.5f;
    setTextLayout(2, 0x280, 0);
    for (i = 2; i < count; i++) {
        setFontText(9, credits->lineBuffers[i - 2], i, -0x140, (s16)ypos[i]);
        scaleFontTextAboutCenter(9, i, 0.6f);
    }
    credits->lineMask = (1 << nshown) - 1;
    credits->scrollY += dt * credits->scrollSpeed * 1.007813f;
    return 0;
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

void computeScaledEnvMapUvs(struct EnvMapMesh *mesh, Mat4x3 mtx, Vec3f eye, f32 scale) {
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
    f32 *nrm;
    s16 *v;
    f32 d;

    for (i = 0; i < 64; i++) {
        gMedalNormalCacheIds[i] = 0xFFFF;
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
                nrm = gMedalNormalCache[i & 0x3F];
                if (gMedalNormalCacheIds[i & 0x3F] != i) {
                    gMedalNormalCacheIds[i & 0x3F] = i;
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

void initMenuScreenCameraViewport(void);
void setLegalScreenText(void);

void runLegalScreen(s32 unused UNUSED) {
    struct MenuModelObject *obj;
    struct MenuRenderLink *node;
    struct MenuRenderLink *head;
    f32 dt;
    f32 fade;
    f32 wobble;
    f32 hold;
    f32 limit;
    f32 s;
    u8 state;
    u8 done;
    u8 i;

    initMenuScreenCameraViewport();
    done = 0;
    state = 0;
    setLegalScreenText();
    initMeshObjectTables();
    load_hmt_and_hob("frontend/mempak/mempak", NULL, 0, 0);
    obj = (struct MenuModelObject *)instantiateHobObjectByName("mempak");
    setMeshInstanceFlags((void *)obj, NULL, 0x30800000, 0);
    requestViFlagsSet(0x11);
    fade = 0.0f;
    wobble = 1.0f;
    hold = 0.0f;
    limit = 2.0f;
    gMenuAnimTime = 0.0f;
    if (gGameSettings.expansionPakPresent) {
        limit = 3.0f;
    }
    for (;;) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gMenuAnimTime += dt;
        gMenuCameraSetup.scene = 0;
        switch (state) {
        case 0:
            fade += dt * 2.0f;
            if (fade > 1.0f) {
                fade = 1.0f;
            }
            for (i = 0; i < 10; i++) {
                setFontTextAlpha(9, i, (u32)(fade * 254.0f));
            }
            if (fade == 1.0f) {
                state = 1;
            }
            break;
        case 1:
            hold += dt;
            if (hold > limit) {
                hold = limit;
                state = 2;
            }
            break;
        case 2:
            fade -= dt * 2.0f;
            if (fade < 0.0f) {
                fade = 0.0f;
            }
            s = fade; // copy through s (with the in-place product in case 0) keeps loop.c from hoisting obj+0x28 and the constant 1
            s = s * 254.0f;
            for (i = 0; i < 10; i++) {
                setFontTextAlpha(9, i, (u32)s);
            }
            if (fade == 0.0f) {
                done = 1;
            }
            break;
        }
        updateNoControllerNotice(1);
        if (state != 0) {
            if (!gGameSettings.expansionPakPresent) {
                setLookupEntryActive(gMenuUiElementTable, getFontTextElement(9, 9), 0);
            } else {
                s = sinf(gMenuAnimTime * 10.0f) * wobble * 0.3f + 1.0f;
                if (gMenuAnimTime > 1.0f) {
                    wobble -= dt * 2.0f;
                    if (wobble < 0.0f) {
                        wobble = 0.0f;
                    }
                }
                if (gMenuAnimTime >= 0.5f && gMenuAnimTime <= 1.0f) {
                    s *= quadraticEaseInOut((gMenuAnimTime - 0.5f) * 2.0f) * 0.95f + 0.05f;
                }
                if (state == 2) {
                    s *= fade;
                }
                s *= 0.018f;
                if (s > 0.005f) {
                    buildScaleMat34(MODEL_MAT_OF(obj), s, s, s);
                    rotateMat34X(MODEL_MAT_OF(obj), -5.0f);
                    rotateMat34Y(MODEL_MAT_OF(obj), sinf(gMenuAnimTime * 1.2f) * 45.0f + 180.0f);
                    translateMat34(MODEL_MAT_OF(obj), 0.0f, 0.5f, 2.41421f);
                    node = &obj->link;
                    do { // block boundary: computes node before the head load
                        head = gMenuCameraSetup.scene;
                        obj->link.next = head;
                        if (head != NULL) {
                            head->prev = node;
                        }
                        obj->link.prev = NULL;
                        gMenuCameraSetup.scene = node;
                    } while (0);
                }
            }
        }
        if (done == 1) {
            break;
        }
        waitForPrevFrameDone();
        frameStartReset();
        gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuUiElementTable);
        gMenuCameraSetup.early = 0;
        setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    bufferArbiterProducerScanWait();
    sndSilence();
    while (!sndIsIdle()) {
    }
}

void initMenuScreenCameraViewport(void) {
    gMenuCameraSetup.width = 0x280;
    gMenuCameraSetup.height = 0x1E0;
    gMenuCameraSetup.centerX = 0x140;
    gMenuCameraSetup.lights = 0;
    gMenuCameraSetup.late = 0;
    gMenuCameraSetup.early = 0;
    gMenuCameraSetup.centerY = 0xF0;
    gMenuCameraSetup.fov = 45.0f;
    gMenuCameraSetup.nearPlane = 0.1171875f;
    gMenuCameraSetup.farPlane = 93.75f;
    setClearEnabled(1);
    setClearColorEnabled(1);
    setClearDepth(1);
    setClearColor(0, 0, 0);
    selectRenderPresetByIndex(0);
    selectSecondaryPresetByIndex(0);
    setMat34Identity(gMenuCameraSetup.mtx);
    gMenuAnimTime = 0;
    gFrameCounter = 0;
    gMenuUiElementTable = allocateSlotTable(0x10);
    loadFont((u32)gMenuUiElementTable, 9, 0xB, 0x80);
    insertFontTextElements(9, 0x14);
}

void setLegalScreenText(void) {
    f32 scales[10] = {0.84f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.475f, 0.375f, 0.5f};
    s16 ys[10] = {-32, 25, 42, 59, 89, 106, 123, 155, 151, 292};
    s32 x;
    u8 pal;
    u8 i;
    s32 x0;

    x = 0x14;
    if (gGameSettings.expansionPakPresent != 0) {
        x = 0x64;
    }
    i = 0;
    pal = (u8)isViModeTypePal() > 0;
    setTextLayout(2, 0x280, 0);
    do {
        x0 = 0;
        if (i == 8) {
            x0 = 0x25;
        }
        setFontText(9, legalScreenLines[pal][i], i, x0 - 0x140, (s16)(ys[i] - (s16)(x + 0x14)));
        setFontTextColor(9, i, &mainMenuGreyColor);
        scaleFontTextAboutCenter(9, i, scales[i]);
        i++;
    } while (i < 10);
}

struct SongLoadRequest {
    u8 pad00[offsetof(struct ServiceMessage, senderId)];
    s32 bank;
    s32 song;
    OSId replyTo;
};

struct BackdropCraftState;
struct MenuRenderLink;
struct BackdropCraftState *initMenuBackdropAndPickRandom(void);
void drawConcertHallBackdropCraft(struct MenuRenderLink **, struct BackdropCraftState *, f32, f32);
void initConcertHallGraphics(void);
void cueMenuScreenAudioB(void);

// The same body as layoutMenuRowTexts (defined further down), inlined into runConcertHallScreen.
static inline void relayoutMenuRows(struct MenuView *view, u32 mask, u8 mode) {
    u32 i;
    struct ui_element_mk2 *v;

    for (i = 0; i < view->count; i++) {
        if (mask & (1 << i)) {
            setFontText(5, view->text[i], (u16)i, (s16)((u16)view->pos[i].x - 0x100), (s16)((u16)view->pos[i].y + (view->baseY + (i * 0x24 - view->count * 18))));
            scaleFontTextAboutCenter(5, (u16)i, view->scale[i]);
            if (mode == 1) {
                setFontTextAlpha(5, (u16)i, 0);
            }
            v = getFontTextElement(5, (u16)i);
            view->animX[i] = v->xpos;
            view->animY[i] = v->ypos;
        }
    }
}

void runConcertHallScreen(u8 port) {
    struct rgba color;
    u8 done;
    u8 musicStarted;
    u8 fadedIn;
    s32 selected;
    s32 next;
    s32 bank;
    f32 wait;
    f32 prevFade;
    struct BackdropCraftState *backdrop;
    struct MenuView *view;
    struct SongLoadRequest *req;
    struct ui_element *e;
    char *title;
    f32 dt;
    f32 fade;
    f32 menuFade;
    f32 titleFade;
    u32 state;
    u32 musicState;
    s32 song;
    u8 old;
    u32 j;
    s32 p;
    s16 r;
    s16 g;
    s16 b;

    gConcertHallPlayingIndex = 0;
    gConcertHallDisplayIndex = 0;
    bank = 0;
    initConcertHallGraphics();
    song = 0;
    cueMenuScreenAudioB();
    prevFade = 0.0f;
    if (gGameSettings.cheatCodeFlags[0] & 0x20) {
        title = "team";
    } else {
        title = "music";
    }
    fade = 1.0f;
    gMenuBackgroundImage = loadBackdropTextureContext(title, 2, 0x40, 0x1E, 0, gMainLoopWorkerId);
    insertLookupEntry(gMenuBackUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 0xA);
    wait = fade;
    menuFade = 0.0f;
    titleFade = menuFade;
    setLookupEntryActive(gMenuBackUiElementTable, getTextureContextUiElement(gMenuBackgroundImage), 1);
    setTextureContextPos(gMenuBackgroundImage, -0x100, -0x96);
    gMedalShSprite = getTextureContextUiElement(loadNamedTextureDescriptor(strMenuMedalSh, 0x40, 0x40, 1));
    gMedalShSprite->flags |= 0x02400003;
    gMedalShSprite->rgba.r = 0;
    gMedalShSprite->rgba.g = 0;
    gMedalShSprite->rgba.b = 0;
    gMedalShSprite->rgba.a = 0xFF;
    insertLookupEntry(gMenuUiElementTable, gMedalShSprite, 0xF);
    view = setupMenuData(0xA, port, 0);
    backdrop = initMenuBackdropAndPickRandom();
    gMenuSongHandle = sndSeqPlay(0x1D, 0x3B, (struct SNG_file_header *)findLoadedSongFile(0x3B), 0);
    initSongAssetLoadWorker(5);
    gMenuAnimTime = 0.0f;
    selected = -1;
    state = musicState = 0;
    musicStarted = 0;
    done = 0;
    next = 0;
    fadedIn = 0;
    for (;;) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        gMenuAnimTime += dt;
        if (!fadedIn) {
            titleFade += dt * 3.0f;
            if (titleFade > 1.0f) {
                titleFade = 1.0f;
            }
            e = getTextureContextUiElement(gMenuBackgroundImage);
            e->flags |= 2;
            e->rgba.r = titleFade * 255.0f;
            e->rgba.g = titleFade * 255.0f;
            e->rgba.b = titleFade * 255.0f;
            e->rgba.a = 0xFF;
            if (titleFade == 1.0f) {
                fadedIn = 1;
            }
        }
        gMenuCameraSetup.scene = 0;
        switch (state) {
        case 0:
            fade -= dt * 0.5f;
            if (fade < 0.0f) {
                fade = 0.0f;
                state = 1;
            }
            break;
        case 1:
            if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_BLAMEUS) {
                if (getControllerNewButtonsPressed(port) & 0xD000) {
                    sndFXStart(0x18, 0x6E, 0x40);
                    state = 3;
                }
                break;
            }
            prevFade = menuFade;
            menuFade += dt;
            if (!(menuFade > 1.0f)) {
                break;
            }
            menuFade = 1.0f;
            old = view->cursor;
            if (getControllerNewButtonsPressed(port) & 0x500500) {
                do {
                    view->cursor++;
                    if (view->cursor == view->count) {
                        view->cursor = 0;
                    }
                } while (!((view->activeRows >> view->cursor) & 1) || view->kind[view->cursor] == 0 ||
                         view->kind[view->cursor] == 0xD);
            }
            if (getControllerNewButtonsPressed(port) & 0xA00A00) {
                do {
                    view->cursor--;
                    if (view->cursor == 0xFF) {
                        view->cursor = view->count - 1;
                    }
                } while (!((view->activeRows >> view->cursor) & 1) || view->kind[view->cursor] == 0 ||
                         view->kind[view->cursor] == 0xD);
            }
            if (view->cursor != old) {
                sndFXStart(0x17, 0x3F, 0x40);
                view->shadowOffset = 0.0f;
                view->highlightPhase = 0.5f;
            }
            p = port; // an int copy of port, held in s0 across both calls below
            if (getControllerNewButtonsPressed(p) & 0x4000) {
                if (view->menuId == 0xA) {
                    goto exitMenu; // one copy of the exit code (a duplicate would give %hi(gMenuSongHandle) a register)
                }
                sndFXStart(0x18, 0x6E, 0x40);
                next = view->backMenu;
                state = 2;
            }
            if (getControllerNewButtonsPressed(p) & 0x9000) {
                switch (view->kind[view->cursor]) {
                case 1:
                    next = view->entry[view->cursor];
                    if ((next == 0xB && !(gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_MAESTRO)) ||
                        (next == 0xC && !(gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_DIRECTOR))) {
                        sndFXStart(0x19, 0x64, 0x40);
                    } else if (next == 0xC) {
                        sndFXStart(0x18, 0x6E, 0x40);
                        state = 3;
                        gGameSettings.unlockAndSettingsFlags[1] |= 0x400;
                    } else {
                        sndFXStart(0x18, 0x6E, 0x40);
                        state = 2;
                    }
                    break;
                case 2:
                    sndFXStart(0x44, 0x6E, 0x40);
                    sndSeqVolume(0, 0x6D6, gMenuSongHandle, 1);
                    state = 3;
                    requestViFlagsClear(8);
                    break;
                case 0x19:
                exitMenu:
                    sndFXStart(0x18, 0x6E, 0x40);
                    sndSeqVolume(0, 0x3E8, gMenuSongHandle, 1);
                    state = 3;
                    break;
                case 0x1C:
                    sndFXStart(0x6D, 0x37, 0x40);
                    gConcertHallDisplayIndex++;
                    if (concertHallSongs[gConcertHallDisplayIndex].name[0] == 0) {
                        gConcertHallDisplayIndex = 0;
                    }
                    goto relabel;
                case 0x1B:
                    sndFXStart(0x6D, 0x37, 0x40);
                    do { // the extra loop level raises the weight of the index accesses: s6 goes to %hi(gConcertHallDisplayIndex)
                        if (gConcertHallDisplayIndex == 0) {
                            do {
                                gConcertHallDisplayIndex++;
                            } while (concertHallSongs[gConcertHallDisplayIndex].name[0] != 0);
                            gConcertHallDisplayIndex--;
                        } else {
                            gConcertHallDisplayIndex--;
                        }
                    } while (0);
                relabel:
                    rs_strcpy((char *)view->text[1], (char *)concertHallSongs[gConcertHallDisplayIndex].name);
                    relayoutMenuRows(view, 2, 0);
                    break;
                case 0x1D:
                    sndFXStart(0x6D, 0x37, 0x40);
                    if (musicState == 0) {
                        selected = gConcertHallDisplayIndex;
                        gConcertHallPlayingIndex = selected;
                    }
                    break;
                }
            }
            break;
        case 2:
            menuFade -= dt;
            if (menuFade < 0.0f) {
                menuFade = 0.0f;
                setupMenuData(next, port, 0);
                state = 1;
            }
            break;
        case 3:
            fade += dt * 0.5f;
            if (fade > 1.0f) {
                fade = 1.0f;
                done = 1;
            }
            break;
        }
        switch (musicState) {
        case 0:
            if (selected != -1) {
                sndSeqVolume(0, 0x7D0, gMenuSongHandle, 1);
                musicState = 2;
            }
            if (musicStarted) {
                if (!sndSeqGetValid(gMenuSongHandle)) {
                    sndSeqStop(gMenuSongHandle);
                    gMenuSongHandle =
                        sndSeqPlay(bank, song, (struct SNG_file_header *)findLoadedSongFile(song), 0);
                }
            }
            break;
        case 2:
            if (!sndSeqGetValid(gMenuSongHandle)) {
                bank = -1;
                sndSeqStop(gMenuSongHandle);
                song = concertHallSongs[selected].song;
                for (j = 0; j < 0x5E; j++) {
                    if (songBankTable[j].song == song) {
                        bank = songBankTable[j].bank;
                        break;
                    }
                }
                freeLoadedSongFile(-1);
                sndPopGroup();
                req = rs_malloc(sizeof(*req), 0);
                rs_memset(req, 0, 0x20);
                req->bank = bank;
                req->song = song;
                req->replyTo = gMainLoopWorkerId;
                sendServiceMessage(gMainLoopWorkerId, gSongLoadWorkerId, (struct ServiceMessage *)req, 0);
                musicState = 1; // after the send: puts the a3 = 0 argument right after a2 = req, as in the target
            }
            break;
        case 1:
            if (tryRecvServiceMessage(gMainLoopWorkerId) != NULL) {
                gMenuSongHandle =
                    sndSeqPlay(bank, song, (struct SNG_file_header *)findLoadedSongFile(song), 0);
                sndSeqVolume(0x78, 0xA, gMenuSongHandle, 0);
                selected = -1;
                musicState = 0;
            }
            break;
        }
        updateMenuPerFrame(view, dt, (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_BLAMEUS) ? 0.0f : menuFade,
                           menuFade != prevFade, 1);
        if (view->menuId == 0xB && view->cursor != 1 && gConcertHallPlayingIndex == gConcertHallDisplayIndex) {
            f32 s;

            s = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
            r = mainMenuGreyColor.r - 10.0f + s * 10.0f - 10.0f;
            s = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
            g = mainMenuGreyColor.g - 10.0f + s * 10.0f - 10.0f;
            s = sinf(view->highlightPhase * 3.1415927f + 3.1415927f);
            b = mainMenuGreyColor.b - 10.0f + s * 25.0f - 25.0f;
            r = CLAMP_BYTE(r);
            g = CLAMP_BYTE(g);
            b = CLAMP_BYTE(b);
            color.r = r;
            color.g = g;
            color.b = b;
            setFontTextColor(5, 1, &color);
        }
        if (fade > 0.05f) {
            gMedalShSprite->width_scale = quadraticEaseInOut(fade) * 3.2f;
            gMedalShSprite->height_scale = quadraticEaseInOut(fade) * 3.2f;
            gMedalShSprite->xpos = gMedalShSprite->width_scale * -128.0f;
            gMedalShSprite->ypos = gMedalShSprite->height_scale * -128.0f;
        }
        setLookupEntryActive(gMenuUiElementTable, gMedalShSprite, fade > 0.05f);
        if (!musicStarted && !sndSeqGetValid(gMenuSongHandle)) {
            wait -= dt;
            if (wait < 0.0f) {
                selected = 0;
                if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_BLAMEUS) {
                    selected = 0x12;
                }
                musicStarted = 1;
            }
        }
        if (!(gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_BLAMEUS)) {
            drawConcertHallBackdropCraft((struct MenuRenderLink **)&gMenuCameraSetup, backdrop, 1.0f - fade, dt);
            do { // needed to match: keeps the %hi(gConcertHallGlowNode) ahead of the list-head load
                gConcertHallGlowNode.next = gMenuCameraSetup.scene;
                if (gConcertHallGlowNode.next != NULL) {
                    gConcertHallGlowNode.next->prev = &gConcertHallGlowNode;
                }
                gConcertHallGlowNode.prev = NULL;
                gMenuCameraSetup.scene = &gConcertHallGlowNode;
            } while (0);
        }
        if (done == 1) {
            break;
        }
        waitForPrevFrameDone();
        frameStartReset();
        {
            void *saved = gMenuCameraSetup.scene;

            gMenuCameraSetup.scene = 0;
            gMenuCameraSetup.early = rebuildActiveDisplayObjectList(gMenuBackUiElementTable);
            gMenuCameraSetup.late = 0;
            setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
            initRenderStateArrays();
            gMenuCameraSetup.late = rebuildActiveDisplayObjectList(gMenuUiElementTable);
            gMenuCameraSetup.early = 0;
            gMenuCameraSetup.scene = saved;
            setupCameraMatrices((struct CameraSetup *)&gMenuCameraSetup);
        }
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    sndSilence();
    while (!sndIsIdle()) {
    }
    bufferArbiterProducerScanWait();
    shutdownBackdropDecodeWorker();
    finalizeCurrentSpeechBuffer();
    shutdownSongAssetLoadWorker();
}

u16 load_full_header_image(char *);
void allocAllInitialNpcSlots(void);

void initConcertHallGraphics(void) {
    gMenuCameraSetup.width = 0x200;
    gMenuCameraSetup.height = 0x12C;
    gMenuCameraSetup.centerX = 0x100;
    gMenuCameraSetup.lights = 0;
    gMenuCameraSetup.late = 0;
    gMenuCameraSetup.early = 0;
    gMenuCameraSetup.centerY = 0x96;
    gMenuCameraSetup.fov = 45.0f;
    gMenuCameraSetup.nearPlane = 0.1171875f;
    gMenuCameraSetup.farPlane = 93.75f;
    setClearEnabled(1);
    setClearColorEnabled(0);
    setClearDepth(1);
    selectRenderPresetByIndex(1);
    selectSecondaryPresetByIndex(3);
    setMat34Identity(gMenuCameraSetup.mtx);
    gMenuUiElementTable = allocateSlotTable(0x10);
    gMenuBackUiElementTable = allocateSlotTable(0x10);
    gFrameCounter = 0;
    loadFont((u32)gMenuUiElementTable, 5, 0xD, 0x80);
    setTextLayout(2, 0x200, 0);
    insertFontTextElements(5, 0x14);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 8), 0x19);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 0xA), 0x19);
    setLookupEntryPriority(gMenuUiElementTable, getFontTextElement(5, 0xC), 0x19);
    initMeshObjectTables();
    initSpeechSubsystem(0, gGameSettings.speechVolume);
    initBackdropDecodeWorker(5);
    allocAnimationPhasePool(0x20);
    load_full_header_image("level/lv_5/ref_TM");
    initNpcSlotList();
    allocNpcContextArrays();
    allocAllInitialNpcSlots();
    allocAndInitParticlePool();
}

struct AnimTexState {
    u16 parentSlot;
    s16 craftType;
};

struct BackdropCraftState {
    u8 state;
    u8 craftIndex;
    u8 pad2[2];
    f32 showTime;
    f32 fade;
    f32 spin;
    struct MenuModelObject *model;
    struct AnimTexState *craftAnim;
    struct GlowNode glow;
}; // size 0x50

void composeInterpolatedNodeMatrices(u8 *, u8 *, s32, s32, f32);

void drawConcertHallBackdropCraft(struct MenuRenderLink **list, struct BackdropCraftState *craft, f32 fade, f32 dt) {
    Mat4x3 frame;
    f32 eye[3];
    s32 keyA;
    s32 keyB;
    f32 (*m)[3];
    struct MenuRenderLink *head;
    f32 sc;
    u8 *matA;
    u8 i;

    for (i = 0; i < 4; i++) {
        gConcertHallGlowListHeads[i] = 0;
        gConcertHallGlowCamera.renderLists[i] = &gConcertHallGlowListHeads[i];
    }
    gConcertHallGlowCamera.sceneHead = list;
    gConcertHallGlowCamera.rootMesh = &gConcertHallGlowMesh;
    setMat34Identity(frame);
    extractFrameFromMat34(gConcertHallGlowCamera.cameraFrame, frame);
    gConcertHallGlowNode.child = 0;
    gConcertHallGlowNode.parent = 0;
    gConcertHallGlowNode.prev = NULL;
    gConcertHallGlowNode.next = NULL;
    gConcertHallGlowNode.unk14 = 0;
    gConcertHallGlowNode.mesh = &gConcertHallGlowMesh;
    buildTranslationMat34(gConcertHallGlowNode.matrix, gConcertHallGlowCamera.cameraFrame[0][0],
                  gConcertHallGlowCamera.cameraFrame[0][1], gConcertHallGlowCamera.cameraFrame[0][2]);
    gConcertHallGlowMesh.sourceMesh = 0;
    gConcertHallGlowMesh.prev_meshdef1_pointer = NULL;
    gConcertHallGlowMesh.next_meshdef1_pointer = NULL;
    gConcertHallGlowMesh.flags = 0x49000000;
    gConcertHallGlowMesh.unk10 = 0;
    gConcertHallGlowMesh.vertex_counts[1] = 0;
    gConcertHallGlowMesh.vertex_counts[0] = 0;
    gConcertHallGlowMesh.facegroup_pointer = NULL;
    resetMeshFrameStamp(&gConcertHallGlowMesh);
    switch (craft->state) {
    case 0:
        craft->fade += dt;
        if (craft->fade > 1.0f) {
            craft->fade = 1.0f;
            craft->state = 1;
        }
        break;
    case 1:
        if (craft->craftAnim != NULL) {
            eye[0] = cosf((gMenuAnimTime * 1.1f * 3.1415927f) / 180.0f) * 0.4f;
            eye[1] = sinf((gMenuAnimTime * 1.3f * 3.1415927f) / 180.0f) * 0.4f;
            eye[2] = (sinf((gMenuAnimTime * 3.1415927f) / 180.0f) * 0.1f) + 8.0f;
            updateCraftEnvMapAndEngineFlicker(craft->craftAnim, eye, 3.0f);
        }
        if (craft->glow.glowType != 0xFF) {
            advanceMeshGlowBlink(&craft->glow, craft->model, dt);
            queueMeshGlowsForDraw(&craft->glow, (struct UnkDatAttachOwner *)craft->model,
                                        (struct UnkDatCamera *)&gConcertHallGlowCamera);
        }
        craft->showTime += dt;
        if (craft->showTime > 15.0f || (getControllerNewButtonsPressed(0) & 0x2000)) {
            craft->state = 2;
        }
        break;
    case 2:
        craft->fade -= dt;
        if (craft->fade < 0.0f) {
            if (craft->model != NULL) {
                releaseMeshInstance((struct MeshInstance *)craft->model);
            }
            if (craft->craftAnim != NULL) {
                rs_free(craft->craftAnim);
                craft->craftAnim = NULL;
            }
            craft->craftIndex += (u8)((rand() & 1) + 1); // the u8 cast keeps the rand term computed before the craftIndex load
            craft->craftIndex %= 18;
            craft->model = (struct MenuModelObject *)instantiateHobObjectByName((char *)concertHallBackdropCrafts[craft->craftIndex].name);
            craft->craftAnim = allocAndSetupModelInstance(craft->model);
            if (craft->craftAnim->craftType < 0) {
                rs_free(craft->craftAnim);
                craft->craftAnim = NULL;
            }
            createMeshGlows(&craft->glow, (struct MeshInstance *)craft->model);
            if (rs_strcmp("imp_shuttle", (char *)concertHallBackdropCrafts[craft->craftIndex].name) == 0) {
                matA = (u8 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)craft->model, "wngrot_a", &keyA);
                composeInterpolatedNodeMatrices(matA, (u8 *)findMeshInstanceNodeByName((struct UnkHmtOwner *)craft->model, "wngrot_b", &keyB),
                                                keyA, keyB, 115.0f);
            }
            craft->fade = 0.0f;
            craft->showTime = 0.0f;
            craft->state = 0;
        }
        break;
    }
    craft->spin += dt * 30.0f;
    if (craft->fade * fade > 0.05f) {
        sc = concertHallBackdropCrafts[craft->craftIndex].scale * quadraticEaseInOut(craft->fade) * 0.2f * fade;
        m = MODEL_MAT_OF(craft->model);
        buildScaleMat34(m, sc, sc, sc);
        rotateMat34Y(m, craft->spin);
        rotateMat34X(m, sinf(gMenuAnimTime) * 10.0f + 5.0f);
        rotateMat34Z(m, sinf(gMenuAnimTime * 0.5f) * 2.5f);
        translateMat34(m, 0.0f, concertHallBackdropCrafts[craft->craftIndex].yoff + 0.1f, 7.0f);
        craft->model->link.next = head = *list;
        if (head != NULL) {
            craft->model->link.next->prev = &craft->model->link;
        }
        craft->model->link.prev = NULL;
        *list = &craft->model->link;
    }
}

char *getPlayerRankString(s32 rank) {
    return getGameOrFrontText(rank + 0x92);
}

void shutdownMenuMessagingAndSpeech(u8 stopSpeech) {
    shutdownBackdropDecodeWorker();
    if (stopSpeech) {
        finalizeCurrentSpeechBuffer();
    }
}

void cueMenuScreenAudioA(void) {
    pushSndGroup(1);
    loadSongFileById(gMainLoopWorkerId, 1);
    sndVolume(0x7F, 0x32, 0xFE);
    sndVolume(0x78, 0x32, 0xFD);
    gMenuEchoConfigA.ringBufferMs = 0xA0;
    gMenuEchoConfigA.tapCount = 1;
    gMenuEchoConfigA.tapDelayMs[0] = 0x9B;
    gMenuEchoConfigA.tapGain[0] = 0x78;
    gMenuEchoConfigA.feedback = 0x41;
    gMenuEchoConfigA.filterCoef[0] = 0x51E;
    gMenuEchoConfigA.filterCoef[1] = 0xF5C;
    gMenuEchoConfigA.filterCoef[2] = 0x1999;
    gMenuEchoConfigA.filterEnabled = 1;
    gMenuEchoConfigA.filterCoef[3] = 0x800;
    setEchoConfigIfSynthActive(&gMenuEchoConfigA);
}

void preloadMenuMusicSetA(void) {
    pushSndGroup(0xCU);
    pushSndGroup(0x1DU);
    loadSongFileById(gMainLoopWorkerId, 0x1C);
    loadSongFileById(gMainLoopWorkerId, 0x35);
    loadSongFileById(gMainLoopWorkerId, 0x36);
    loadSongFileById(gMainLoopWorkerId, 0x37);
    sndVolume(0x7FU, 0x32U, 0xFEU);
    sndVolume(0x78U, 0x32U, 0xFDU);
}

void cueMenuScreenAudioB(void) {
    pushSndGroup(0x1D);
    loadSongFileById(gMainLoopWorkerId, 0x3B);
    sndVolume(0x7F, 0x32, 0xFE);
    sndVolume(0x78, 0x32, 0xFD);
    gMenuEchoConfigB.ringBufferMs = 0xA0;
    gMenuEchoConfigB.tapCount = 1;
    gMenuEchoConfigB.tapDelayMs[0] = 0x9B;
    gMenuEchoConfigB.tapGain[0] = 0x78;
    gMenuEchoConfigB.feedback = 0x41;
    gMenuEchoConfigB.filterCoef[0] = 0x51E;
    gMenuEchoConfigB.filterCoef[1] = 0xF5C;
    gMenuEchoConfigB.filterCoef[2] = 0x1999;
    gMenuEchoConfigB.filterEnabled = 1;
    gMenuEchoConfigB.filterCoef[3] = 0x800;
    setEchoConfigIfSynthActive(&gMenuEchoConfigB);
}

void cueMenuScreenAudioC(void) {
    gMenuEchoConfigC.ringBufferMs = 0xA0;
    gMenuEchoConfigC.tapCount = 1;
    gMenuEchoConfigC.tapDelayMs[0] = 0xA0;
    gMenuEchoConfigC.tapGain[0] = 0x78;
    gMenuEchoConfigC.feedback = 0x32;
    gMenuEchoConfigC.filterCoef[0] = 0x51E;
    gMenuEchoConfigC.filterCoef[1] = 0xF5C;
    gMenuEchoConfigC.filterCoef[2] = 0x1999;
    gMenuEchoConfigC.filterEnabled = 1;
    gMenuEchoConfigC.filterCoef[3] = 0x800;
    setEchoConfigIfSynthActive(&gMenuEchoConfigC);
    pushSndGroup(0x20);
    loadSongFileById(gMainLoopWorkerId, 0x5E);
    sndVolume(0x7F, 0x32, 0xFE);
    sndVolume(0x78, 0x32, 0xFD);
}

void getControllerSettingsTitle(char *title) {
    if (gGameSettings.languageSelect == LANGUAGE_FR) {
        sprintf(title, "%s %s", getGameOrFrontText(0xB1), getGameOrFrontText(gGameSettings.controllerSetting + 0x7F));
    } else {
        sprintf(title, "%s %s", getGameOrFrontText(gGameSettings.controllerSetting + 0x7F), getGameOrFrontText(0xB1));
    }
}

void setAccountScreenAlpha(f32 alpha, u8 slots, u8 rows, u8 selected, u8 onlySelected) {
    u8 i;

    if (rows) {
        for (i = 2; i < 5; i++) {
            setFontTextAlpha(5, i, (u8)(alpha * 254.0f));
        }
    }
    if (slots) {
        i = 0;
        do {
            if (i == gSelectedSaveSlot) {
                if (!selected) {
                    goto next;
                }
            } else if (onlySelected) {
                goto next;
            }
            gMenuSaveSlots[i].alpha = alpha;
next:
            i++;
        } while (i < 3);
    }
}

void loadControllerModel(struct MenuCameraSetup *camera UNUSED) {
    load_hmt_and_hob(strMenuControllerHob, NULL, 0, 0);
    // the call goes through a void * return type: a struct pointer return reschedules this function (DIFF 9)
    gControllerModel = ((void *(*)(u8 *))instantiateHobObjectByName)((u8 *)strMenuController);
    setMeshInstanceFlags(gControllerModel, NULL, 0x01060000, 0);
    loadHelmetModel();
    loadRogueLogoModels(1, 0);
}

void loadHelmetModel(void) {
    load_hmt_and_hob(strMenuHelmetHob, NULL, 0, 0);
    gHelmetModel = instantiateHobObjectByName(strMenuHelmet);
    setMeshInstanceFlags(gHelmetModel, NULL, 0x60000, 0);
    ((struct meshdef0_inner *)findMeshInstanceNodeByName(gHelmetModel, strMenuLayer0, NULL))->meshdef1_pointer->sourceMesh->flags |= 0x800000;
}

void resetMenuElementInputState(struct MenuView *view) {
    view->count = 0;
    view->activeRows = 0;
}

void layoutMenuRowTexts(struct MenuView *view, u32 mask, u8 mode) {
    u32 i;
    struct ui_element_mk2 *elem;

    for (i = 0; i < view->count; i++) {
        if (mask & (1 << i)) {
            setFontText(5, view->text[i], (u16)i, (s16)((u16)view->pos[i].x - 0x100), (s16)((u16)view->pos[i].y + (view->baseY + (i * 0x24 - view->count * 18))));
            scaleFontTextAboutCenter(5, (u16)i, view->scale[i]);
            if (mode == 1) {
                setFontTextAlpha(5, (u16)i, 0);
            }
            elem = getFontTextElement(5, (u16)i);
            view->animX[i] = elem->xpos;
            view->animY[i] = elem->ypos;
        }
    }
}

struct ScreenWipeMeshBlob *allocScreenWipeMesh(void);

struct ScreenWipeHandle *allocScreenWipe(void) {
    struct ScreenWipeHandle *obj = rs_malloc(sizeof(*obj), 0);

    obj->mesh = allocScreenWipeMesh();
    return obj;
}

struct ScreenWipeState {
    s32 progress;
    struct TextureContext *oldImage;
    struct TextureContext *newImage;
    u8 direction;
    u8 pad0D[3];
    s32 lastColumn;
};

void updateScreenWipeMesh(struct ScreenWipeState *);

void startScreenWipe(struct ScreenWipeState *wipe, s32 unused UNUSED, struct TextureContext *oldImage, struct TextureContext *newImage) {
    wipe->direction = rs64_wipe_direction(rand() & 1);
    wipe->progress = 0;
    wipe->oldImage = oldImage;
    wipe->newImage = newImage;
    wipe->lastColumn = 0xCDCD;
    updateScreenWipeMesh(wipe);
}

void resetLetterWheel(struct LetterWheel *wheel, f32 height, f32 pitch) {
    wheel->rollVel = 0.0f;
    wheel->height = height;
    wheel->pitch = pitch;
    wheel->angle = 86.8997f;
}

void applyMenuCheatCode(char *code) {
    u8 changed;

    changed = 0;
    switch (applyCheatCodeFromInput(code, 0U, &changed)) {
        case 0:
            sndFXStart(0x67, 0x6E, 0x40);
            break;
        case 1:
            sndFXStart(0x18, 0x5F, 0x40);
            break;
        default:
            break;
    }
    if (changed != 0) {
        serializeSettingsToSaveAndPersist();
    }
}

s16 getBiographyLineIndent(s16 y) {
    s16 indent;

    if (biographies[gBiographyIndex].indentEndY > y) {
        indent = biographies[gBiographyIndex].indent;
    } else {
        indent = 0;
    }
    return indent;
}

struct EliteRoguesState *resetEliteRoguesState(void) {
    gEliteRoguesState.state = 0;
    gEliteRoguesState.start = 0;
    gEliteRoguesState.timer = 0;
    return &gEliteRoguesState;
}

u8 *createUiSpriteAt(struct TextureContext *, s32, s32);

struct VolumeSliderShadow {
    struct ui_element *bottom;
    struct ui_element *right;
    struct ui_element *owner;
    f32 size;
    u16 ownerWidth;
    u16 ownerHeight;
};

struct VolumeSlider {
    struct ui_element bar;
    struct ui_element back;
    struct VolumeSliderShadow shadow;
    u8 hidden;
};

void createVolumeSlider(struct UiLookupTable *table, u8 priority) {
    gVolumeSlider = createUiSpriteAt(allocBlankTextureContext(0x80, 0x10), -0x40, 0x50);
    insertLookupEntry(table, gVolumeSlider, priority - 1);
    insertLookupEntry(table, (gVolumeSlider + offsetof(struct VolumeSlider, back)), priority);
    createDropShadowSprites(table, (struct DropShadow *)(gVolumeSlider + offsetof(struct VolumeSlider, shadow)), (struct ui_element *)(gVolumeSlider + offsetof(struct VolumeSlider, back)), 0x80, 0x10, 5.0f, priority);
    gVolumeSlider[offsetof(struct VolumeSlider, hidden)] = 0;
}

u8 *createUiSpriteAt(struct TextureContext *tex, s32 x, s32 y) {
    struct ui_element *bar = rs_malloc(sizeof(struct VolumeSlider), 0);
    struct ui_element *back;
    struct ui_element *src;

    rs_memset(bar, 0, sizeof(struct VolumeSlider));
    src = getTextureContextUiElement(tex);
    back = &bar[1];
    bar->xpos = back->xpos = (s16)x;
    bar->ypos = back->ypos = (s16)y;
    bar->height_scale = back->height_scale = 1.0f;
    bar->width_scale = back->width_scale = 1.0f;
    bar->flags |= 3;
    back->flags |= 3;
    bar->texture_id_pointer = back->texture_id_pointer = src->texture_id_pointer;
    bar->texture_count = back->texture_count = 2;
    bar->tileRows = back->tileRows = 1;
    bar->rgba.r = 0xFF;
    bar->rgba.g = 0x8F;
    bar->rgba.b = 0x20;
    back->rgba.r = 0x18;
    back->rgba.g = 0x28;
    back->rgba.b = 0x48;
    return (u8 *)bar;
}

void updateVolumeSlider(struct UiLookupTable *table, f32 fade, f32 y, s32 volume) {
    struct ui_element *bar;
    struct ui_element *back;
    s32 level;
    f32 alphaF;
    s32 alpha;
    s32 show;

    bar = (struct ui_element *)gVolumeSlider;
    level = volume & 0xFF;
    alphaF = fade * 255.0f;
    back = bar + 1;
    bar->width_scale = (f32)level / 127.0f;
    alpha = (u32)alphaF;
    show = 0;
    back->rgba.a = alpha;
    bar->rgba.a = alpha;
    back->ypos = y;
    bar->ypos = y;
    if (fade != 0.0f && bar->width_scale != 0.0f) {
        show = 1;
    }
    setLookupEntryActive(table, bar, show);
    show = 1;
    if (fade == 0.0f) {
        show = 0;
    }
    setLookupEntryActive(table, back, show);
    layoutDropShadowSprites(table, table, (void *)(gVolumeSlider + offsetof(struct VolumeSlider, shadow)), 0.0f);
}

void setResultsTextAlpha(f32 fade, f32 dt UNUSED) { // callers pass the frame step too; it is unused
    u8 i;
    u8 alpha;

    alpha = fade * 254.0f;
    for (i = 0; i < 4; i++) {
        setFontTextAlpha(5U, i, alpha);
    }
    for (i = 2; i < 0x10; i++) {
        setFontTextAlpha(8U, i, alpha);
    }
}

struct CreditsState *allocCreditsState(void) {
    struct CreditsState *credits = rs_malloc(sizeof(*credits), 0);
    u8 i;

    rs_memset(credits, 0, sizeof(*credits));
    loadFont((u32)gMenuUiElementTable, 9, 0x12, 0x1000);
    insertFontTextElements(9, 0x14);
    for (i = 0; i < 0x12; i++) {
        getFontTextElement(9, i);
        setFontTextColor(9, i, &mainMenuLightBlueColor);
    }
    credits->textStart = (u8 *)gCreditsTextPtr;
    credits->cursor = (u8 *)gCreditsTextPtr;
    credits->scrollMode = 0;
    credits->state = 0;
    credits->lastPage = 0;
    return credits;
}

void allocCreditsLineBuffers(struct CreditsState *credits) {
    u8 i;

    for (i = 0; i < 16; i++) {
        if (i >= 2) {
            credits->lineBuffers[i - 2] = rs_malloc(0x80, 0);
        }
    }
    credits->leftColumn = rs_malloc(0x1000, 0);
    credits->rightColumn = rs_malloc(0x1000, 0);
    credits->scrollY = 0;
    credits->scrollSpeed = 18.5f;
}

void freeCreditsLineBuffers(struct CreditsState *credits) {
    u8 i;

    rs_free(credits->leftColumn);
    rs_free(credits->rightColumn);
    for (i = 2; i < 16; i++) {
        rs_free(credits->lineBuffers[i - 2]);
    }
}

void scaleEmblemShadowSprite(f32 scale, u8 logo) {
    f32 height;
    f32 width;
    f32 x;
    f32 y;

    if (scale > 0.05f) {
        height = scale * 1.675f;
        width = height * 512.0f / 640.0f;
        gEmblemShadowSprite->width_scale = width;
        if (logo) {
            gEmblemShadowSprite->width_scale = width * 1.075f;
        }
        gEmblemShadowSprite->height_scale = height;
        if (logo) {
            gEmblemShadowSprite->height_scale = height * 1.075f;
        }
        x = gEmblemShadowSprite->width_scale * -128.0f + 14.0f;
        y = gEmblemShadowSprite->height_scale * -128.0f + 18.0f;
        setTextureContextPos(gEmblemShadowTexture, (s16)x, (s16)y);
    }
    setLookupEntryActive(gMenuBackUiElementTable, gEmblemShadowSprite, scale > 0.05f);
}

void setMedalCountTextAlpha(f32 alpha) {
    u8 alphaByte;

    alphaByte = alpha * 254.0f;
    setFontTextAlpha(8U, 1U, alphaByte);
    setFontTextAlpha(8U, 2U, alphaByte);
    setFontTextAlpha(8U, 3U, alphaByte);
}

void setPendingMenuTitle(struct MenuView *view, char *title) {
    if (view->titleFade == 0.0f) {
        view->pendingTitle = title;
    }
}

void queueSaveSlotImage(u8 slot, char *name) {
    updateSaveSlotImages(slot, name, 0.0f);
}

void initWaterSprayEffectAndSfx(void);

struct BackdropCraftState *initMenuBackdropAndPickRandom(void) {
    struct BackdropCraftState *s = rs_malloc(sizeof(*s), 0);
    u8 i;

    rs_memset(s, 0, sizeof(*s));
    for (i = 0; i < 18; i++) {
        load_hmt_and_hob(concertHallBackdropCrafts[i].path, NULL, 0, 0);
    }
    initWaterSprayEffectAndSfx();
    s->state = 2;
    s->craftIndex = (s16)rand() % 18;
    s->showTime = 0;
    s->fade = 0;
    s->model = 0;
    return s;
}

void initSongAssetLoadWorker(u8 priority) {
    gSongLoadWorkerId = registerServiceWorker(4U, 0x800, priority, tickSongAssetLoadWorker);
    startServiceWorker(gSongLoadWorkerId);
}

void shutdownSongAssetLoadWorker(void) {
    if (gSongLoadWorkerId != -1) {
        unregisterServiceWorker(gSongLoadWorkerId);
    }
}

void tickSongAssetLoadWorker(OSId *self) {
    struct SongLoadRequest *req;
    u8 reply[offsetof(struct ServiceMessage, senderId) + 4];

    while (1) {
        req = recvServiceMessage(*self);
        ((s32 (*)(s32))pushSndGroup)(req->bank);
        loadSongFileById(*self, req->song);
        sendServiceMessage(*self, req->replyTo, (struct ServiceMessage *)reply, 0);
        rs_free(req);
    }
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/menu_screens", fake_func_800C5898);

const u32 rodata_junk_11B970[] = {
    0xAC680000,
    0xAC690004,
    0xAC6A0008,
};
