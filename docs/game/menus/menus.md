# Menus

## Main Menu Stuff

There's a struct at `0x800CE730` that is `0xF8` bytes big.
It appears to be related to the text shown on the menu screens.
I don't currently know what all the entries in it are, but I have a good idea about a lot of them

```cpp
enum Menu {
    /* 0x0 */ MAIN_MENU,
    /* 0x1 */ ACCOUNT_SELECTION,
    /* 0x2 */ OPTIONS,
    /* 0x3 */ GAME_SETTINGS,
    /* 0x4 */ ELITE_ROGUES,
    /* 0x5 */ CONTROLLER_SETTINGS,
    /* 0x6 */ SOUND_SETTINGS,
    /* 0x7 */ CHEAT_MENU,
    /* 0x8 */ BIOGRAPHIES,
    /* 0x9 */ LANGUAGE_SELECT,
    /* 0xA */ SHOWROOM,
    /* 0xB */ CONCERT_HALL,
    /* 0xC */ AT_THE_MOVIES,
    /* 0xD */ NUM_MENUS,
};

struct D_800CE730_type {
    /* 0x00 */ char *screen_title;
    /* 0x04 */ u8 current_menu; // Should really be an `enum Menu` but enums are sized too big
    /* 0x05 */ u8 back_menu; // that is, the menu you'll go back to when selecting the "Back" option
    /* 0x06 */ u16 unk06;
    /* 0x08 */ char *menu_entries[8];
    /*
    based on a switch/case found in runMainMenu (func_800B47C4) these might be a sub-type for each menu entry
    not all valid entries are handled in that switch/case
    sub-type 00: empty (but active) entry?
    sub-type 01: go to a sub-menu?
    sub-type 02: start the mission (the `launch` case of runMainMenu)
    sub-type 03: name/rank for highlighted account
    sub-type 05: on/off styled setting
    sub-type 06: biography back
    sub-type 07: biography left arrows
    sub-type 08: biography right arrows
    sub-type 09: erase game
    sub-type 11:
    sub-type 12:
    sub-type 14: game settings restore defaults
    sub-type 15: sound settings restore defaults
    sub-type 16:
    sub-type 17:
    sub-type 18: passcode "enter code"
    sub-type 19: passcode back
    sub-type 20: passcode text (not the wheel, the text above it)
    sub-type 21: music volume
    sub-type 22: sfx volume
    sub-type 23: speech volume
    sub-type 24: language menu entries
    sub-type 25: "nomral" back
    sub-type 26: 
    sub-type 27: concert hall left arrows
    sub-type 28: concert hall right arrows
    sub-type 29: concert hall song name
    */
    /* 0x28 */ u8 unk28[8];
    /* 0x30 */ s16 entry_xy_offsets[8][2]; // could maybe be struct, but an array works just as well
    /* 0x50 */ s16 title_xy_offset[2];
    /* 0x54 */ f32 entry_size_scaler[8];
    /*
    numbers found here have different meanings, dependent on the "sub-type" found in unk28
    e.g. a 01 entry in unk28 would indicate the value found here is the `enum Menu` value of the sub-menu you'll go to
    */
    /* 0x74 */ u32 unk74[8];
    /* 0x94 */ u8 current_menu_entry;
    /* 0x95 */ u8 num_menu_entries; // This doesn't alway match the visible menu entries, so there's likely a nuance I'm missing
    /* 0x96 */ s16 overall_y_offset;
    /*
    Each bit is used to indicate whether a given menu entry is "active" (has actual text) or "inactive"
    u16 entry15 : 1;
    u16 entry14 : 1;
    ...
    u16 entry1  : 1;
    u16 entry0  : 1;
    */
    /* 0x98 */ u16 active_entries;
    /* 0x9A */ u16 unk9A;
    /* 0x9C */ f32 unk9C; // Changes whenever you move to a new menu entry, some type of timer
    /* 0xA0 */ f32 highlight_timer;
    /* 0xA4 */ f32 unkA4;
    /* 0xA8 */ f32 unkA8;
    /* 0xAC */ f32 unkAC;
    /* 0xB0 */ f32 unkB0[8];
    /* 0xD0 */ f32 unkD0[8];
    /* 0xF0 */ f32 unkF0[2];
}; // size = 0xF8

struct D_800CE730_type D_800CE730;
```

`runMainMenu` (func_800B47C4) is the whole main-menu loop: it loads the models and music, runs the menu state machine (accounts, biographies, controller, volumes, passcodes, Elite Rogues) and renders each frame.
`setupMenuData` (func_800BA0F0) and `updateMenuPerFrame` (func_800BB394) are deeply involved with the menus.
`setupMenuData` sets up `gCurrentMenuData` (`D_800CE730`, `struct MenuView` in `menu_screens.c`) based on whichever menu you're in.
`updateMenuPerFrame` handles the second-to-second details of a menu (text highliting for example).

```cpp
struct D_800CC89C_type {
    /* 0x00 */ u16 name_text_id;
    /* 0x02 */ u16 unk02; // padding, maybe?
    /* 0x04 */ char *image_asset_name;
    /* 0x08 */ u16 image_width;
    /* 0x0A */ u16 image_height;
    /* 0x0C */ u16 image_x_offset;
    /* 0x0E */ u16 image_y_offset;
    /* 0x10 */ s16 name_x_offset;
    /* 0x12 */ u16 biography_text_id;
    /* 0x14 */ u16 unk14; // x-offset of the indent in the text. Modifying this can have weird side-effects
    /* 0x16 */ u16 unk16; // y-offset of where the biography text stops taking the picture into account
    /* 0x18 */ u16 unk18[6]; // maximum of 5 real entries with the 6th being `0xFFFF` as an end-of-list entry
}; // size = 0x24

struct D_800CC89C_type D_800CC89C[6];
```

`800CC89C` 0x24 sized struct, something related to the text displayed on the Biographies menu
`gBiographyIndex` (`800CF150`) is the biography shown; `gBiographySlideDir` (`800CF151`) is -1 on entering the menu, 2 after "next" and 0 after "previous", and picks the row the cursor starts on. In the code the table is `biographies` (`struct PilotBiography`, `include/menu_overlay/menu_screens.h`).

```cpp
struct D_800CC974_type {
    /* 0x0 */ u16 option1_text_id;
    /* 0x2 */ u16 option2_text_id;
    /* 0x4 */ u8  D_80130B40_unk0C_byte;
    /* 0x5 */ u8  unk5; // padding?
    /* 0x6 */ u16 D_80130B40_unk0C_bit;
    /* 0x8 */ u16 unk8;
    /* 0xA */ u16 unkA;
}; // size = 0xC

struct D_800CC974_type D_800CC974[7];
```

`D_800CC974` 7 0xC sized structs related to the menu items seen on the Game Settings menu (see `handleGameSettingsMenu`); in the code it is `gameSettingsMenuEntries` (`struct SettingsMenuEntry`)

```cpp
struct D_800CCE1C_type {
    /* 0x0 */ char *song_name;
    /* 0x4 */ u32 song_id; // name is speculative
}; // size = 0x8

// 0x3D real entries, plus one entry with a null song_name
struct D_800CCE1C_type D_800CCE1C[0x3E];

u8 D_800CFE3D; // index of displayed song
u8 D_800CFE3E; // index of playing song
```

`D_800CCE1C` (`concertHallSongs`) is the song list of the `Concert Hall` menu. The second word is the song id: the Concert Hall looks it up in `songBankTable` (`D_800CD00C`) to find the sound bank to load.
The pointer part is pretty clear, its just a `char*`.
The `song_id` is speculative on my part though, I haven't figured out what that number actually is.

`gConcertHallDisplayIndex` (`D_800CFE3D`) is the index of the song being displayed, while `gConcertHallPlayingIndex` (`D_800CFE3E`) is the index of the song being played.

## Pause Menu Stuff

```cpp
struct PauseMenuStuff {
    /* 0x0 */ u16 flags;
    union {
        /* 0x2 */ u16 textId;
        /* 0x2 */ u16 objectiveNumber;
    };
    union
    {
        /* 0x4 */ u16 nextMenu;
        /* 0x4 */ u16 settingBit;
    };
}; // size = 0x6

struct PauseMenuStuff pauseMenuMissionObjectives[];
struct PauseMenuStuff pauseMenuGameSettings[];
struct PauseMenuStuff pauseMenuAudioSettings[];
struct PauseMenuStuff pauseMenuAbortLevel[];
```

Its hard to pin down the exact member names for things in `struct PauseMenuStuff`.
The `flags` part is pretty straightforward, its the other 2 members that are messy.
What represent appears to be highly context dependent.
For the sub-menu options on the main pause menu screen (the Mission Objectives), the last member is an indicator of which menu the option will take you to.
But when in the Game or Audio Settings menus they can represent the bit a particular setting modifies in `D_80130B40`.

## Hangar (craft selection)

The hangar is `src/menu_overlay/hangar_scene.c`. `hangarInitialize` fills `gHangarBayDescriptorArrayPtr` with 48
bays (bay 0 is the hangar model, bays 1-8 the crafts, then props, two transports, stars and the level's planet from
`hangarLevelPlanetNames`), reading positions and routes from `frontend/hangar.dat`. `runHangarSelectionFrame` runs
one frame and returns `gHangarSelectionResult` (craft id, 0xFFFFFE on cancel) or 0xFFFFFF while choosing.

`updateHangarBayScene` is a state machine on `hangarCameraState`: 0-1 intro fly-in, 2 moving between bays, 3 resting
on a bay, 4 moving to/from the hidden TIE interceptor bay, 5-7 the launch (craft lowers, moves to its anchor, exits),
8 done. The camera is an eye point (`gHangarCameraEye`) and a look-at point (`gHangarCameraTarget`), each evaluated
on one of the six `gHangarCamRoutes` splines at a time (`gHangarCameraOrbitAccum` / `gHangarTargetOrbitAccum`) that
converges to the per-bay values in `hangarBayEyeRouteTimes` / `hangarBayTargetRouteTimes`.

## Front-end screen loop

`menuOverlayInit` (`menu_init_and_unlocks.c`) runs the front end as a loop over `gMenuOverlayScreen`:
0 hangar (craft choice), 1 bridge level select, 2 main menu, 3 mission results, 4/5/7 debug choosers
(`runDebugOptionChooser`: difficulty, controller style, cutscene type), 6 intro crawl, 8 credits, 9 legal screen,
10 concert hall. 11 and 12 leave the loop (11 goes through the crawl / cutscene path, 12 straight into the
mission). Before each screen it copies that screen's entry of `menuScreenBootConfigs` (width, height, MusyX
voices and mix rate, buffer sizes in KiB) into `gBootConfig` and calls `applyVideoConfig`; `gSavedBootConfig`
holds the game's own copy, restored on exit. `gMenuOverlayActive` is 1 for the whole loop.

## Bridge level select

`bridge_level_select.c` is the level select on the bridge (the file name predates this). `runLevelSelectScreen`
builds the bit mask of selectable levels and runs `initLevelSelectScreen` / `tickLevelSelectScreen`.
`bridgeMenuState`: 0 set-up, 1 intro (0.5 s), 2 browsing levels (left/right), 3 craft view (A shows the craft
blueprints and the upgrade text; A again confirms), 4 leaving. `bridgeTransitionState` 1..3 fades the
hologram out, waits for the new `level%d` picture, then fades it in. C buttons open the typewriter briefing
(front text `0x21 + level`) and its voice line (`0x279 + level`); B leaves the craft view or cancels
(result `0xFFFFFE`).

## Backdrops, screen fade and drop shadows

`format_text_elements.c`. A `struct TextureContext` is an image cut into tiles (`width` x `height` per
tile), one HMT texture per tile, shown through one `ui_element`. Backdrop pictures are JPEGs, `backdrop/<name>`,
with an optional `backdrop/<name>alpha` mask (context flags `2`/`4`), decoded by `jfif_handling.c`
(`loadJfifAsset`, then `jfifReadTile` once per tile). `loadBackdropTextureContext` decodes on the calling thread;
`requestBackdropDecode` sends the job to `runBackdropDecodeWorker` (a service worker) and returns a token that
`pollBackdropDecodeReply` later receives. `loadNamedTextureDescriptor` loads a plain (non-JPEG) image the same way.

Every screen leaves through the same fade: `startScreenFade` stretches `gScreenFadeSprite` (64x16, alpha 0) over
the screen, `stepScreenFade` raises its alpha by `rate * 30 * dt` and returns 1 seven frames after it reaches
255, `endScreenFade` removes it. `attachDropShadow` / `updateDropShadow` put the `GRAD1` / `GRAD2` gradient
textures (built by `buildGradientTextures`) along the bottom and right edges of a sprite.

## Intro crawl

`intro_crawl.c` (named before its contents were known): `runIntroCrawl(ctrl, crawlId)` shows the planet title
(backdrop `planet_%d`), the `starwars_logo` model receding, and the crawl text (front text
`gIntroCrawlTextId[crawlId]`, one textured quad per glyph; `*` centres a line, `{` / `}` switch the glyph size),
then tilts up to the flyby: up to four crafts (`gPostIntroCrawlCraft`) follow the `route_%d` splines of
`frontend/starwars.dat` with 3D engine sounds. Once seen (unlock bit `crawlId + 1`), A or Start skips it.
