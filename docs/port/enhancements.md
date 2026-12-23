# AYN Thor port: planned work and enhancement ideas

Written 2026-12-18. The planned list comes from `docs/superpowers/specs/2026-12-13-ayn-thor-native-port-design.md`
and owner decisions this month. The ideas are a brainstorm: none is approved. The port design's non-goals rule out
enhancements beyond widescreen and 60 fps; ideas marked ⚑ need the owner to relax that rule.

## Planned

### Milestones

| Milestone | What | Status |
|---|---|---|
| 3 | Level 0 by hand: live flight, pause, quit, game over, mission complete, extro, results, bridge | Done 2026-12-19 (plans 3c and 3d; the owner flew level 0 on the Thor) |
| 4 | Sound: audio microcode, MusyX synth, GSM speech, SDL output | Done 2026-12-20 (8796451: 3D sound float conversions) |
| 5 | The Thor app, one screen: APK, ROM picker with sha1 check, Thor controls, vibration as the Rumble Pak, saves in app storage | Done 2026-12-20 but for Task 8's tabled owner checks (Task 6 passed on the Thor) |
| 6 | Both screens: bottom screen with radar, objectives, shields and lives, secondary weapon and ammo, per the approved mockup; the top screen drops all four (owner, 2026-12-20) | Done 2026-12-20 (d667274 to 38c25ff1; the owner checked it on the Thor). Design: `superpowers/specs/2026-12-20-thor-port-m6-both-screens-design.md` |
| 7 | Widescreen and 60 fps. 60 fps is the riskiest goal and may end as "the original frame rate, steady" | Done on `claude/settings-panel-graphics-49d67c` (2026-12-20): Widescreen (Off, 16:9, Fill) and a 60 fps setting in the settings panel |
| 8 | Play-through: every mission, cutscene and menu checked; renderer gaps fixed | Not started |

### Added during milestone 3

| Item | When | Notes |
|---|---|---|
| Title frame rate under load | Done (222c61f) | The cause was texture work in the renderer, not thread switching. Decoded textures are now kept across frames. |
| Optimised native build | Done (decf2e3, acf4d30) | The native build had no optimisation flag. Port libraries first, then game code, each its own commit. Owner decision 2026-12-18. |
| Stall under heavy load | Done (b04f357) | Retrace delivery waited for its handler and starved lower threads. |
| ~~Fibers thread layer~~ | Dropped 2026-12-18 | Measured thread hand-offs cost 12-30 µs, so fibers would not have fixed the slowdown. Owner decision. |
| Parallel drawing and sound mixing | Only if the Thor proves too slow, and after milestone 5 | Run the renderer and mixer on their own host threads, as the N64's RSP and RDP ran beside the CPU. Higher risk: timing races between the game and the renderer. |

## Ideas

### Picture

- **3D at the Thor's full resolution: approved (owner, 2026-12-19)** instead of the N64's 320x240. The owner's
  target is their upscaled emulator recording of level 0 (`build/golden/level 0 run upscaled.mkv`, ignored): "look
  like that or better". Planned straight after the Thor render fixes make the 320x240 picture N64-accurate. Built 2026-12-19 on
  `claude/thor-full-res-3d-aa1d16` (`docs/port/thor_app.md`, "Full resolution"); waiting for the owner's Thor
  recording. The in-game settings panel that switches it is done on `claude/settings-panel-graphics-49d67c` (2026-12-20).
- **Anti-aliasing** (MSAA): done on `claude/settings-panel-graphics-49d67c` (2026-12-20), a settings-panel option.
- **Always use the game's high-resolution mode.** The game has a 640x480 mode for the Expansion Pak; it needs no
  new art.
- **Push back the fog: approved (owner, 2026-12-19).** A longer draw distance on the Thor than the N64's. The fog
  hides distant terrain and pop-in, and the game itself stops drawing far objects, so it needs a game patch as
  well as fog changes. Risky: it changes how missions play. Planned after the Thor render fixes make the
  N64-accurate fog right first; it should be a setting that can return to the N64's distance.
  **Deferred (owner, 2026-12-20): needs a larger terrain grid first.** One number, `gTerrainViewDistance`, sets the
  grid's reach, the far plane, the fog and the object cut-off (`isSphereInViewFrustum`). The grid arrays were 64x64
  (128x128 since part FS4) and doubling the reach crashed level 0; at the N64 distance it already reaches about 35
  cells and draws up to 410. The cell cap, which also sizes the cell cache, is 2048 in missions; 650 is only level 0's
  opening cutscene (`getLevelExpansionMemoryBudget`, `cutsceneLevelMaxGridCells`). The
  enhancement: grow the grid arrays, row spans and index stride in a port patch and size the cell cap by the scale
  squared at level load (about 5,900 cells, 2 MB, at 3x), allocated in the game heap, which lies in a 32 MiB arena
  (`port/src/rdram.c`), not 8 MB; check the terrain texture cache. `isSphereVisibleInSceneView` (DAT spawners spawn
  only off screen) must keep the N64 far plane. The full record is in `docs/port/decisions.md` ("Settings Task 7").
  The settings panel already has a hidden Draw distance row for it.
  **Started (owner, 2026-12-22):** the rulings are in `docs/port/decisions.md` ("Draw distance").
- ⚑ **CRT or scanline filter**, as an option.

### Comfort

- ⚑ **Save states**: quick save and load anywhere. Needs every game thread stopped at a safe point and the
  game's memory, heap and OS state captured; milestone 5's pause gate is a first step.
- **Suspend and resume.** Close the lid or switch apps and come back mid-mission. Already in milestone 5
  (owner confirmed 2026-12-18).
- ⚑ **Button remapping, stick dead zone and response curve.** Milestone 5 has no settings screen by design.
- **Frame pacing for the Thor's 120 Hz panel**, so motion looks even.

### Bottom screen

- **Choose the screen for each HUD item: approved (owner, 2026-12-20).** A setting picks top, bottom or both for the radar, shields and lives, and secondary weapon (objectives stay bottom only). Milestone 6 keeps one placement table in port code so this only has to fill it; it needs a settings screen, which milestone 5 left out.
- **Hide the bottom screen while the game is away: done (milestone 6).** Requested by the owner on 2026-12-20 (milestone 6 Task 8): the bottom panel kept showing the game over the lock screen after a lid close. The app now dismisses the presentation in `onStop` and shows it again in `onStart` (guess 135 was wrong: Android does not hide it with the activity).
- **Pause on lid close: done (milestone 6).** Requested by the owner on 2026-12-20 (milestone 6 Task 8). Closing the lid or pressing Home during play opens the game's own pause menu, as Start does; an open pause menu stays open, and menus, cutscenes and demos are left alone.
- **Get the bottom screen back after minimising: done (milestone 6).** Requested by the owner on 2026-12-20 (milestone 6 Task 8): the bottom screen did not return after a minimise. The app shows the presentation again on every `onStart` whenever it is wanted and missing, including after the system dismissed it (6 Task 7 review, minor 1).
- **Fill the whole bottom panel: done (milestone 6).** Found on 2026-12-20 (milestone 6 Task 8): the bottom surface came up 1240x1025, not 1240x1080. The presentation window now lays out full screen, past the system bars and any cutout, with the system bars hidden; the owner's re-check on 2026-12-20 confirmed 1240x1080.
- **Logo on the bottom screen outside flight: done (2026-12-23).** Full width at normal brightness, from the ROM or the HD pack; BOTTOM LOGO on the LOOK page turns it off (ON by default); it also shows in cutscenes inside a mission (decisions.md, "Bottom screen logo").
- **Live medal targets: done (2026-12-23).** The bottom screen's second page shows what each medal needs and the numbers so far; RB switches to it, and MEDAL PAGE on the GRAPHICS page turns it off (ON by default) (decisions.md, "Medal page").
- ⚑ **A whole-level map** beside the close-up radar.

### Sound

- **Cleaner resampling** at the Thor's native output rate.

### Development and safety

- **Crash log in app storage** on the Thor, readable later without the desktop. Added to milestone 5 (Task 7), 2026-12-18.
- **Input recorder**: record a hand-flown run and replay it as a test. The input-script player already exists.
- **Frame-time overlay**, to measure the Thor before deciding on parallel drawing or 60 fps. Added to milestone 5 (Task 7), 2026-12-18.
- **Automatic builds on GitHub** running the tests that need no ROM.

## Recommended first

- Suspend and resume, the crash log and the frame-time overlay: they help milestone 5 directly and change nothing
  about the game.
- Full-resolution 3D, if the owner relaxes the "no enhancements" rule.
