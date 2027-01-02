# Thor app

Milestone 5 of the port. Its design is summed up in [`architecture.md`](architecture.md). This file holds what the
device showed.

## The first on-device check

A throwaway app in `port/android/check/` (package `rs64.check`) answers two questions before anything else is built:
does the game's fixed arena (32 MiB at `0x10000000`, 1 MiB at `0x0F000000`) map inside a real app process, and what
does closing the Thor's lid do to an app on the top screen.

`SDL_main` (`jni/check.c`) maps both blocks with `MAP_FIXED_NOREPLACE` and logs `CHECK: arena ok` or
`CHECK: arena fail <errno> block <address>`, then `CHECK: lib at <address> aliases arena yes|no` (the desktop's rule:
the library's address range, cut to 32 bits, overlaps the arena), then every SDL event as `CHECK: event <name>`
until it quits. `CheckActivity` (a subclass of SDL's `SDLActivity`) logs `CHECK: onCreate|onStart|onResume|onPause|
onStop|onDestroy`, `CHECK: surfaceCreated|surfaceDestroyed`, and every display's state as
`CHECK: display <id> state <ON|OFF|DOZE|...>` at start and on each change.

### Build

SDL 2.30.12's source comes from `tools/port/fetch_sdl2.sh` (in WSL; pinned sha256, unpacks into `build/sdl2/`).
Then, from PowerShell:

```
port/android/check/build.ps1
```

It runs `port/android/check/build_native.sh` in WSL (SDL2 with its own CMake into `build/android-sdl2/`, and
`libmain.so`), compiles SDL's Java sources with `CheckActivity`, and packs and signs `build/android-check/check.apk`.
It prints `built ...check.apk`.

### Run (owner)

With the Thor awake, unlocked and connected over `adb`:

```
port/android/check/build.ps1 -Install
```

It installs the APK, clears the log and starts the app. Then:

1. Wait 5 s on the running app.
2. Close the lid; wait 10 s.
3. Open the lid; wait 5 s.
4. Close the app (back, or swipe it away from recents).
5. `adb logcat -d -s CHECK > check.txt`

### Results

Run by the owner on 2026-12-19 over wireless `adb` (the Thor was listed twice, so `ANDROID_SERIAL` picked it).

| Step | `CHECK:` lines |
|---|---|
| start | `onCreate`, displays 0 and 4 `ON`, `onStart`, `onResume`, `surfaceCreated`, `arena ok`, `lib at 0x6d0c409000 aliases arena no`, `SDL_JOYDEVICEADDED`, `SDL_CONTROLLERDEVICEADDED`, window `enter`, `focus_gained`, `resized` |
| lid closed 10 s | `onPause` 0.45 s after the close, `surfaceDestroyed`, window `minimized`, `SDL_APP_WILLENTERBACKGROUND`, `SDL_APP_DIDENTERBACKGROUND`, `onStop`, then displays 4 and 0 `OFF` |
| lid open | displays 0 and 4 back `ON`; the activity stays stopped until the owner had typed the device password on the lock screen, about 7 s later: `onStart`, `onResume`, `surfaceCreated`, `SDL_APP_WILLENTERFOREGROUND`, `SDL_APP_DIDENTERFOREGROUND`, window `restored`, `focus_gained` |
| close app | window `focus_lost`, `onPause`, `surfaceDestroyed`; the log was saved before `onStop` or `onDestroy` arrived |

What it settles:

- The arena maps at its fixed addresses inside an app process, and the library does not alias it: the design stands.
- Closing the lid sends `SDL_APP_WILLENTERBACKGROUND` (with `onPause`, `onStop` and the surface destroyed) before the
  displays report `OFF`, so the pause trigger is SDL's background event; the display listener is not needed.
- Opening the lid does not resume the app on its own: the lock screen comes first, and `SDL_APP_DIDENTERFOREGROUND`
  arrives after unlocking. The surface is destroyed and recreated across the pause.
- The built-in controls arrive as one joystick that SDL also opens as a game controller.

## The game as `librs64.so` (Task 3)

`cmake --build build/android` now also builds `build/android/librs64.so` (the game and the port, exporting only
`SDL_main`) and `build/android/sdl2/libSDL2.so` from `build/sdl2/SDL2-2.30.12`. Nothing runs on the Thor yet: the
library needs Task 5's `GameActivity` and APK. Three device checks wait for it:

- the game starts from the library inside the app (Task 5's first install);
- when the library's image lands on the arena, the app relaunches itself once, and a second time in a row shows
  "Couldn't set up the game's memory; open the app again" (about 1 load in 100; Task 8, guess 96);
- a ROM copy that the game rejects is deleted and the picker comes back on the next launch (Task 5).

## Picture, sound, controls and rumble (Task 4)

`librs64.so` now opens SDL's full-screen window, SDL audio and the game controller; the command-line `rs64` is built
without SDL, as before. The picture is the 4:3 image at full height, centred, with black bars at the sides. Port 0
is the built-in controls even with a Bluetooth pad connected (the first pad when there are no built-in controls).
`osMotorInit` reports a Rumble Pak in port 0 in the app; the motor goes to the controller's own rumble through SDL,
or to `GameActivity.vibrate` when SDL has none. Nothing has run on the Thor yet: it needs Task 5's APK, and the log
lines below land in `last_run.log` once Task 7 points stderr there.

### Owner check (with Task 8, once the APK runs)

With the app installed (Task 5's `port/android/app/build.ps1 -Install`) and a ROM picked:

1. On the title: the picture fills the screen's height, centred, with even black bars left and right and nothing
   stretched; the title music plays.
2. On the title and in the menus: the d-pad and the left stick move the cursor, A picks, B goes back, Start starts.
   B does not close the app.
3. In level 0 (fly it by hand, the milestone 3 owner check): the left stick flies with up as up (not inverted); A, B,
   the left trigger (Z), the right trigger (R), X (L) and the right stick (the four C buttons) do what those N64
   buttons do. RB and LB turn the bottom screen's page, Select opens the settings panel and Y swaps the look.
4. Take a hit in level 0: the Thor vibrates while the game rumbles, and stops when it stops.
5. Close the lid while it is vibrating, then open and unlock (needs Task 6): it does not vibrate while closed.
6. Connect a Bluetooth pad, start the app, and play a moment with the built-in controls: they still control the
   game and the Bluetooth pad does nothing.
7. Pull the log (the APK is debuggable):

   ```
   adb shell run-as rs64.app cat files/logs/last_run.log > last_run.log
   ```

   and send the `rs64: built-in pad ...` and `rs64: port 0 is ... mapping ...` lines. If a control was wrong in step
   2 or 3, say which; the mapping line decides whether `port/android/app/gamecontrollerdb.txt` is needed (guess 97).

## The app (Task 5)

`port/android/app/` is the real app: package `rs64.app`, "Rogue Squadron 64" in the app drawer, the owner's helmet icon.
`GameActivity` (a subclass of SDL's `SDLActivity`) asks for the ROM once, keeps its own copy in app storage
(`files/rogue_squadron.z64`, checked by sha1), and then starts the game from `librs64.so` with
`--rom files/rogue_squadron.z64 --save-dir files/save`. The APK holds no ROM bytes, assets, screenshots or sound
(CTest `apk_contents` checks).

### Build

From PowerShell, in the worktree folder:

```
powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1
```

It builds `build/android` in WSL (configuring it the first time), strips `librs64.so` and `libSDL2.so` into
`build/rs64_app/lib/arm64-v8a/`, compiles SDL's Java with ours, packs, aligns and signs, and prints
`built ...\build\rs64_app\rs64.apk` (about 2.6 MB). `-SkipNative` reuses the last libraries. The signing key is
`build/rs64_app/debug.keystore`, made on the first build: keep it. With a new key Android refuses to update the
installed app until it is uninstalled, and uninstalling deletes the save and the ROM copy. If
`build/local_icon/icon.png` exists (git-ignored), the build uses it as the launcher icon instead of the helmet icon
and says so; an APK built with it is for the owner's Thor only and must not be shared.

### Install and first run (owner)

The ROM has to be on the Thor first, anywhere the system file picker can reach (it can be deleted after the app has
copied it). In PowerShell:

```
cd C:\Users\jeffk\projects\rogue_squadron64_port
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
& $adb connect <thor-ip>:<port>        # wireless only: the port from the Thor's Wireless debugging screen
& $adb devices                         # the Thor may be listed twice over wireless adb
$env:ANDROID_SERIAL = "<one of the Thor's lines from adb devices>"
& $adb push rogue_squadron.z64 /sdcard/Download/rogue_squadron.z64
powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install
```

`-Install` builds (with `build/local_icon/icon.png` as the icon when it is there: the build prints
`using the local icon`), runs `adb install -r` (it prints `Success`) and starts the app on the Thor. `ANDROID_SERIAL` is
what picks the device when two are listed; without it `adb` stops with "more than one device". If PowerShell refuses
to run scripts, the `powershell -ExecutionPolicy Bypass -File ...` form above already gets round it.

Then, on the Thor:

1. The file picker opens. To check the wrong-file message, pick any other file first: the app says it isn't the
   Rogue Squadron (USA 1.0) ROM, names the SHA-1 it wants and the one it got, and offers **Pick again**.
2. Pick `rogue_squadron.z64` (in Downloads). "Copying the ROM" shows for a moment, then the game starts: the title
   screen with music.
3. Play: the controls checks in [Task 4's owner check](#owner-check-with-task-8-once-the-apk-runs) and the hand
   flight of level 0 (milestone 3).
4. Do not close the lid or press Home while the game runs: pausing and resuming come with Task 6. If it happens,
   swipe the app away in the recent-apps list and open it again.
5. Close the app with Back, then open "Rogue Squadron 64" from the app drawer: no picker this time, the game starts
   fresh, and anything the game saved is still there.

If something goes wrong, save Android's log before anything else and send it:

```
& $adb logcat -d > logcat.txt
& $adb logcat -d -b crash > crash.txt
```

`logcat.txt` has SDL's lines and the app's (`rs64` tag); the game's own messages are in `files/logs/last_run.log`
([Task 7](#run-log-and-frame-time-display-task-7)).

Of Task 4's owner check, steps 1 to 4 and 6 can be done in this first session. Step 5 (lid closed while vibrating)
waits for Task 6 and step 7 (the log lines) for Task 7.

## Run log and frame-time display (Task 7)

The app now keeps the game's standard error in app storage: `files/logs/last_run.log` is the latest run (the one
running, or the last one closed), and `files/logs/previous_run.log` the run before it. Each start renames the old
`last_run.log` to `previous_run.log`, so there are never more than two. After a crash, open the app once more and the
crashed run is `previous_run.log`. The log holds every `rs64:` message, the Task 4 pad lines
(`rs64: built-in pad ...`, `rs64: port 0 is ... mapping ...`), `unimplemented:` lines and crash reports. It does not
hold the `milestone:` lines (standard output).

The FRAME TIMES row of the settings panel (Select) shows or hides the frame-time display in the black bar right of
the picture: game frames per second (`FPS`), average and worst frame time in milliseconds (`AVG`, `MAX`) and the
renderer's time per frame (`DRAW`), refreshed once a second. While it is on, the same numbers go to the log once a second as
`frames: <fps> fps avg <a> ms worst <w> ms render <r> ms`.

The PERFORMANCE LOG row records a file instead: turn it ON, fly for a minute or more, then turn it OFF. The file is
`files/logs/performance.log`; the two recordings before it are `performance_2.log` and `performance_3.log`. The Thor must
be off its charger for the power numbers. To read it, with a debuggable build installed:

```
adb exec-out run-as rs64.app cat files/logs/performance.log > performance.log
python3 tools/port/performance_table.py performance.log
```

What a file holds is in [`architecture.md`](architecture.md#the-settings-drawer-and-frame-time-display).

On the desktop, F3 does what Select does, `RS64_FRAME_STATS=1` starts with the display on, and `--log-dir <dir>`
keeps the log there instead of on the terminal.

When the check below was written, Select switched the display itself; it now opens the settings panel, so read
"press Select" in it as "turn FRAME TIMES on in the panel".

### Owner check (with Task 8)

1. Install the new build: `powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install` (as in
   [Install and first run](#install-and-first-run-owner)).
2. On the title, press Select: four yellow lines appear in the right-hand black bar, clear of the picture, and the
   numbers change each second. Press Select again: they go. Tap Select quickly ten times: the display ends where it
   started (guess 112).
3. Turn the display on and fly level 0 for a minute. Take a photo or screenshot of the screen with the display on
   (guess 114), and note the numbers on the title and in flight.
4. Close the app with Back, then pull the log:

   ```
   & $adb shell run-as rs64.app ls -l files/logs
   & $adb shell run-as rs64.app cat files/logs/last_run.log > last_run.log
   ```

   `ls` lists `last_run.log` (and `previous_run.log` after a second launch). Send `last_run.log`: it should hold the
   `rs64: built-in pad ...` and `rs64: port 0 is ... mapping ...` lines and a `frames:` line for each second the
   display was on (guess 113).
5. Open the app again, close it, and run `cat files/logs/previous_run.log` the same way: it prints step 4's run.
6. If the game ever crashes, open the app once, close it, and send `previous_run.log`. Its `crash:` lines give the
   signal, the `pc` and `image base`; a frame resolves in WSL with
   `~/android/android-ndk-r30/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-addr2line -f -i -e build/android/librs64.so <pc - base>`,
   using the `librs64.so` from the same build as the APK.

## SDL2 source check

`SDL2-2.30.12.tar.gz` (sha256 `ac356ea55e8b9dd0b2d1fa27da40ef7e238267ccf9324704850d5d47375b48ea`) carries a good signature from SDL maintainer Sam Lantinga's key `1528 635D 8053 A57F 77D1 E086 30A5 9377 A776 3BE6` (checked 2026-12-17 with `gpg --verify`, key fetched from keyserver.ubuntu.com into a throwaway keyring).

## Cutscene speech (2026-12-19)

The owner's first session with the app (level 0 and the intro, `build/captures/thor_2026-12-19/`): no speech in the
cutscenes, and level 0's opening cutscene "didn't load" (it showed a hill of sand). The level 0 recording starts in the
mission, so the opening cutscene is not in it; the extro runs from 46.5 s to 54.5 s and the results screen from 55 s.
The intro recording shows the attract intro (Hoth, the trench), the title, the save screen and the bridge.

- Speech had never played natively, on the desktop either; the fix is in `boot_fixes.md` ("Thor cutscene fix:
  speech"). On the Thor the command-line `rs64` (demo 0 to `mission_start`, `RS64_AUDIO_STATS=1`) decoded 244 speech
  frames in the level cutscene with no crash. The intro has no speech: a boot to the title decodes none on the desktop.
- The level 0 opening cutscene renders the same on the Thor as on the desktop (demo 0's level cutscene, 6 s in); its
  file holds only three X-wings. Whether the N64 shows more is guess 108.
- The app passes absolute paths (`getFilesDir()`), so the process's working directory does not matter; the ROM is read
  whole into memory, so speech reads no file.
- `logcat.txt` from that session has no lines from the game's processes (its main buffer starts after the runs).
- The command-line `rs64` on the Thor warns that two heap mappings, cut to 32 bits, land in the game arena; a truncated
  host pointer there would corrupt game memory instead of faulting.

### Owner check (with sound)

With the rebuilt APK installed (`powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install`) and
the volume up:

1. Start a new game or load the save, pick level 0 (Ambush at Mos Eisley) on the bridge and launch it.
2. In the opening cutscene: a voice speaks over the music while the X-wings fly over the dunes, at a natural pitch with no crackle.
3. Fly the level to the end (or let it finish): in the extro the voice speaks again.
4. Say whether the opening cutscene shows what you remember from the N64 (you mentioned TIE bombers); a phone video
   of the N64 version, or the time in a video online, settles guess 108.

Result (owner, 2026-12-19, build 678bab4): voices play in the cutscenes, and the owner felt no stutter.

## Full resolution

The game draws at the size of the picture on screen, not the N64's 320x240: 1440x1080 on the Thor (the 4:3 area of
2400x1080), the window's 4:3 area on the desktop (it follows resizes). 2D art stays sharp, with each N64 pixel the
same width on screen. `--render-size <w>x<h>` fixes the size anywhere, on the Thor's command line too:
`--render-size 320x240` gives the N64-size picture (the Thor screenshot check uses it), and an offscreen desktop run
with `--render-size 1440x1080` shows the Thor's picture without a window. Without `--window`, `--screenshot` stays
320x240, so the goldens compare as before. The app passes no size, so it always draws at full resolution.

### Owner check (full resolution)

1. Build and install as above (`powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install`).
2. Start level 0 (Ambush at Mos Eisley) and fly it for a minute or two.
3. Record the screen (or film it) and compare it with `build/golden/level 0 run upscaled.mkv`: terrain, craft, the
   sky edge, the HUD text and radar, and any flicker on markings painted on surfaces.
4. Open the pause menu and the results screen: the text should be sharp and even, with no lines between letters.

Result (owner, 2026-12-19, build 678bab4, `build/captures/thor_2026-12-19c/`): level 0, the craft select and the hangar
are sharp; the X-wing engine glows are round discs from behind. The game held 30 fps with 2-4 ms of drawing a frame.
Three seconds of the 198 logged ran at 24 fps with one frame of about 240 ms each; drawing was not slow then, and the
owner felt no stutter, so the cause (loading or sound) is open. Fog sits at the N64 distance, as expected before the
draw-distance enhancement.

## Lid close, Home and resume (Task 6)

When the app goes to the background (lid closed, Home, another app on top), SDL sends `SDL_APP_WILLENTERBACKGROUND`
(about 0.45 s after the lid closes, Task 1). The app then, in order: lets go of the window surface before Android
destroys it (the present thread finishes the frame it is drawing, at most 250 ms), stops the sound and the motor at
once, and pauses the game (threads, graphics, sound and the game clock, Task 2). Nothing is drawn while the app is in
the background. When the lid opens, the lock screen comes first; only after the unlock does SDL send
`SDL_APP_DIDENTERFOREGROUND`, and the app makes its GL context current on the new surface (rebuilding the context,
the shaders, the picture's target and every texture if Android lost it), then resumes the game where it stopped, or once the settings panel is closed if that was open. Up
to 0.2 s of sound sent by the game as it paused plays after the resume.

Lines to look for in `files/logs/last_run.log` after a lid close: none on a good run.
`rs64: the present thread did not let go of the window surface within 250 ms` means the handshake gave up (guesses 95 and 129),
`rs64: the GL context was lost (...), rebuilding it` means the context was rebuilt (guess 128), and
`rs64: could not rebuild the GL context: ...` means it failed (the picture stays black).

### Owner check (with Task 8)

1. Build and install: `powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install`.
2. Start level 0 and fly. With music and engine sound playing, close the lid. Count 10 s (or longer). Open the lid
   and unlock. The game resumes at the same moment it left, with the picture (full resolution, not blurred), the
   sound and the controls; no jump forward, no burst of sound beyond a short tail (guess 94), no crash.
3. Press Home in flight, wait a few seconds, and come back to the app from the recent-apps list. Same result as
   step 2.
4. Find a moment that rumbles (take hits in level 0 so the motor runs), and close the lid while it is vibrating. The
   vibration stops within about half a second and stays off while the lid is closed (guess 127). After the unlock,
   rumble works again on the next hit.
5. With the frame-time display on (Select), repeat step 2 once: the display comes back with the picture (guess 128).
6. Close the app with Back and send `files/logs/last_run.log` (see the Task 7 check): it should hold none of the
   lines listed above.

Result (owner, 2026-12-20, build 10eaa6d): the owner ran every step. `last_run.log` holds none of the lines above and
no `rs64:` audio line; `adb logcat -s SDL` shows three background trips (lid or Home, 9 to 13 s each), each a clean
`surfaceDestroyed` then `surfaceCreated`, and no EGL error. The frame log stays at 30 fps after each resume (render
0.8 to 4.6 ms). The game ended with a force stop from the recent-apps list (the launcher killed the paused process
with signal 9), not a crash. As guess 115 expects, the first frame-time line after a resume counts the time in the
background (`1 fps avg 1461.9 ms worst 10032.9 ms`). Captures:
`build/captures/thor_2026-12-20/`.

## Task 8 checks still to run

Tabled by the owner on 2026-12-20. The list is in [`../ISSUES.md`](../ISSUES.md), "Port: checks still to run".

## Milestone 6: both screens (2026-12-20)

Design: [`architecture.md`](architecture.md), "The bottom screen". The Thor's top screen draws the game
without the radar, objectives, shields, lives and secondary weapon; the bottom screen draws them. On the Thor the app
shows the bottom screen on the second display through a `Presentation`; nothing needs switching on. The bottom shows
the game's logo outside flight: in the boot screens, menus, films and results, on the secret level and in cutscenes inside a mission.
A demo counts as flight and shows the HUD. The logo is read from the ROM, or from the HD pack when one is loaded.

When a level ends (complete, failed or quit from the pause menu), the bottom fades evenly to the logo while the black
swipe crosses the top screen: same start, same half second. It also takes half a second to change between the logo
and the HUD when a mission starts and when a cutscene inside it starts or ends; a pause does not stop that change.

On the desktop the bottom screen opens as a second window. `--one-screen` keeps everything on the top screen as
before (no second window, the HUD stays on top). `--screenshot-bottom <file>` writes the bottom picture off screen
when the run exits, like `--screenshot` does for the top. CTest `golden_bottom` checks it against a reference and
skips (exit 77) until the owner accepts one.

When the app goes away (lid close, Home), the bottom screen is hidden, and the game opens its own pause menu through
the Start path during play. Menus, cutscenes and demos are left alone, and an open pause menu stays open. If the settings
panel was open when the app went away, no pause menu is asked for: closing the panel goes straight back to flight.
Coming back shows both screens, also after a minimise.

### Owner check

Result (owner, 2026-12-20): "it all works". The bottom screen shows the radar, objectives, shields, lives and weapon,
and those items are gone from the top. Lid close and Home return both screens. The check found four faults, fixed
the same day: the bottom stayed lit over the lock screen, the lid did not pause, the bottom did not return after a
minimise, and the bottom surface was 1240x1025 instead of 1240x1080.

Re-check after the fixes (owner, 2026-12-20): "worked great". `last_run.log` (`build/captures/thor_2026-12-20_m6/`,
ignored) shows:

- The bottom surface is 1240x1080.
- Missions hold 30 fps, with 1.4 to 3.5 ms of drawing a frame.
- The `bottom:` line averages 0.0 ms (worst 0.5 ms). The average counts idle frames, so it reads low (deferred minor).
- Two resume seconds show worst frames of about 215 ms: the expected pause after a resume (guess 115).
- No EGL errors.

### Still to check later

- The desktop second window's picture has only been seen in screenshots, never on screen (guess 134).
## Settings drawer and profiles

Select opens the settings drawer on the left side of the screen. ENHANCEMENTS in the game's Options menu and in its pause
menu opens it too. The pages are Picture, Performance, Look, Controls and Second screen (RB and LB).

**Names.** Sections below that were written before the drawer say "panel" for it, GRAPHICS for its Picture and
Performance pages, and PRESET for the row that profiles replaced. TEXTURE FILTER at SHARP is now Distant textures at
Smooth.

The top row is the profile. Left and right switch it at once. N64 and Remaster are built in; changing a setting on them
makes a copy, `Profile 1`, and leaves them as they are. X opens the profile menu: copy, rename, delete. Rename
brings up the on-screen keyboard: type a name and press Enter, or close the keyboard and pick letters with the pad. There is
room for six profiles of your own. Settings from an older build become `Profile 1`.

After each change the game moves on by about a tenth of a second without sound, so the picture beside the drawer shows
the change.

### Owner check (settings drawer)

1. After updating, open the drawer: the profile should be `Profile 1`, with your settings as they were.
2. Read the small text at normal playing distance, above all on the Controls page.
3. In flight, open the drawer and switch between N64 and Remaster a few times. The picture should follow, with no sound
   and no jump in the flight worth minding.
4. On Remaster, change Glow. The drawer should say that Remaster stays as it is.
5. Press X, rename your profile with the on-screen keyboard, then again with the pad, and delete a copy.
6. Open the drawer from Options and from the pause menu (ENHANCEMENTS), and close it with B.
7. Close the app and start it again: the profile should be the one you left.

## Anti-aliasing

The settings panel's ANTI-ALIASING row (OFF, 2X, 4X; `anti_aliasing=off|2x|4x` in `settings.ini`) draws the game
frame multisampled and resolves it before it is shown (decisions.md, "Anti-aliasing"). OFF draws exactly as before.
At 2X and 4X the edges inside cut-out textures (lattice towers, grates, foliage) are smoothed as well.

### Measured (2026-12-20, command line, not the app)

Demo 0 (level 0) at 1440x1080, offscreen, `RS64_FRAME_STATS=1`, the first 10 mission seconds, run from
`/data/local/tmp/rs64_aa` with the screen locked and another agent's `rs64` runs on the Thor at the same time:

| AA | fps | avg ms | render ms |
|---|---|---|---|
| off | 15-21 | 48-68 | 3.0-14.7 |
| 2x | 15-21 | 48-66 | 3.5-18.2 |
| 4x | 15-21 | 48-66 | 3.5-6.2 |

2x and 4x cost nothing measurable here: frame times and render times match AA off. These runs do not settle the 33 ms
target, since AA off itself ran at about 50 ms under those conditions (the window app at full speed runs at 30 fps).
The 4x screenshot shows demo 0 drawn correctly with smooth edges.

### Owner check (anti-aliasing)

1. In the app, open the panel (Select), turn FRAME TIMES on and ANTI-ALIASING to 4X, close it and fly level 0.
2. Edges of the craft and the hills should be smooth, and the readout's AVG should stay under 33 ms.
3. Set 2X and OFF in turn; OFF should look exactly as before.
4. Fly level 18 (Hoth) at 4X, close to the lattice towers: their struts should have soft, even edges with no dotted
   pattern. Then the same on level 10.

## Supersampling

The GRAPHICS row SUPERSAMPLING (OFF or ON; `supersampling=off|on` in `settings.ini`) draws the game picture at twice the
width and height and averages it down. It shows detail thinner than a pixel, such as the struts of Hoth's towers, which
ANTI-ALIASING cannot. The two work together. OFF, the default, draws exactly as before. The bottom screen does not
change.

It draws four times the pixels. At 1920x1080 it takes about 66 MB more memory, or about 330 MB with ANTI-ALIASING at
4X, and 25 MB more while colour grading is on. It has not been timed on the Thor.

### Owner check (supersampling)

1. In the app, turn FRAME TIMES on, set ANTI-ALIASING to OFF and SUPERSAMPLING to ON, and fly level 18 (Hoth) past the
   lattice towers. The struts should be whole, and AVG should stay under 33 ms.
2. Do the same with ANTI-ALIASING at 2X and at 4X, then on levels 0 and 10.
3. Look at the title, the menus, the flight HUD and the pause menu: text should not look blurred.
4. Set SUPERSAMPLING to OFF; the picture should look exactly as before.

## Controls

Controls is the fourth page of the settings drawer (Select). RB moves one page right and LB one page left. The controls are the same in every profile.

1. Press Select to open the drawer, then RB until Controls is underlined.
2. Up and down move through the rows: the ten N64 buttons (A, B, Z, L, R, START, C-UP, C-DOWN, C-LEFT, C-RIGHT), then BOTTOM PAGE (turns the bottom screen to its next page), PAGE BACK (to the one before), LOOK TOGGLE (swaps between the N64 look and the remaster look), STICK DEAD ZONE, STICK RESPONSE, INVERT Y and RESET CONTROLS. Each button row shows the Thor input it uses, and the game's action name once a mission has started (for example FIRE).
3. To rebind a button, move to its row and press A. The row shows `Press...`. Press the Thor button, trigger or stick direction you want. Select cancels, and so does waiting 5 s.
4. If that input already drives another row, the two swap, so every row always has an input.
5. Left and right change STICK DEAD ZONE (5%, 10%, 15%, 24%, 35%), STICK RESPONSE (LINEAR or SMOOTH) and INVERT Y (OFF or ON). A also steps these rows.
6. RESET CONTROLS (A) puts back the defaults: A to A, B to B, X to L, LT to Z, RT to R, START to START, the right stick to the C buttons, RB to BOTTOM PAGE, LB to PAGE BACK, Y to LOOK TOGGLE, 24%, LINEAR, OFF.
7. Close the panel with Select or B. The changes are saved then, in the same settings file as the graphics options.

Select and the desktop's F3 and Tab (Tab turns to the next bottom page) cannot be bound. The D-pad keeps working as the N64 D-pad unless you bind a D-pad direction to a button. INVERT Y applies to the Thor's left stick only, not the keyboard.

## Menu art

The GRAPHICS page's MENU ART row (WIDE or ORIGINAL; `menu_art=wide|original` in `settings.ini`), chooses what an HD pack's wide backdrops show beside the N64 picture on the title, menus, results, credits, Concert Hall and crawls: the pack's wide art (WIDE, the default) or black sides (ORIGINAL). It needs no restart; the new picture shows within a frame or two of the panel closing. It matters only with WIDESCREEN on and a pack with wide backdrops (`hd_pack.md`). It works with HD TEXTURES on or off.

### Owner check (menu art)

Seen by the owner on the Thor on 2026-12-22 (build aa5a8022): the row, WIDE and ORIGINAL (decisions.md, "Owner check on the Thor").

1. With WIDESCREEN at FILL and HD TEXTURES on, open the panel (Select) on the main menu and set MENU ART to ORIGINAL.
2. Close the panel with B: the sides should be black and the middle unchanged.
3. Change menu pages a few times: no lines should show in the wipe.
4. Set WIDE again: the sides should come back.
5. Turn HD TEXTURES off, close the app and start it again: the wide art should still show, and ORIGINAL should bring the game's own picture.

## Texture filter

The GRAPHICS page's TEXTURE FILTER row (N64 or SHARP; `texture_filter=n64|sharp` in `settings.ini`), chooses how the game's own textures are drawn in the distance. N64, the default, draws exactly as before. SHARP gives the ground, ships and buildings smaller copies of their textures, so they shimmer less far away. Close up they look the same. Menus, text, the HUD, the sky, cut-outs such as grates, the boot logos, the bottom screen and an HD pack's own textures do not change.

It needs no restart: the game's next picture uses it, so it shows as soon as the panel closes. A `settings.ini` from an older build has no such line and means N64; the line is added the next time a change in the panel is saved, and the other settings stay as they were. An unknown value means N64.

### Owner check (texture filter)

The numbers to look for are in guess 160 of `../ISSUES.md`.

1. Open the panel (Select), turn FRAME TIMES on, leave TEXTURE FILTER at N64 and fly levels 0 and 12 and the opening of level 3 (the first 10 seconds, where ships fill the picture).
2. Set TEXTURE FILTER to SHARP and fly the same three again.
3. With SHARP the far ground should shimmer less, with no grid of lines between its tiles and no blur at a shallow angle. AVG should read the same as it did at N64 on the same scene, above all in level 3's opening (a 30 fps mission reads about 33 ms either way, so a small cost will not show here).
4. Close the app, start it again: TEXTURE FILTER should still be SHARP.

## Medal page

In flight, RB (Tab on desktop) goes through the bottom screen's pages (flight HUD, performance page, medal page), with a short fade through black. It works in the pause menu too. The page stays as you left it for the next mission; each start of the app opens on the flight HUD.

The page shows bronze, silver and gold side by side: your time, accuracy, kills, friendlies saved and bonus now, and what each medal needs. A tick means the number is met. A medal with all five met has a frame and says MET. A medal you can no longer win has a red cross over its icon, and a failed mission crosses out all three. On level 16 the page shows the place each medal needs instead. While the page shows, the radar, objectives, shields, lives and weapon are not on either screen.

Demos and the secret level have no medal page, and RB does nothing in cutscenes.

The GRAPHICS page's last row, MEDAL PAGE (ON or OFF; `medal_page=on|off` in `settings.ini`), is ON by default. OFF removes the page and RB skips it.

### Owner check (medal page)

1. Fly level 0 and press RB twice: the medal page shows. Press it once more: the flight HUD is back.
2. Press Start, then RB: the page changes in the pause menu.
3. Go to the medal page and wait for a cutscene or the end of the level: the page fades to the logo.
4. On the medal page open the settings panel (Select) and set MEDAL PAGE to OFF: the flight HUD is back at once. Set it to ON before you close the panel: the flight HUD stays, and RB switches pages again after you close it.

### Owner check (page names)

1. Fly level 0: the strip below the radar reads MEDALS with LB on the left and PERFORMANCE with RB on the right.
2. Press LB: the medal page shows. Press RB: the flight HUD is back.
3. Press X in flight: it does what LB did before (view or fire mode, by the controls chosen in the game).

## Look

The drawer's Look page holds the remaster effects. The N64 profile has them off and Remaster has them on. COLOUR GRADING is the first remaster effect: it changes the colours of Mos Eisley (level 0), Barkhesh (level 1), Nonnah (level 2), Corellia (level 3), Gerrard V (level 4), The Jade Moon (level 5), Imperial Construction Yards (level 6), Kile II (level 7), Kessel (levels 8 and 9), Taloraan (level 10), Fest (level 11), Chandrila (level 12), Sullust (level 13), Thyferra (level 14), Calamari (level 15), Beggar's Canyon (level 16), the Death Star trench (level 17), Hoth (level 18) and the hidden AT-ST level (level 20). WATER (N64, SMOOTH or REAL) changes the seas of levels 2, 3, 4 and 15, and WATER SHINE (LOW, MEDIUM or HIGH) sets how bright the light on the REAL sea is; REMASTER uses REAL. Each effect adds its own row when it is built (decisions.md, "LOOK page"). CUSTOM joins the choices once an effect is changed. LOOK TOGGLE (Y) swaps between N64 and the preset at any time, without saving.

### Owner check (LOOK page)

Seen by the owner on the Thor on 2026-12-22 (build aa5a8022): the page is there. The steps below were not reported one by one.

1. Open the drawer (Select) and press RB until Look is underlined.
2. Press right on the profile row to show Remaster, then close the drawer with B.
3. Close the app, start it again and open the drawer: the profile should still be Remaster.
4. In the menus the picture should be the same at N64 and REMASTER.

### Owner check (colour grading and LOOK TOGGLE)

1. With the N64 profile, fly level 0 (Mos Eisley) and press Y: the colours change at once and `REMASTER` shows in the top left corner for a second. Press Y again: `N64`, and the old colours.
2. Check that the HUD keeps its colours. Then press Y in the pause menu and in a cutscene.
3. Do the same on level 1 (Barkhesh), level 2 (Nonnah: the mist should be less green), level 3 (Corellia, a dark night level: the ground should be easier to see), level 4 (Gerrard V: an orange and rose sunset with violet shadows), level 5 (The Jade Moon: brighter blue ground, amber lamps and a sky as black as before), level 6 (Imperial Construction Yards: the canyon rock is easier to see and grey, under the same orange sunset), level 7 (Kile II: brighter, redder canyon rock under the same blue sky), level 8 (Kessel: the same orange, with cooler shadows and a train that stands out from the ground), level 9 (Prisons of Kessel: the same colours, with canyon rock that is easier to see), level 10 (Battle Above Taloraan: warmer gold clouds, with the platforms still grey), level 11 (Escape from Fest: whiter snow with dark rock, and a shield that stays turquoise), level 12 (Blockade on Chandrila: fresher green hills under the same blue sky), level 13 (Raid on Sullust: brighter orange lava and dark rock you can see), level 14 (Moff Seerdon's Revenge: greener jungle under a neutral cloud), level 15 (Battle of Calamari: a bluer sea and warmer sand), level 16 (Beggar's Canyon: the look of Mos Eisley), level 17 (Death Star Trench Run: brighter blue-grey metal, with green lasers), level 18 (Hoth) and level 20 (the hidden AT-ST level: the look of Chandrila).
4. Close the app and start it again: the profile is still what you last chose in the drawer, not what Y left.
5. For the cost, note the GPU time in `RS64_PERF=1` (or AVG in FRAME TIMES) at N64 and at REMASTER in the same place.

GLOW (OFF, SOFT or STRONG) lights the picture around engines, laser bolts, flashes and fire on every level; REMASTER uses SOFT.

### Owner check (glow)

1. Fly level 5 (Jade Moon, at night) in an X-wing, open LOOK and set GLOW to OFF, SOFT and STRONG. The light around the engines changes behind the panel at once.
2. Fight on level 11 or 12 and level 13: bolts and explosions glow in their own colour. The shield dome and smoke do not.
3. Look for small lights that flicker: far bolts and engines are the likeliest.
4. Note AVG in FRAME TIMES at OFF and at SOFT.

The shield dome is a round, pale blue dome that moves and never vanishes in REMASTER, and in your own look with any effect on. It has no row, and NEW SHIPS does not
change it. The N64 look keeps the N64's faint haze (before 2026-12-31 it was solid cyan and green by mistake).

### Owner check (shield dome)

1. Fly levels 5, 9, 11, 13 and 20 and press Y near a dome to compare it with the N64's.
2. Shoot it: a red or green ring spreads from the hit. Watch it sink when it is shut down.
3. Fly close to it, and inside it on level 13, and note AVG in FRAME TIMES in both looks.

SUN SHADOWS (OFF, CRAFT or ALL) replaces the flat ground shadows with ones cast from the sun, by your craft or by every object; REMASTER uses ALL.

### Owner check (sun shadows)

1. Fly level 18 (Hoth) low over the snow, open LOOK and set SUN SHADOWS to OFF, CRAFT and ALL. Your shadow changes shape as you bank, and there is only ever one.
2. Fly level 11 past the AT-ATs and buildings, and level 12 beside the train.
3. Look for shadows that pop in at the edges of the screen, crawl or flicker, or lie on top of one painted on the ground.
4. Note AVG in FRAME TIMES at OFF and at ALL in the same place.

SKY (N64 or REAL) gives Mos Eisley, Barkhesh, Nonnah, Kessel Rescue and Kessel Prison a new sky with moving clouds; REMASTER uses REAL. Other levels keep their own sky.

### Owner check (sky)

1. Fly level 1 (Barkhesh), open LOOK and set SKY to N64 and REAL. The clouds drift, and stand still in the pause menu.
   Do the same on level 0 (Mos Eisley), where only thin streaks drift, on level 2 (Nonnah), where looking straight up shows a dark storm eye with gold arcs around it, and on levels 8 and 9 (Kessel): the bands stay in place and slowly change shape.
2. Watch the level's opening for a stutter when the camera cuts.
3. Note AVG in FRAME TIMES at N64 and at REAL in the same place.

TERRAIN (N64 or DETAIL) adds fine bumps, relief light, rounder hills and each level's own touches (sand ripples, rock bands, snow sparkle, lava glow) to the ground; REMASTER uses DETAIL.

### Owner check (terrain)

1. Fly level 4 (Gerrard V) low over the hills, open LOOK and set TERRAIN to N64 and DETAIL. The ground changes behind the panel at once.
2. Look at the ground on levels 2, 7 and 17, which are dark, and 11, 14 and 18, where the grain is turned down. Look for buildings, trees and walkers that float above or sink into the rounder hills.
3. Look for ground that shimmers or crawls far away, and for grain on the sea on levels 3 and 15.
4. Note AVG in FRAME TIMES at N64 and at DETAIL in the same place, first of all on levels 8, 9 and 17, the slowest.

NEW BUILDINGS (OFF or ON) replaces the ten kinds of Mos Eisley building (levels 0, 16 and 20), the eight of Corellia (level 3), sixteen models of Taloraan (level 10), the eight buildings of Gerrard V (level 4), the twelve of Kile II (level 7), the five of Calamari (level 15), the four of Thyferra (level 14), Jabba's palace (level 0), the Imperial bunker (11 levels), the searchlight tower (6 levels) and the rubble of destroyed buildings (18 levels) with new models; REMASTER uses ON.

### Owner check (new buildings)

1. Fly over Mos Eisley and round Jabba's palace in level 0, then Corellia in level 3, Taloraan in level 10, Gerrard V in level 4, Kile II in level 7, Thyferra in level 14 and Calamari in level 15, open LOOK and set NEW BUILDINGS to OFF and ON. The town changes behind the panel at once.
2. Fly at a building from far away: its shape never changes.
3. Shoot buildings on levels 3, 7, 9, 14 and 15: the damage is still the original's, and the new rubble is left. Note AVG with much of it in view. In level 10 let a turret aim at you: its dome and gun turn.
4. Fly round the wide bunkers of levels 9, 11 and 18 and the searchlights of level 9: each bunker has one door across its whole middle, and the beams fade out.
5. Note AVG in FRAME TIMES over the town at OFF and at ON.

FILM TRENCH (OFF or ON) builds the Trench Run (level 17) from panels with the film's light; REMASTER uses ON. No other level changes.

### Owner check (film trench)

1. Fly the Trench Run at OFF and ON. One wall is lit at the top with a hard shadow edge, the rest is in shade.
2. Can you still see the blocks and turrets in time to dodge them?
3. Note AVG in FRAME TIMES at OFF and at ON, with DRAW DISTANCE at MAX, and whether the level starts more slowly.
4. Watch the walls and their tiny lights when the Falcon arrives, and the small details as you fly past: nothing should blink or pop.

HILL SHADOWS (OFF or ON) lets hills shade the ground, ships and buildings; REMASTER uses ON. The Trench Run has none.

### Owner check (hill shadows)

1. Fly Kile II (level 7) through the canyon and up out of it: the ridges are orange as on the N64, and the canyon is only a little darker at ON than at OFF.
2. Look at Barkhesh (level 1), Thyferra (level 14) and Beggar's Canyon (level 16) at OFF and ON.
3. Note AVG in FRAME TIMES at OFF and at ON, with DRAW DISTANCE at MAX, and whether a level starts more slowly.

LAMP LIGHT (OFF or ON) lets explosions, bolts and lamps light ships and buildings; REMASTER uses ON.

### Owner check (lamp light)

1. Fly the Jade Moon (level 5) low between the lamps and shoot things close to your ship and to buildings. They should catch the light for a moment.
2. Fly the Trench Run (level 17): green bolts tint the blocks and your hull.
3. Note AVG in FRAME TIMES at OFF and at ON on both, with DRAW DISTANCE at MAX.

NEW SHIPS (OFF or ON) replaces the craft, the wingmen, the TIEs, the AT-AT, the AT-ST, the AT-PT, the Imperial shuttle, the probe droid, the Imperial gun and missile turrets and the Rebel shield generator with new models; REMASTER uses ON. SHIP DETAIL (HIGH or LOW) on the Performance page picks how many triangles they have.

### Owner check (new ships)

1. Fly each craft, open LOOK and set NEW SHIPS to OFF and ON. The ship changes behind the panel at once.
2. X-wing: close and open the wings. Snowspeeder: brake and turn. Naboo Starfighter: roll, and look at the flaps.
3. Look at the wingmen on level 12 and the TIEs on level 2, near and far.
4. Note AVG in FRAME TIMES at OFF and at ON on levels 2, 12 and 15, with DRAW DISTANCE at MAX.
5. In the hangar, look at the pilots through the glass: markings, visor and suit should read like the originals.
6. Set SHIP DETAIL to LOW and HIGH in flight. The ship changes at once; note AVG at both on level 12.
7. Probe droids on level 0, AT-ATs on level 11, AT-STs on levels 13 and 14, near and far, at SHIP DETAIL HIGH and LOW: joints stay
   together while they walk, and the brightness is close to the original's. Trip an AT-AT with the cable and destroy an AT-ST.
8. Shuttles on levels 3 and 7: the wings fold and open round their hinges, and the engines glow white with a blue halo. AT-PTs on
   levels 2, 4, 5 and 11: near and far, walking, firing and destroyed.
9. Drive the AT-ST on level 20, and note AVG in FRAME TIMES on level 11 at OFF and at ON.
10. Turrets on levels 5, 6 and 13: the heads turn and the guns tilt over their drums (the drums stay still), shots leave the muzzles, a destroyed one leaves the
    torn stump, and far ones look the same with DRAW DISTANCE at MAX. Note AVG over a group of them at OFF and at ON.
11. Shield generator (four half-round drums in a row) on levels 5, 9, 11, 18 and 20: it stands on the ground at the size of the original (switch NEW SHIPS
    OFF and ON beside it), and looks right when shot and destroyed.

### Owner check (water)

1. Fly level 3 (Corellia), open LOOK and set WATER to SMOOTH, then REAL. The sea changes behind the panel at once.
2. At REAL, try WATER SHINE at LOW, MEDIUM and HIGH.
3. Look along the shore and out to the horizon: there should be no line between beach and sea, and no gaps or sparkling dots between tiles.
4. Do the same on level 15 (Calamari, daylight), level 4 (Gerrard V, sunset) and in level 2's opening cutscene (Nonnah, haze).
5. Fly low over open sea with FRAME TIMES on and note AVG at N64 and at REAL.

### Screen for each HUD item

The Second screen page has a row for the Radar, for Shields and lives, and for the Weapon: Bottom (the default), Top or Both (`hud_radar`, `hud_shields` and `hud_weapon` = `bottom|top|both` in `settings.ini`). A change shows at once and is part of the profile. Objectives stay on the bottom. Items on the top look as on the N64, so the lives show there for a few seconds at the start of a mission or a new life and then fade. Moved to the top in mid-flight, they show from the next life on. With the radar on the top only, the bottom shows the objectives large in its place.

To check it: fly level 7, open the drawer and try each row. Then set all three to Top and press RB: the items stay on the top screen while the bottom shows the performance and medal pages.

Result (owner, 2026-12-30): "Looks great".

### Bottom logo

BOTTOM LOGO on the Second screen page (ON or OFF; `bottom_logo=on|off` in `settings.ini`) is ON by default. OFF leaves the bottom screen black wherever the game's logo would show. It needs no restart, and it is part of the profile. A `settings.ini` from an older build has no such line and means ON.

To check it: in a menu, open Second screen and change Bottom logo. The logo should go and come back on the bottom screen while the drawer is still open.

## Pacing log

A separate build of the app that logs when each picture reaches the screen. It plays the same as the normal app. Never share it or keep it installed: it is for measuring. Build it from the branch the installed app came from: an older one lacks newer settings and can drop them from `settings.ini`.

### Owner check (pacing, at 60 and at 120 Hz)

1. Build and install it over the normal app. The save and the ROM copy stay, as long as you build in the folder whose `build\rs64_app\debug.keystore` signed the installed app; if Android refuses the update, copy that file over and build again, never uninstall. From PowerShell in that folder, with `$adb` and `ANDROID_SERIAL` set as in "Install and first run":

   ```
   powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -PacingLog -Install
   ```

   The app is `build\rs64_app\pacing\rs64-pacing.apk`; the normal `rs64.apk` is left alone.
2. Set the Thor's screen to 60 Hz in Android's display settings, close the app and open it again.
3. In the settings panel leave FRAME RATE at 30. Start level 0 and fly for at least 80 seconds without pausing, opening the panel or closing the lid.
4. While still flying, or straight after, save the log:

   ```
   & $adb logcat -d -s rs64-pacing > pacing_60.txt
   ```

5. Clear it with `& $adb logcat -c`, set the screen to 120 Hz, open the app again, fly the same way and save `pacing_120.txt`.
6. Put the normal app back: `powershell -ExecutionPolicy Bypass -File port\android\app\build.ps1 -Install`.

The same lines are in `files/logs/last_run.log`. The one to read is the last `pacing 60 s:` line from the flight:

```
pacing 60 s: 1800 frames, panel 120.0 Hz, callbacks 120.0 Hz, refreshes per frame 3:450 4:900 5:450, even 50.0%, hold changes 1200, worst 41.7 ms, late 900, delay 21.0 ms worst 30.0 ms (display times)
```

**Is the line usable?** Do not decide anything from it, and measure again, if any of these is true:

- It does not end in `(display times)`. `(swap times)` are only when the game handed pictures over, and even motion can read uneven or the reverse. A mixed ending, such as `(1790 display times, 10 swap times)`, always comes with `breaks`, so measure again then too.
- Neither `panel` nor `callbacks` matches the screen's setting (within 1 Hz). With a panel at 120 read as 60, a 3/5 pattern turns into a random mix of 1, 2 and 3.
- It says `rate changes`. Android switched the panel while you flew. Each rate is then listed by itself (`at 60 Hz 2:900 at 120 Hz 4:900`) and `even` is worked out within each, so even motion still reads as even, but a steady minute is better proof. If it happens every time, use the rule below on each rate's own list.
- It starts with less than `pacing 60 s:` (the first five cover 10 to 50 seconds), or it says `breaks`.

If the Thor only ever gives `(swap times)` or a wrong rate, the log cannot decide it.

**Does the pacing fix (B2 to B4) go ahead?** Look only at the list after `refreshes per frame`:

| | Ideal | The fault the fix cures | Slow frames, leave them out |
|---|---|---|---|
| 120 Hz | 4 | 3 and 5 | 6 or more |
| 60 Hz, 1s at least 1 in 100 | 2 | 1 and 3 | 4 or more |
| 60 Hz, fewer 1s or none | 2 | none | 3 or more |

Slow frames are ones the game or the renderer did not finish in time. The pacing fix would not cure them; if they are over 1 in 100, that is a separate problem to report. Leave them out, then:

- 99% or more of the rest at the ideal count: motion is already even, so stop. B2 to B4 are not needed.
- Under 99%: go ahead with B2 to B4.

One uneven line at either 60 or 120 Hz is enough to go ahead. In the example, 900 of 1800 are at 4, so it is 50%: go ahead.

**The rest of the line**

- `refreshes per frame 3:450` means 450 pictures stayed up for 3 refreshes each.
- `even` is the share of pictures with the commonest count. It includes slow frames.
- `hold changes` is how often a picture stayed up for a different time than the one before. Close to the number of frames means a repeating pattern such as 3, 5, 3, 5.
- `worst` is the longest a picture stayed up. A level load inside the minute gives one long hold here.
- `late` counts pictures finished after their retrace. At 60 fps it is close to every frame, which is normal there.
- `delay` is the time from the game handing over a picture to the screen showing it. If it keeps growing from line to line, pictures are queueing up.
- `never shown` and `breaks` appear only when a picture was dropped, when the app paused, or when the log fell far behind.
