# Running the game

How to run `rs64`: every option, environment variable and milestone, the windows and keys, saves and settings, and
running on the Thor over `adb`. Building is in [`building.md`](building.md). The Android app is in
[`thor_app.md`](thor_app.md).

## Quick start

```sh
build/native/rs64 --rom rogue_squadron.z64 --save-dir save
```

With a display this opens two windows: the game (960x720, resizable) and the Thor's bottom screen (620x540).
`--one-screen` keeps one window with the N64's HUD. Without `--save-dir` nothing is saved and settings are not kept.

## Options

Read from `usage()` and the option loop in `port/src/main.c`. `rs64 --help` prints the usage text.

### All builds

| Option | Meaning |
|---|---|
| `--rom <file.z64>` | The ROM. Required |
| `--save-dir <dir>` | Folder for `eeprom.bin` (the save) and `settings.ini`. The folder must exist. HD packs are also looked for in `<dir>/texture_packs` |
| `--no-settings` | Do not read or write `settings.ini`; run on defaults. Every test passes it |
| `--exit-at <milestone>[#<count>][+<seconds>]` | Exit when the milestone has been reached `count` times (default 1), then `seconds` later if given. With `+<seconds>` it prints `frames: <n> time: <s> retraces: <n>` for that span. With a screenshot, the picture is the second frame the game sends after that point |
| `--timeout <seconds>` | Dump every thread and exit 4 if the run is still going |
| `--headless` | Never open a window and use no GL. Cannot be combined with `--window` or `--screenshot` |
| `--window` | Insist on a window |
| `--screenshot <file.png>` | Write the last frame when the run exits. Without `--window` the run draws off screen through EGL at 320x240. Exit 77 if there is no EGL |
| `--render-size <width>x<height>` | Size of the render target. At least 320x240, at most 8192 a side |
| `--audio` | Play sound without a window (a window always plays sound) |
| `--audio-dump <file.wav>` | Write everything the game plays to a WAV file |
| `--demo <0-5>` | Make that attract demo the first one the title screen starts |
| `--hd-pack <pack.zip\|dir>` | Mount this HD texture pack and turn HD textures on for the run |
| `--help` | Print the usage text |

### Command-line builds only

The desktop `rs64` and the Android `rs64` run through `adb` have these. The app does not: its `librs64.so` refuses
them (CTest `android_flags`).

| Option | Meaning |
|---|---|
| `--mission <level>` | Boot straight into a level after the save loads. Decimal 0 to 18, or 20; 19 is not a level. Cannot be combined with `--demo` or `--screen` |
| `--fixed-step` | Make each mission frame take a fixed time (1/30 s, or 1/60 s when flying at 60) and pace from the timer, so runs repeat |

### Desktop builds only

These are compiled out of Android builds.

| Option | Meaning |
|---|---|
| `--input <script>` | Replace the live pad with an input script (syntax in [`testing.md`](testing.md)) |
| `--craft <0-8>` | With `--mission`: the craft to fly. 8 is the Naboo Starfighter and needs its two cheats |
| `--cutscene` | With `--mission`: play the level's opening cutscene |
| `--cheat <code>` | Enter a cheat code as the passcode screen would. Up to four, 8 characters each |
| `--complete-mission <mission frame>` | Ask the game to complete the mission at that mission frame |
| `--pause-at <milestone>[#<count>][+<seconds>]` | Pause the game as the app does when it goes to the background. Needs `--resume-after` |
| `--resume-after <seconds>` | Resume that long after the pause. Prints `paused at frame <n>` and `resumed at frame <n>`, counted like `frames:` of `--exit-at` |
| `--log-dir <dir>` | Send standard error to `<dir>/last_run.log`, keeping the run before as `previous_run.log`. The PERFORMANCE LOG setting writes there too |
| `--one-screen` | No bottom screen: one window and the N64's HUD. Cannot be combined with `--screenshot-bottom` |
| `--screenshot-bottom <file.png>` | Write the 1240x1080 bottom screen at exit. Works with `--headless` too |
| `--draw-distance <n64\|far\|max>` | Override the DRAW DISTANCE setting for the run |
| `--screen <name>` | Debug: boot straight to one screen and hold it, firing milestone `screen_shown`. Names: `logo`, `logo_end`, `legal`, `title`, `menu`, `bridge`, `hangar`, `crawl`, `cutscene`, `results`, `credits`, `concert`, `ending` |
| `--film <file>` | Debug: send every picture to a video program as the film file says, and exit when done. See [`trailers.md`](trailers.md#how-it-works) |
| `--save-input <file>` | Debug: write what the pad does in a mission as an [input script](testing.md#input-scripts). Turns `--fixed-step` on |
| `--paint-bars` | Debug: paint the widescreen side bars magenta instead of black |

### Exit codes

| Code | Meaning |
|---|---|
| 0 | Normal exit, including `--exit-at` |
| 1 | Bad options, an unreadable input script, or `--craft 8` without the Naboo Starfighter cheats |
| 2 | The ROM was refused, or the program could not place its memory |
| 3 | The game called a function the port does not have yet (`unimplemented: <name>`) |
| 4 | `--timeout` ran out |
| 77 | No EGL display for a screenshot. Tests treat it as a skip |
| 128 + signal | A crash. The watchdog aborts on a hang, which gives 134 |

## Milestones

`rs64` prints `milestone: <name>` on standard output as the game reaches each point. `--exit-at`, `--pause-at` and
input scripts use the names.

| Milestone | When |
|---|---|
| `main_loop` | The game's main loop starts |
| `first_frame` | The first frame is drawn |
| `save_loaded` | The save data has been read |
| `title_screen` | The title has faded in |
| `options`, `game_settings`, `sound_settings`, `controller_settings`, `biographies`, `elite_rogues` | That page under Options has faded in |
| `account_select`, `name_entry`, `name_confirm` | The save-slot screens are ready for input |
| `bridge`, `bridge_craft` | The bridge (level select) is ready; the craft prompt is ready |
| `hangar`, `hangar_launch` | The hangar is ready; a craft was chosen and the hangar closes |
| `demo_start` | An attract demo starts |
| `level_cutscene` | A level's opening cutscene starts |
| `mission_start` | A mission starts |
| `mission_frame` | Every 60th mission frame. Also prints `frame <n> pos <x> <y> <z>`. `mission_frame#5` is frame 300 |
| `mission_cutscene` | A cutscene inside a mission starts |
| `pause_menu` | The pause menu opens |
| `player_down`, `player_respawn` | The player's craft is lost; the player is back |
| `mission_complete`, `mission_end` | `--complete-mission` has made its request; the mission ends (any result) |
| `swipe_half` | The end-of-level swipe passes half way |
| `extro_cutscene`, `results_screen` | The closing cutscene; the results screen |
| `elite_rogues` | The Elite Rogues (high score) table has faded in |
| `wipe_moving` | The menu wipe is in motion |
| `screen_shown` | `--screen` has reached and is holding its screen |

The build collects the names from the source (`tools/port/gen_milestones.py`). A mission also prints
`rs64: mission level <n> craft <n>`, `mission result <n>` and `mission stats ...` lines.

## Environment variables

Found by searching the port for `getenv`. Variables marked "debug" are read only by the command-line `rs64`
(`port/src/debug/`), never by the app.

| Variable | Meaning |
|---|---|
| `RS64_HD_PACK=<zip\|dir>` | The HD pack to mount when HD textures are on and no `--hd-pack` is given |
| `RS64_FRAME_STATS=1` | Start with the frame-time display on |
| `RS64_GFX_STATS=1` | Print command counts for each graphics task and, at exit, every opcode with `handled yes\|no` |
| `RS64_AUDIO_STATS=1` | Print audio counts at exit |
| `RS64_OS_TRACE=1` | Print every thread switch |
| `RS64_PERF=1` | Print frame stage times and counters (compare logs with `tools/port/perf_report.py`) |
| `RS64_ASSET_TRACE` (any value) | Print a line for each converted asset |
| `RS64_IMAGE_TRIES` | Internal: counts re-executions while `rs64` looks for a good load address. Do not set it |
| `RS64_AUDIO_CAPTURE=<dir>` | Debug: record each audio task into the folder, for the replay check |
| `RS64_AUDIO_SLOW=<ms>` | Debug: hold every audio task back by this long before it runs, to show faults in how the game waits for one |
| `RS64_CLOCK_SPEED=<1-16>` | Desktop only: run video, audio and game time this many times faster than the real clock (see [`testing.md`](testing.md)) |
| `RS64_DRAW_EVERY=<1-1000>` | Desktop only: draw one frame in this many until the run is about to end (see [`testing.md`](testing.md)) |
| `RS64_DRAW_SURVEY=1\|paint` | Debug: print what kinds of draws make up each picture; `paint` also colours them |
| `RS64_EXTRA_TRIANGLES=<1-20000>` | Debug: draw a made-up mesh of this many triangles over each mission frame, through the normal drawing path, to time it with `RS64_PERF=1`. A bad count exits 1 |
| `RS64_SKY_LOOK=<file>` | Debug: at SKY REAL, give every level the sky in this settings file ([`sky_tuner.md`](sky_tuner.md)) |
| `RS64_SKY_SHOTS=<dir>` | Debug: write pictures of the sky for the sky tuner and stop. `RS64_SKY_FROM`, `RS64_SKY_EVERY`, `RS64_SKY_COUNT`, `RS64_SKY_NAME`, `RS64_SKY_BODY` and `RS64_SKY_PARTS` say which |
| `RS64_MODEL_VIEW=<open file number>:<object, @building or player>` | Debug: hold the mission still and answer the model viewer's requests for pictures ([`model_viewer.md`](model_viewer.md)) |
| `RS64_SLOW_GROUND=<ms>` | Debug: with `RS64_MODEL_VIEW`, make each ground texture take this much longer to load |
| `RS64_STATIC_MODELS=1` | Debug: draw the game's opaque meshes as models kept in GPU buffers, built from the game's own data at run time. The picture should be the same. Prints how many at exit. With `RS64_EXTRA_TRIANGLES` the made-up mesh is one stored model |
| `RS64_DRAW_LIMITS=1` | Debug: at exit, print the peak use of the buffers a longer draw distance fills |
| `RS64_LAND_LOOK=<file>` | Debug: draw the ground of every level with the settings in this file from the terrain tuner ([`terrain_tuner.md`](terrain_tuner.md)). A bad file exits 1 |
| `RS64_MISSION_STATE=<file>` | Debug: write the pad, random seed, object count and state hashes of every mission frame. Use with `--fixed-step` and compare two runs with `cmp` |
| `RS64_MISSION_SLOW=<ms>` | Debug, with `RS64_MISSION_STATE`: add a varying delay to mission frames, to show that speed does not change the state |
| `RS64_MISSION_EVENT=<event>[;<event>...]` | Debug: up to eight things to do, each at a mission frame: `<frame>:count:<index>:<value>` and `<frame>:flag:<index>:<0 or 1>` set a mission counter or flag, `<frame>:camera:<name>` starts a cutscene camera, `<frame>:damage:<item>:<amount>` hurts a `level.dat` item and prints its health, `<frame>:hit:<item>:<part or shield>:<amount>` shoots one part of it or its shield, and `<frame>:near:<item>:<x>:<y>:<z>` puts the player that far from it (up is negative), facing it |
| `RS64_PACING_LOG=1` | Debug: log how evenly pictures reach the screen |
| `RS64_WIPE_DIRECTION=left_to_right\|right_to_left` | Debug: force the menu wipe's direction |

The CMake test scripts also read `RS64_ROM` (a ROM path to use instead of `rogue_squadron.z64` at the root).

A crash prints the signal, address, pc and a backtrace. Resolve frames with
`addr2line -f -i -e build/native/rs64`.

## Windows, screenshots and render size

- With a display (`DISPLAY` or `WAYLAND_DISPLAY`; always on Windows) `rs64` opens an SDL window and draws each frame with OpenGL ES 3.
  Without one it prints `rs64: no display, running headless` and carries on.
- In a window the picture is drawn at the window's own size. Off screen it is 320x240 unless `--render-size` says
  otherwise.
- `--screenshot` and `--screenshot-bottom` write when the run exits, so pair them with `--exit-at`.
- To compare two looks, use the same `--exit-at mission_frame#<n>` with `--fixed-step`: both pictures are then of the
  same game frame.
- The bottom window shares the top window's GL context. If it cannot be opened the run continues with one screen.
- Closing the bottom window closes only that window: play goes on with the N64's HUD until the next start. Closing the
  main window quits.

## Controls

**Gamepad defaults.** Left stick flies. A is A, B is B, LT is Z, RT is R, X is L, the right stick is the four
C buttons, Start is Start, the D-pad is the N64 D-pad. RB turns the bottom screen to its next page and LB to the one
before. Select opens the settings drawer. Y swaps between the N64 look and the remaster look.

**Keyboard.**

| Key | N64 |
|---|---|
| Arrow keys | Stick |
| X | A |
| C | B |
| A | Z |
| S | R |
| I, J, K, L | C up, left, down, right |
| Enter | Start |
| F3 | Settings drawer |
| Tab | Turn the bottom screen to its next page |

**Settings drawer.** Select or F3 opens it and pauses the game, and so does ENHANCEMENTS in the game's Options and pause
menus. In the drawer:

| Pad | Keyboard | Does |
|---|---|---|
| Up, down | Arrow keys | Move |
| Left, right, A | Arrow keys, X | Change the value, or the profile on the top row |
| LB, RB | A, S | Change page |
| X | Enter | Profile menu: copy, rename, delete |
| B | C | Back, then close |
| Select | F3 | Close |

Rebinding, the dead zone, the response curve and invert Y are on the Controls page; the steps are in
[`thor_app.md`](thor_app.md) ("Controls").
The settings and their `settings.ini` keys are listed in [`architecture.md`](architecture.md#saves-and-settings).

## Saves and settings files

With `--save-dir <dir>`:

- `<dir>/eeprom.bin` is the game's save (512 bytes), written safely on each save.
- `<dir>/settings.ini` holds the settings, the profiles and the controls, written when the drawer closes after a change.
- `<dir>/texture_packs/` is where an HD pack is looked for.

Without `--save-dir` the save and settings live in memory for the run.

## HD texture packs

A pack replaces the game's textures only when the HD TEXTURES setting is on (or `--hd-pack` is given, which turns it on
for the run). With it off, only the pack's wide menu backdrops show, with WIDESCREEN on and MENU ART at WIDE. A pack is
looked for in this order: `--hd-pack`, then `RS64_HD_PACK`, then the first `*.zip` by name in
`<save-dir>/texture_packs`. A change to the setting takes effect at the next start. `rs64` prints
`hd_pack: mounted <n> entries from <path>` or, with HD TEXTURES on, `hd_pack: none found`. The pack format and how to build one are in
[`hd_pack.md`](hd_pack.md).

## Useful runs

```sh
# Boot to the title, no window, and stop
build/native/rs64 --rom rogue_squadron.z64 --headless --exit-at title_screen --timeout 120

# A screenshot of the title
build/native/rs64 --rom rogue_squadron.z64 --exit-at title_screen --screenshot title.png

# Straight into level 0 in craft 5, repeatable, stop at mission frame 300
build/native/rs64 --rom rogue_squadron.z64 --mission 0 --craft 5 --fixed-step --exit-at mission_frame#5

# The bottom screen of level 0 at mission frame 300
build/native/rs64 --rom rogue_squadron.z64 --mission 0 --fixed-step --exit-at mission_frame#5 \
    --headless --screenshot-bottom bottom.png
```

## On the Thor over adb

The Android build's `rs64` and test programs run on the device from `/data/local/tmp` through `adb` (on Windows:
`%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe`). Wireless `adb` needs the device's current port each session:
`adb connect <ip>:<port>`.

1. Push `build/android/rs64` and the ROM to `/data/local/tmp/rs64`.
2. On the device, in that folder:

   ```sh
   ./rs64 --rom rogue_squadron.z64 --save-dir save --exit-at title_screen --render-size 320x240 \
       --screenshot title.png --timeout 120
   ```

3. Pull `title.png` to `build/golden/thor_title_screen.png` and compare it with the desktop's reference:

   ```sh
   python3 tools/port/compare_png.py build/golden/title_screen.png build/golden/thor_title_screen.png --max-bad 0.02
   ```

   The limit is 2% because the Thor's driver rounds texel ties in the stretched photo the other way from Mesa.

The command-line `rs64` has no window on Android; playing the game there is the app's job. Installing and running
the app, its logs and the owner's device checks are in [`thor_app.md`](thor_app.md).
