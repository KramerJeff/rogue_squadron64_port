# Cutscenes

There is one cutscene file per cutscene in the game, loaded from `cuts/id<level>_<type>` by `load_cutscene`
(`src/cinematic_overlay/cutscene_player.c`). I slightly annotated a [cutscene file](level_0_intro_cutscene)
for reference.

There are 3 types of cutscenes:

- "Intro" and "Extro" play at the beginning and end of a level.
- "Special": there are only two. Level `0x13` (`LEVEL_LOGO`) special is the boot logo sequence (the "nin", "f5" and
  "factor" backdrops, driven by `tickLogoCutscene`). Level 3 (Corellia) special is the ending: `playEndingCutscene`
  plays it after the last mission and passes the medal tier (all 16 levels bronze, silver or gold) in
  `gEndingMedalTier`; `tickEndingCutscene` shows the "big_cor" backdrop and tints the medal (entry 27) bronze,
  silver or gold. With no tier, `processCutsceneActions` disables the medal and drops the speech events.

```cpp
enum CutsceneType {
    /* 0x0 */ CUTSCENE_INTRO,
    /* 0x1 */ CUTSCENE_EXTRO,
    /* 0x2 */ CUTSCENE_SPECIAL,
    /* 0x3 */ NUM_CUTSCENE_TYPES,
};

// strings to be used to fill out a format string when searching for cutscene file assets
// "intro", "extro", "special"
char *cutsceneTypeStrings[NUM_CUTSCENE_TYPES];
```

The file has a fixed-size part of `0x25AC` bytes followed by the key tracks.

Cutscene files start with a "filename", seemingly the path and name of the file as it existed on the development box
Factor 5 used. This can be up to 64 characters long.

- `entryCount` (offset `0x4A`) counts the scene objects in `entries` (up to 60 `struct CutsceneObjectDef`).
- `eventCount` (offset `0x4E`) counts the events in `events` (up to 200 `struct CutsceneEvent`). `load_cutscene`
  sorts them by frame (`cuts_0058_bubble_sort`) and `spawnCutsceneEffectsAndCues` fires each one once the cutscene
  frame reaches it.
- `cameras` (offset `0x1318`) holds 6 camera track sets. The player starts with the first non-empty one; event type 4
  switches to another (and blanks the screen for 3 frames).
- Offset `0x25A8` (`keyCount`) counts the key tracks that start at offset `0x25AC`. Each key is three floats
  (`struct CinematicTrackKey`): value, slope and time. `sampleCutsceneTrack` samples a track linearly between keys,
  or with a 4-frame spline for the smooth tracks. The "track" indices in the camera sets and the scene objects point
  into this list; the values are positions (x 0.25), rotation axes and angles, scales and offsets, which is why they
  do not look like 3D points.

`gCurrentCutsceneFile` is a pointer to the currently loaded cutscene file (only valid while a cutscene is playing).

```cpp
struct CutsceneEvent {      // an event
    /* 0x00 */ u32 sub_type; // 0 speech, 1/2 song start/stop, 3 sfx, 4 camera switch, 5 effect, 6/7 enable/disable
                             // an entry, 8 weapon cue, 9 song fade time, 10 end, 11 wing move, 12 sfx stop, ...
    /* 0x04 */ u32 frame;
    /* 0x08 */ u32 param0;   // the arguments depend on sub_type
    /* 0x0C */ u32 param1;
    /* 0x10 */ u32 param2;
    /* 0x14 */ u32 param3;
}; // size = 0x18

struct CutsceneCameraTracks {      // a camera track set
    /* 0x00 */ u32 tracks[8];   // x, y, z, axis x/y/z, angle, view
}; // size = 0x20

struct CutsceneObjectDef {      // a scene object
    /* 0x00 */ char name[28];   // an asset path or name, matched against gCutsceneAssetPaths
    /* 0x1C */ u32 flags;       // low byte: 0x80 has a HOB, 0x40 animated tracks, low 6 bits parent index (0x3F root)
    /* 0x20 */ u32 tracks[11];  // track indices (or raw floats): x, y, z, scale, axis x/y/z, angle, offset x/y/z
}; // size = 0x4C

struct cuts_file_constant {
    /* 0x0000 */ char filename[64];
    /* 0x0040 */ u32 unk0040;
    /* 0x0044 */ u32 frameCount;
    /* 0x0048 */ u16 unk0048;
    /* 0x004A */ u16 entryCount;
    /* 0x004C */ u16 unk004C;
    /* 0x004E */ u16 eventCount;
    /* 0x0050 */ f32 duration;          // seconds
    /* 0x0054 */ f32 framesPerSecond;
    /* 0x0058 */ struct CutsceneEvent events[200];
    /* 0x1318 */ struct CutsceneCameraTracks cameras[6];
    /* 0x13D8 */ struct CutsceneObjectDef entries[60];
    /* 0x25A8 */ u32 keyCount;
    /* 0x25AC */ // the key tracks follow
}; // size = 0x25AC
```

`gCutsceneEntries` is a list of `entryCount` `struct CutsceneEntry` (`include/cinematic_overlay/cutscene_player.h`),
the runtime state of each scene object: its HOB or mesh instance, its asset index and flags, its scene node, its
animation slot, world matrix and position, its shadow and its 3D sound.

There are 32 entries of size `0x5C` in `gCutsceneAssetPaths` (`struct CutsceneAssetPath`). They are the ships and
buildings the cutscenes use: the asset's path, its name, the path to its animation data, a scale and flags (0x01
craft model with env map, 0x02 3D sound, 0x04 shadow, 0x08, 0x10 named mesh instance, 0x20/0x40 load options).
`cutsceneAssetShadowParams` holds the matching shadow sizes and offsets.

```cpp
struct CutsceneAssetPath {
    /* 0x00 */ char path[32];
    /* 0x20 */ char name[16];
    /* 0x30 */ u8 unk30[12];
    /* 0x3C */ char anim[24];
    /* 0x54 */ f32 scale;
    /* 0x58 */ u32 flags;
}; // size = 0x5C

struct CutsceneAssetPath gCutsceneAssetPaths[32];
```
