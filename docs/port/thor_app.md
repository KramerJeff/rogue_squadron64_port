# Thor app

Milestone 5 of the port (`superpowers/specs/2026-12-17-thor-port-m5-app-design.md`). This file holds what the device
showed.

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
   the left trigger (Z), the right trigger (R), LB (L) and the right stick (the four C buttons) do what those N64
   buttons do; X, Y, RB and Select do nothing yet.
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
cd C:\Users\jeffk\projects\rogue_squadron64\.claude\worktrees\ayn-thor-native-port-d5f197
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

Select shows or hides the frame-time display in the black bar right of the picture: game frames per second (`FPS`),
average and worst frame time in milliseconds (`AVG`, `MAX`) and the renderer's time per frame (`DRAW`), refreshed
once a second. It starts off at every launch. While it is on, the same numbers go to the log once a second as
`frames: <fps> fps avg <a> ms worst <w> ms render <r> ms`.

On the desktop, F3 does what Select does, `RS64_FRAME_STATS=1` starts with the display on, and `--log-dir <dir>`
keeps the log there instead of on the terminal.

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
the shaders, the picture's target and every texture if Android lost it), then resumes the game where it stopped. Up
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

## Task 8 checks still to run (tabled by the owner, 2026-12-20)

Covered by earlier runs: install, the title with sound, the controls through level 0, rumble, the lid and Home, the
frame-time display and both run logs. Still to run on the Thor, in this order (the first wipes the app's data):

1. Clear the app's storage, pick a wrong file (the message and **Pick again**), then the ROM.
2. Make a save, close with Back, open again: no picker, save kept.
3. `build.ps1 -SkipNative -Install` again: no picker, save kept.
4. A photo of the frame-time display on the title and in flight (guess 114).
5. Optional: a Bluetooth pad beside the built-in controls (expected to fail until guess 98's fix).

## Milestone 6: both screens (2026-12-20)

Design: `superpowers/specs/2026-12-20-thor-port-m6-both-screens-design.md`. The Thor's top screen draws the game
without the radar, objectives, shields, lives and secondary weapon; the bottom screen draws them. On the Thor the app
shows the bottom screen on the second display through a `Presentation`; nothing needs switching on. The bottom is
plain black outside missions.

When a level ends (complete, failed or quit from the pause menu), the bottom fades evenly to that black while the black
swipe crosses the top screen: same start, same half second.

On the desktop the bottom screen opens as a second window. `--one-screen` keeps everything on the top screen as
before (no second window, the HUD stays on top). `--screenshot-bottom <file>` writes the bottom picture off screen
when the run exits, like `--screenshot` does for the top. CTest `golden_bottom` checks it against a reference and
skips (exit 77) until the owner accepts one.

When the app goes away (lid close, Home), the bottom screen is hidden, and the game opens its own pause menu through
the Start path during play. Menus, cutscenes and demos are left alone, and an open pause menu stays open. Coming back
shows both screens, also after a minimise.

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
## Anti-aliasing

The settings panel's ANTI-ALIASING row (OFF, 2X, 4X; `anti_aliasing=off|2x|4x` in `settings.ini`) draws the game
frame multisampled and resolves it before it is shown (decisions.md, "Anti-aliasing"). OFF draws exactly as before.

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

## Controls

The settings panel (Select) has three pages: GRAPHICS, CONTROLS and LOOK. RB moves one page right and LB one page left. CONTROLS is the second page.

1. Press Select to open the panel, then RB or LB to reach CONTROLS.
2. Up and down move through the rows: the ten N64 buttons (A, B, Z, L, R, START, C-UP, C-DOWN, C-LEFT, C-RIGHT), then STICK DEAD ZONE, STICK RESPONSE, INVERT Y and RESET CONTROLS. Each button row shows the Thor input it uses, and the game's action name once a mission has started (for example FIRE).
3. To rebind a button, move to its row and press A. The row shows `PRESS...`. Press the Thor button, trigger or stick direction you want. Select cancels, and so does waiting 5 s.
4. If that input already drives another N64 button, the two swap, so every N64 button always has an input.
5. Left and right change STICK DEAD ZONE (5%, 10%, 15%, 24%, 35%), STICK RESPONSE (LINEAR or SMOOTH) and INVERT Y (OFF or ON). A also steps these rows.
6. RESET CONTROLS (A) puts back the defaults: A to A, B to B, LB to L, LT to Z, RT to R, START to START, the right stick to the C buttons, 24%, LINEAR, OFF.
7. Close the panel with Select or B. The changes are saved then, in the same settings file as the graphics options.

Select and the desktop's F3 cannot be bound. The D-pad keeps working as the N64 D-pad unless you bind a D-pad direction to a button. INVERT Y applies to the Thor's left stick only, not the keyboard.

## Menu art

The GRAPHICS page's last row, MENU ART (WIDE or ORIGINAL; `menu_art=wide|original` in `settings.ini`), chooses what an HD pack's wide backdrops show beside the N64 picture on the title, menus, results, credits, Concert Hall and crawls: the pack's wide art (WIDE, the default) or black sides (ORIGINAL). It needs no restart; the new picture shows when the panel closes. It matters only with WIDESCREEN on and a pack with wide backdrops (`hd_pack.md`).

### Owner check (menu art)

1. With WIDESCREEN at FILL and HD TEXTURES on, open the panel (Select) on the main menu and set MENU ART to ORIGINAL.
2. Close the panel with B: the sides should be black and the middle unchanged.
3. Change menu pages a few times: no lines should show in the wipe.
4. Set WIDE again: the sides should come back.

## Look

The settings panel's third page, LOOK, holds the PRESET row: N64 (the default), REMASTER or CUSTOM (`look=n64|remaster|custom` in `settings.ini`). There are no remaster effects yet, so the page says `NO REMASTER EFFECTS YET` and the picture is the same at every preset. Each effect adds its own row when it is built (decisions.md, "LOOK page"). CUSTOM joins the choices once an effect can be changed.

### Owner check (LOOK page)

1. Open the panel (Select) and press RB until LOOK is in brackets.
2. Press right on PRESET to show REMASTER, then close the panel with B.
3. Close the app, start it again and open LOOK: PRESET should still be REMASTER.
4. The picture should be the same at N64 and REMASTER.
