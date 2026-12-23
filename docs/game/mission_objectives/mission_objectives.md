# Mission Objectives

```cpp
struct simpleCheckHandle {
    /* 0x00 */ void (*handle)(void);
    union {
        struct {
            /* 0x04 */ u8  objectiveBooleanIndex;
            /* 0x05 */ u8  objectiveBooleanValue;
            /* 0x06 */ u8  objectiveCountIndex;
            /* 0x07 */ u8  unk07;
        };
        /* 0x04 */ f32 timer;
    }
    /* 0x08 */ u32 objectiveCountValue;
    /* 0x0C */ u8  checkType; // 0 = objective check, 1 = timer check
    /* 0x0D */ u8  unk0D;
    /* 0x0E */ u8  active;
    /* 0x0F */ u8  unk0F; // might be padding?
}; // size = 0x10

struct simpleCheckHandle simpleCheckHandles[0x30];

u8  gObjectiveBooleans[0x80];
u32 gObjectiveCounts[0x80];
f32 gObjectiveTimers[8];

struct LevelObjectiveScript {
    /* 0x0 */ s32 (*initializeObjectTracking)(void);
    /* 0x4 */ s32 (*handlePlayerRespawn)(void);
    /* 0x8 */ s32 (*calculateFriendliesSaved)(void);
    /* 0xC */ s32 (*checkComplexObjectives)(f32 dt);
}; // size = 0x10

// src/mission_overlay/objective_tracking.c, indexed by gCurrentLevel
struct LevelObjectiveScript levelObjectiveHandlers[0x15] = {
    { lv0_initializeObjectTracking, lv0_handlePlayerRespawn, lv0_calculateFriendliesSaved, lv0_checkComplexObjectives },
    { lv1_initializeObjectTracking, lv1_handlePlayerRespawn, lv1_calculateFriendliesSaved, lv1_checkComplexObjectives },
    ...
    { lvk_initializeObjectTracking, lvk_handlePlayerRespawn, lvk_calculateFriendliesSaved, lvk_checkComplexObjectives },
};
```

In-mission events are tracked in 3 main ways.

1) Booleans
2) Counts
3) Timers

There are a couple other things that are checked (like distance between the player and an object) but they aren't tracked in any special way.

## Booleans

There are a maximum of 128 booleans that can be tracked.
When something happens (usually something getting destroyed) a boolean gets set in the `gObjectiveBooleans` array.

## Counts

When something happens (pretty well always something getting destroyed) some count in `gObjectiveCounts` is incremented (or, on occasion, set).

## Timers

There are 8 timers in total, found in `gObjectiveTimers`.
They all seem to count up from when the level starts, although there are several instances of the timers being (re)set.

## Simple Checks

What I'm dubbing "simple" checks are checks that check exactly one boolean, count, or timer.
These checks are handled by `struct simpleCheckHandles`.
When the given condition is met (a boolean gets set, a count reaches a value, a timer runs out), the `handle` function pointer is invoked.
Its interesting, these check types don't reference the `gObjectiveTimers`, instead they have their own count down timers.

These checks are set up by each level's `lvN_initializeObjectTracking`, the first slot of the `levelObjectiveHandlers` table.

NPCs are part of the [DAT file](../dat_files/dat_file.md), and they (optionally) have booleans and counts associated with them.
When an NPC dies it calls `datItemSetObjectiveBooleanCount`, adjusting those associated checks.
An interesting thing to note is that NPCs will only ever have 1 boolean associated with them, but can have up to 2 counts.
For example, the probe droids in the 1st level (Ambust at Mos Eisley) modify 2 counts.
One for "droids in group destroyed" and the other for "total droids destroyed".

## Complex Checks

So called "complex" checks are checks that

- Check more than one boolean/count/timer
- Check NPC health
- Check distance to player
- Other non-simple checks
- Some combination thereof

Its pretty common for these checks to be accompanied by auxiallary booleans (`u32`s instead of `u8`s) which are in effect "I've already been triggered" trackers.
That way voicelines and other side effects don't happen multiple times.

These checks are handled by each level's `lvN_checkComplexObjectives`, the fourth slot of the `levelObjectiveHandlers` table,
called every frame with the frame time `dt`.

## Friendlies Saved

Calculation of friendlies saved is handled by each level's `lvN_calculateFriendliesSaved`, the third slot of the `levelObjectiveHandlers` table.
The usual method used is to take the total number of friendlies in the level (a hard coded value) and subtract the number of friendlies destoryed (stored in `gObjectiveCounts`).
If there's multiple types of friendlies that can be destroyed (say, buildings and wingmen), they are usually tracked in different counts.

## Player respawn

The second slot of the `levelObjectiveHandlers` table (`handlePlayerRespawn`, the `lvN_handlePlayerRespawn` functions) runs when the player
loses a life but has lives left: `mission_flow.c` enters mode 1, and one second into it calls the slot right after
`resetHudLivesAndRadar`. Most levels do nothing there. Level 8 (Rescue on Kessel) clears its cargo-car music state
and restarts the ambient track.

## Per-level names

The per-level scripts are `src/mission_overlay/level_objective_handling/lv_<N>.c`, where `<N>` is the level index
(0-9, then `a` = 10 up to `k` = 20). Their functions are `lv<N>_...` and their globals `gLv<N>...` (`gLv8CargoMusicActive`,
`gLvBSpeechCooldownActive`). Most of those globals are "already triggered" guards for the complex checks above.

| File | Index | Level (`enum Level`, `include/levels.h`) |
|---|---|---|
| `lv_0.c` | 0x00 | Ambush at Mos Eisley (`LEVEL_MOSEISLEY`) |
| `lv_1.c` | 0x01 | Rendezvous on Barkhesh (`LEVEL_BARKHESH`) |
| `lv_2.c` | 0x02 | The Search for the Nonnah (`LEVEL_NONNAH`) |
| `lv_3.c` | 0x03 | Defection at Corellia (`LEVEL_CORELLIA`) |
| `lv_4.c` | 0x04 | Liberation of Gerrard V (`LEVEL_GERRARDV`) |
| `lv_5.c` | 0x05 | The Jade Moon (`LEVEL_JADEMOON`) |
| `lv_6.c` | 0x06 | Imperial Construction Yards (`LEVEL_CONST_YARD`) |
| `lv_7.c` | 0x07 | Assault on Kile II (`LEVEL_KILEII`) |
| `lv_8.c` | 0x08 | Rescue on Kessel (`LEVEL_KESSEL_RESCUE`) |
| `lv_9.c` | 0x09 | Prisons of Kessel (`LEVEL_KESSEL_PRISON`) |
| `lv_a.c` | 0x0A | Battle Above Taloraan (`LEVEL_TALORAAN`) |
| `lv_b.c` | 0x0B | Escape from Fest (`LEVEL_FEST`) |
| `lv_c.c` | 0x0C | Blockade on Chandrila (`LEVEL_CHANDRILA`) |
| `lv_d.c` | 0x0D | Raid on Sullust (`LEVEL_SULLUST`) |
| `lv_e.c` | 0x0E | Moff Seerdon's Revenge on Thyferra (`LEVEL_THYFERRA`) |
| `lv_f.c` | 0x0F | The Battle of Calamari (`LEVEL_CALAMARI`) |
| `lv_g.c` | 0x10 | Beggar's Canyon, the bonus race (`LEVEL_BEGGARS_CANYON`) |
| `lv_h.c` | 0x11 | The Death Star Trench Run (`LEVEL_TRENCH_RUN`) |
| `lv_i.c` | 0x12 | Battle of Hoth (`LEVEL_HOTH`) |
| `lv_j.c` | 0x13 | LucasArts logo scene, an empty slot (`LEVEL_LOGO`) |
| `lv_k.c` | 0x14 | AT-ST level (`LEVEL_ATST`) |

## Reading a level script

- **Voice lines.** `playObjectiveVoiceLine1/2(clip, ...)` take a voice clip id. `voiceIdtoTextIdMap[clip]`
  (`src/main/speech_playback.c`) gives the subtitle text id, and the English voice text is the section of
  [unmasked_text.txt](../text_files/unmasked_text.txt) that starts at line 2186 (`0x0000: " "`, `0x0001: "Raowr!"`).
  The handlers in `lv_c` to `lv_k` are named after the lines they play this way (clip `0x37` on Chandrila is
  "Commander! The train is under attack!").
- **Fail and win.** `setHudEnableBit4` ends the mission as a failure (it goes with "mission is a failure" lines) and
  `setHudEnableBit8` as a win. `setHudFlagBit40AndStoreArg(name)` cuts to the named DAT camera (`Camera_Win`,
  `MOFF_SEERDON_CAMERA`), and `activateObjectiveCompleteFlag(n)` ticks off objective `n` (1-8).
- **Stage music.** Several levels switch `MUSICRNG_LevelSettings` tracks by distance to a DAT item, with a hold timer
  before dropping back (`lvc_updateTrainMusic`, `lvf_updateDevastatorMusic`).
