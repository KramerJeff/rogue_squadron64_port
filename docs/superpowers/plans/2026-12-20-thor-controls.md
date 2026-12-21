# Thor Controls Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Controls page in the port's settings panel: rebind Thor inputs to N64 buttons, stick dead zone, stick response and invert Y, saved with the other settings.

**Architecture:** A new pure module `port/src/controls.c` holds the bindings and the stick maths. `rs64_input_map` asks it which Thor input drives each N64 button and how to scale the stick. `settings.c` loads and saves its keys in the same file. `panel.c` gains a second page with a capture mode for binding. A small glue file reads the game's active layout (`gControllerBindings[0]`) so rows can show action names.

**Tech Stack:** C11, CMake/CTest, SDL2 (desktop and Android), the existing port test helpers (`rs64_add_test`).

**Spec:** `docs/superpowers/specs/2026-12-20-polish-roadmap-and-controls-design.md` (section "Controls").

## Global Constraints

- Defaults are today's mapping exactly: A to A, B to B, LB to L, LT to Z, RT to R, START to START, right stick to the C buttons; X, Y and RB unbound; dead zone 8000; response LINEAR; invert Y OFF.
- At defaults, `rs64_input_map` output is identical to today's for every input, and goldens, boot, menu and script tests are unchanged.
- Select (`RS64_PAD_BACK`) and F3 are never bindable and always open and close the panel.
- Every N64 button always has exactly one Thor input (binding swaps).
- The keyboard mapping does not change. Input scripts bypass the mapping.
- Port work never edits `src/` or `include/`. No code comments (owner rule).
- All git work is done by a Sonnet agent, on branch `claude/polish-controls`. Commit by path; never stage `docs/port/enhancements.md`, `apk_icon.png`, `custom_icon.png` or `docs/model_eval/` (the owner's uncommitted work).
- Test tiers: each task runs `ctest --test-dir build/native -L unit -j4` plus the tests it names; the last task runs the full `ctest --test-dir build/native -j4` and `cmake --build build/android` once before its commit. Native commands run in WSL per `CLAUDE.md`.

## Review Focus

- The A press that starts a capture must not bind A at once: only a source not held when the capture began can bind (Task 4 test `capture_ignores_the_press_that_started_it`).
- Two sources newly pressed in the same poll during capture bind the lowest-numbered `Rs64Source` (Task 4 test `capture_two_at_once_picks_lowest`).
- A hand-edited settings file that binds one Thor input twice still loads one-to-one, because loading applies binds in key order through the swap (Task 3 test `duplicate_binds_stay_one_to_one`).
- Binding START to Y: the Thor START does nothing in the game, Y pauses, and Select still opens the panel (Task 2 test `start_moved_to_y`).
- Binding an unbound X to N64 A leaves the Thor A unbound (Task 1 test `bind_from_unbound_unbinds_old`).

---

### Task 1: The controls module

**Files:**
- Create: `port/src/controls.h`, `port/src/controls.c`
- Test: `port/tests/test_controls.c`; register in `port/tests/CMakeLists.txt` with `rs64_add_test(test_controls test_controls.c ${RS64_ROOT}/port/src/controls.c)` (label `unit` by default)

**Interfaces:**
- Produces (in `controls.h`, which includes `input/input.h`):
  ```c
  typedef enum { RS64_N64_A, RS64_N64_B, RS64_N64_Z, RS64_N64_L, RS64_N64_R, RS64_N64_START,
                 RS64_N64_CU, RS64_N64_CD, RS64_N64_CL, RS64_N64_CR, RS64_N64_COUNT } Rs64N64Button;
  typedef enum { RS64_SRC_NONE = -1, RS64_SRC_A, RS64_SRC_B, RS64_SRC_X, RS64_SRC_Y, RS64_SRC_LB, RS64_SRC_RB,
                 RS64_SRC_LT, RS64_SRC_RT, RS64_SRC_START, RS64_SRC_DPAD_UP, RS64_SRC_DPAD_DOWN,
                 RS64_SRC_DPAD_LEFT, RS64_SRC_DPAD_RIGHT, RS64_SRC_RS_UP, RS64_SRC_RS_DOWN, RS64_SRC_RS_LEFT,
                 RS64_SRC_RS_RIGHT, RS64_SRC_COUNT } Rs64Source;
  enum { RS64_DEAD_ZONE_STEPS = 5, RS64_DEAD_ZONE_DEFAULT = 3 };
  enum { RS64_RESPONSE_LINEAR, RS64_RESPONSE_SMOOTH };
  void rs64_controls_reset(void);
  Rs64Source rs64_controls_binding(Rs64N64Button b);
  void rs64_controls_bind(Rs64N64Button b, Rs64Source src);
  Rs64N64Button rs64_controls_bound_to(Rs64Source src);   /* RS64_N64_COUNT when unbound */
  u16 rs64_controls_n64_bit(Rs64N64Button b);
  int rs64_controls_source_held(const RS64InputState *in, Rs64Source src);
  Rs64Source rs64_controls_first_new(const RS64InputState *now, const RS64InputState *before);
  const char *rs64_controls_button_name(Rs64N64Button b);
  const char *rs64_controls_source_name(Rs64Source src);
  const char *rs64_controls_source_key(Rs64Source src);
  int rs64_controls_dead_zone_step(void);
  void rs64_controls_set_dead_zone_step(int step);
  int rs64_controls_dead_zone(void);
  const char *rs64_controls_dead_zone_label(int step);
  int rs64_controls_response(void);
  void rs64_controls_set_response(int r);
  int rs64_controls_invert_y(void);
  void rs64_controls_set_invert_y(int on);
  s8 rs64_controls_stick(int v);
  ```
- Values the spec leaves to the builder, decided here:
  - Dead-zone steps: `{1638, 3277, 4915, 8000, 11469}`, labels `"5%" "10%" "15%" "24%" "35%"`; step 3 is the default.
  - Names (`button_name`): `A B Z L R START C-UP C-DOWN C-LEFT C-RIGHT`.
  - Source names (panel, at most 7 characters): `A B X Y LB RB LT RT START D-UP D-DOWN D-LEFT D-RIGHT R-UP R-DOWN R-LEFT R-RIGHT`; `RS64_SRC_NONE` is `--`.
  - Source keys (settings file): `pad_a pad_b pad_x pad_y pad_lb pad_rb pad_lt pad_rt pad_start dpad_up dpad_down dpad_left dpad_right rs_up rs_down rs_left rs_right`, and `none`.
  - Held: buttons by their `RS64_PAD_*` bit; LT and RT at `>= 16384`; right stick up `ry <= -16384`, down `ry >= 16384`, left `rx <= -16384`, right `rx >= 16384` (today's `HALF`).
  - `rs64_controls_stick(v)`: zero inside the dead zone, clamp to 32767, `t = (|v| - dz) / (32767 - dz)`; LINEAR gives today's rounded `t * 80` (same integer formula as `scale_axis` in `input.c`); SMOOTH gives `round(80 * (0.4 t + 0.6 t^3))`. Sign follows `v`. Invert is not applied here.
  - `rs64_controls_first_new`: the lowest-numbered source held in `now` and not held in `before`, else `RS64_SRC_NONE`.
  - `rs64_controls_bind(b, src)`: if `src` drives another button `o`, `o` gets `b`'s old source; then `b` gets `src`. `RS64_SRC_NONE` is ignored.

- [ ] **Step 1: Write the failing tests** in `test_controls.c` (same `check`/`failures` style as `test_input_map.c`):
  - `defaults_match_today`: after `rs64_controls_reset()`, A→`RS64_SRC_A`, B→`RS64_SRC_B`, Z→`RS64_SRC_LT`, L→`RS64_SRC_LB`, R→`RS64_SRC_RT`, START→`RS64_SRC_START`, C-UP→`RS64_SRC_RS_UP`, C-DOWN→`RS64_SRC_RS_DOWN`, C-LEFT→`RS64_SRC_RS_LEFT`, C-RIGHT→`RS64_SRC_RS_RIGHT`; `bound_to(RS64_SRC_X) == RS64_N64_COUNT`; dead-zone step 3, `dead_zone() == 8000`, LINEAR, invert off.
  - `bind_swaps`: bind A to `RS64_SRC_B` → A has B, N64 B has `RS64_SRC_A`.
  - `bind_from_unbound_unbinds_old`: bind A to `RS64_SRC_X` → A has X, `bound_to(RS64_SRC_A) == RS64_N64_COUNT`.
  - `every_button_bound_after_random_binds`: 1000 binds with a fixed-seed LCG over buttons and sources; afterwards each N64 button has a source other than NONE and no source drives two buttons.
  - `stick_linear_matches_today`: for every `v` from -32768 to 32767, `rs64_controls_stick(v)` equals the old formula with `DEAD_ZONE 8000` (copy the old `scale_axis` into the test as the reference).
  - `stick_smooth_keeps_ends`: SMOOTH: 0 at the dead zone edge, 80 at 32767, -80 at -32768, and strictly below LINEAR at `v = 16000` and `v = 24000`.
  - `dead_zone_steps`: each step returns its value; `set_dead_zone_step(9)` and `(-1)` leave the step unchanged.
  - `first_new_and_held`: LT at 16383 is not held, 16384 is; `first_new` with `before` holding A and `now` holding A and X returns `RS64_SRC_X`.
- [ ] **Step 2: Run to see it fail.** `cmake --build build/native && ctest --test-dir build/native -R test_controls --output-on-failure` → build fails (no `controls.c`).
- [ ] **Step 3: Implement `controls.c`** to the interface above. Store values with relaxed atomics as `settings.c` does (the panel and the SI read run on one thread, settings load at startup; atomics keep the present thread's reads clean).
- [ ] **Step 4: Run the test and the unit tier.** `ctest --test-dir build/native -R test_controls` passes; `ctest --test-dir build/native -L unit -j4` passes (`test_labels` included).
- [ ] **Step 5: Commit (Sonnet agent).** `git add port/src/controls.h port/src/controls.c port/tests/test_controls.c port/tests/CMakeLists.txt`, message `Add the Thor controls module: bindings and stick response`.

### Task 2: The input map uses the controls

**Files:**
- Modify: `port/src/input/input.c` (`rs64_input_map`, remove `scale_axis`)
- Modify: `port/CMakeLists.txt` (add `src/controls.c` to the port sources the `rs64` program and Android library build), `port/tests/CMakeLists.txt` (add `${RS64_ROOT}/port/src/controls.c` to both `test_input_map` lines and to `test_panel`)
- Test: `port/tests/test_input_map.c`

**Interfaces:**
- Consumes: everything in Task 1's Produces.

Rules in `rs64_input_map` (keyboard code unchanged):
- For each N64 button, OR in its bit when `rs64_controls_source_held(in, rs64_controls_binding(b))`.
- N64 D-pad: each Thor D-pad direction drives its N64 D-pad bit only while `rs64_controls_bound_to(that direction) == RS64_N64_COUNT`.
- Stick: `stick_x = rs64_controls_stick(in->lx)`; `stick_y = rs64_controls_stick(-(int)in->ly)`, negated when invert Y is on. Keyboard arrows still override as today and are not inverted.

- [ ] **Step 1: Write the failing tests** in `test_input_map.c` (call `rs64_controls_reset()` at the start of `main` and after each test that changes controls):
  - `start_moved_to_y`: bind START to `RS64_SRC_Y`; pad START gives no `START_BUTTON`; pad Y gives `START_BUTTON`; feeding `RS64_PAD_BACK` still opens the panel (`rs64_panel_open()` becomes 1; close it again with a second press after a neutral poll).
  - `unbound_x_does_nothing`: at defaults, pad X, Y and RB give button 0.
  - `dpad_override`: bind A to `RS64_SRC_DPAD_UP`; D-pad up gives `A_BUTTON` and not `U_JPAD`; D-pad down still gives `D_JPAD`.
  - `invert_y`: invert on, `ly = -32768` gives `stick_y == -80`; off gives 80; the up arrow key gives 80 either way.
  - `smooth_response_applies`: SMOOTH, `lx = 16000` gives `rs64_controls_stick(16000)` and it is less than the LINEAR value.
  - The existing tests stay unchanged and must still pass (they are the "defaults match today" proof).
- [ ] **Step 2: Run to see the new ones fail.** `ctest --test-dir build/native -R test_input_map --output-on-failure` → FAIL lines for the new tests.
- [ ] **Step 3: Change `rs64_input_map`** to the rules above.
- [ ] **Step 4: Run.** `test_input_map`, `test_panel` and the unit tier pass; `ctest --test-dir build/native -R "boot_title|menus_bridge"` passes.
- [ ] **Step 5: Commit (Sonnet agent).** Files above; message `Route Thor input through the controls bindings`.

### Task 3: Save and load controls with the settings

**Files:**
- Modify: `port/src/controls.h`, `port/src/controls.c`, `port/src/settings.c`
- Modify: `port/tests/CMakeLists.txt` (add `controls.c` to `test_settings` and `settings_startup` if it builds `settings.c`)
- Test: `port/tests/test_settings.c`

**Interfaces:**
- Produces:
  ```c
  int rs64_controls_parse(const char *key, const char *value);  /* 1 if the key is a controls key */
  int rs64_controls_write(FILE *f);                               /* 0 on a write error */
  ```
- Keys: `bind_a bind_b bind_z bind_l bind_r bind_start bind_c_up bind_c_down bind_c_left bind_c_right` with a source key as value (`none` is ignored); `stick_dead_zone=0..4`; `stick_response=linear|smooth`; `invert_y=off|on`. Values arrive already lower-cased by `parse_line`.
- `settings.c`: `rs64_settings_reset` also calls `rs64_controls_reset`; `parse_line` passes any key it does not know to `rs64_controls_parse`; `rs64_settings_save` calls `rs64_controls_write` after its own keys, and a 0 there fails the save like any other write error.

- [ ] **Step 1: Write the failing tests** in `test_settings.c`:
  - `controls_round_trip`: set Z to `RS64_SRC_X`, dead-zone step 1, SMOOTH, invert on; save to a temp file; `rs64_settings_load` it; all four come back; the graphics keys written in the same file round-trip too.
  - `controls_bad_values_keep_defaults`: a file with `bind_z=banana`, `stick_dead_zone=7`, `stick_response=wobbly`, `invert_y=maybe` loads with Z on `RS64_SRC_LT`, step 3, LINEAR, invert off.
  - `duplicate_binds_stay_one_to_one`: a file with `bind_a=pad_x` then `bind_b=pad_x` loads with B on X, A on `RS64_SRC_B` (the swap), and no source driving two buttons.
  - `missing_file_resets_controls`: after changing a binding, loading a missing path gives defaults.
- [ ] **Step 2: Run to see them fail.** `ctest --test-dir build/native -R test_settings --output-on-failure`.
- [ ] **Step 3: Implement** the two functions and the three `settings.c` hooks.
- [ ] **Step 4: Run.** `test_settings`, `settings_startup` and the unit tier pass.
- [ ] **Step 5: Commit (Sonnet agent).** Message `Save Thor controls in the settings file`.

### Task 4: The Controls page in the panel

**Files:**
- Modify: `port/src/panel.h`, `port/src/panel.c`
- Test: `port/tests/test_panel.c`

**Interfaces:**
- Consumes: Task 1, and Task 5's `rs64_controls_action_fn` (declare it in `controls.h` in this task: `extern const char *(*rs64_controls_action_fn)(u16 n64_bit);`, defined `NULL` in `controls.c`; when NULL or returning NULL the row shows the N64 name alone).
- Produces:
  ```c
  enum { RS64_PANEL_PAGE_GRAPHICS, RS64_PANEL_PAGE_CONTROLS };
  int rs64_panel_page(void);
  int rs64_panel_capturing(void);
  extern long long (*rs64_panel_now_ms)(void);   /* monotonic ms; tests replace it */
  ```
  `RS64_PANEL_LINES` grows to fit the Controls page: 14 rows plus header, blank, blank and footer (18). `RS64_PANEL_H` follows from it as today.

Behaviour:
- Header line on both pages: `LB [GRAPHICS] CONTROLS RB` or `LB GRAPHICS [CONTROLS] RB`. LB and RB (fresh presses) switch pages while not capturing; switching keeps each page's own selection. Keyboard: none needed (desktop users use a pad for this page); the graphics page keeps its keys.
- Controls rows in order: the ten N64 buttons, `STICK DEAD ZONE`, `STICK RESPONSE` (`LINEAR`/`SMOOTH`), `INVERT Y` (`OFF`/`ON`), `RESET CONTROLS` (value blank). Button row text: `<name> <action>` on the left (action from `rs64_controls_action_fn(rs64_controls_n64_bit(b))`), the source name on the right.
- Left/right step the three value rows (wrapping, as graphics rows do). A on a button row starts a capture; A on `RESET CONTROLS` calls `rs64_controls_reset()`. Every change sets `changed` so closing saves.
- Capture: the value shows `PRESS...` and the footer `SELECT TO CANCEL`. Each poll, `rs64_controls_first_new(now, start_state_or_previous)` where a source counts only if it was not held when the capture began or has been released since. A result binds through `rs64_controls_bind` and ends the capture. Select or F3 cancels without closing the panel. `rs64_panel_now_ms() - start >= 5000` cancels. While capturing, B, LB, RB and the D-pad are sources, not navigation.
- Panel open/close, pause ownership and swallowing stay as today.

- [ ] **Step 1: Write the failing tests** in `test_panel.c` (fake clock: a static `long long fake_ms` returned by a function assigned to `rs64_panel_now_ms`; reset controls before each test):
  - `pages_switch_with_lb_rb`: open; RB → page CONTROLS and line 0 reads `LB GRAPHICS [CONTROLS] RB`; LB → GRAPHICS; selections kept per page.
  - `controls_rows_render`: on CONTROLS at defaults, the Z row ends in `LT`, the C-RIGHT row ends in `R-RIGHT`, `STICK DEAD ZONE` ends in `24%`; no line is longer than `RS64_PANEL_COLUMNS`.
  - `capture_binds_fresh_press`: select Z, press A (capturing becomes 1), release, press X → Z bound to `RS64_SRC_X`, capturing 0, and `bound_to(RS64_SRC_LT) == RS64_N64_COUNT` (X was unbound, so LT is freed).
  - `capture_ignores_the_press_that_started_it`: select A row, press A and keep holding it for three polls → still capturing, A still on `RS64_SRC_A`.
  - `capture_two_at_once_picks_lowest`: start a capture, release, press Y and LB in the same poll → bound to `RS64_SRC_Y`.
  - `capture_cancel_select`: start a capture, press Select → capturing 0, binding unchanged, panel still open.
  - `capture_timeout`: start a capture, advance `fake_ms` by 5000, poll → capturing 0, unchanged.
  - `select_never_binds`: during capture Select only cancels (covered above) and no `Rs64Source` exists for it.
  - `reset_row`: bind Z to X, select `RESET CONTROLS`, press A → Z back on LT; closing calls save (check the settings file in a temp path, as the existing save tests do).
  - `navigation_survives_any_layout`: bind START to Y and B to X; close with B still works (B closes the panel by its fixed role), Select still opens.
  - `value_rows_step`: right on `STICK RESPONSE` gives SMOOTH, right again LINEAR; left on `STICK DEAD ZONE` from 3 gives 2.
- [ ] **Step 2: Run to see them fail.** `ctest --test-dir build/native -R test_panel --output-on-failure`.
- [ ] **Step 3: Implement** pages, rows, capture and reset in `panel.c`; make the line builder and `rs64_panel_height` use the current page's row count. Check `panel_gl.c` and `overlay_gl.c` still size from `RS64_PANEL_W`/`RS64_PANEL_H` and need no change beyond the larger height.
- [ ] **Step 4: Run.** `test_panel`, `test_input_map`, the unit tier and `ctest --test-dir build/native -R "menus_bridge|boot_pause"` pass. On the desktop with a pad: `build/native/rs64 --rom rogue_squadron.z64 --window`, open the panel, switch to CONTROLS, rebind and check by eye that the page fits its box.
- [ ] **Step 5: Commit (Sonnet agent).** Message `Add the Controls page to the settings panel`.

### Task 5: Action names from the game's layout

**Files:**
- Create: `port/src/controls_actions.c`, `port/src/controls_actions.h`
- Modify: `port/CMakeLists.txt` (build `controls_actions.c` into the program that links the game), and the startup code that already wires port hooks (find where `rs64_input_internal_pads` is assigned, and assign `rs64_controls_action_fn` beside it, on desktop and Android)
- Test: `port/tests/test_controls_actions.c` (unit; links only `controls_actions.c`'s pure part)

**Interfaces:**
- Produces:
  ```c
  const char *rs64_controls_action_for(const u16 *layout, int count, u16 n64_bit);
  const char *rs64_controls_game_action(u16 n64_bit);   /* reads gControllerBindings[0].asArray */
  ```
- Labels by `ControllerSettings` field index (`include/controller_settings.h`): pause `PAUSE`, switch_view `VIEW`, drop_camera `CAMERA`, look_around `LOOK`, cockpit_view `COCKPIT`, close_view `CLOSE`, standard_view `STANDARD`, unknown_input_07 and 08 none, brakes1/2/3 `BRAKE`, thrust `THRUST`, fire_blasters `FIRE`, fire_secondary `SECONDARY`, fire_mode `MODE`, roll `ROLL`, special `SPECIAL`.
- `rs64_controls_action_for` returns the one label whose field's mask includes `n64_bit`; several different labels or none give NULL. The same label from several fields (the three brakes) counts once.
- `rs64_controls_game_action` returns NULL while `gControllerBindings[0]` is all zero (before the game sets a layout). Keep the pure function in a part of the file that does not reference the game symbol, so the unit test can link it (use `#ifndef RS64_CONTROLS_ACTIONS_PURE` around the glue, or split the glue into its own file).

- [ ] **Step 1: Write the failing tests:** `brake_counts_once` (Z in brakes1 and brakes3 only → `BRAKE`), `two_actions_gives_null` (A in fire_blasters and roll → NULL), `no_action_gives_null`, `fire_on_a` (A only in fire_blasters → `FIRE`).
- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement** both functions and the wiring.
- [ ] **Step 4: Run.** The new test and the unit tier pass. Desktop: boot to the title, open the panel's Controls page and record in the report which rows show actions (the game may set its layout only when a save loads; `--exit-at save_loaded` timing). If no row ever shows an action before a mission, say so in the report; that is acceptable.
- [ ] **Step 5: Commit (Sonnet agent).** Message `Show the game's action names on the Controls page`.

### Task 6: Docs and the full check

**Files:**
- Modify: `docs/port/decisions.md` (a "Controls" section: the decided values from Task 1, the capture rules, the D-pad override rule, the action-label rule), `docs/port/thor_app.md` (how to use the Controls page)
- Do not touch `docs/port/enhancements.md` (it has the owner's uncommitted edit); report that its "Button remapping" line should be marked done and let the owner decide.

- [ ] **Step 1:** Write the two doc changes.
- [ ] **Step 2: Full native suite.** `ctest --test-dir build/native -j4` → all pass or skip (77) as before.
- [ ] **Step 3: Android build.** `cmake --build build/android` succeeds.
- [ ] **Step 4: Commit (Sonnet agent).** Message `Document the Thor Controls page`.
- [ ] **Step 5: Owner check on the Thor (tabled, not blocking).** Push the APK; the owner rebinds FIRE to RB, sets SMOOTH and invert, restarts the app and checks the settings stuck and flight feels right.
