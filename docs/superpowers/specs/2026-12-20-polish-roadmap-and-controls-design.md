# Thor port polish: roadmap and Controls design

Approved by the owner on 2026-12-20 ("do it").

## Intent

The owner wants the Thor port to feel like a current release, not an emulator: "make the game look like it was made
in 2026 instead of the 90s". The direction is **the same game, made cleaner**: the original art and lighting, drawn
sharper, further and smoother, with modern comfort features. A remaster look (new lighting, bloom, colour grading) is
not part of this work.

This lifts the port design's "no enhancements beyond widescreen and 60 fps" rule for the items below (the ⚑ items in
`docs/port/enhancements.md`).

## Rules for every item

- Each item is its own project: its own branch, design (if larger than this one), plan, tests written first.
- Every enhancement is a setting that can go back to N64 behaviour, and the N64 value is the default unless the
  owner says otherwise. At the defaults, display lists, goldens and input scripts are unchanged.
- Only drawing and input may change. Game logic, timing, spawning and NPC behaviour stay the N64's (the Settings
  Task 7 rule for `isSphereVisibleInSceneView` applies to every item).
- Port work never edits `src/` or `include/`; game changes are port patches.
- Test tiers per `CLAUDE.md` (native build section): agents run unit plus nearest tests and `cmake --build
  build/android`; the orchestrating session runs the full `ctest --test-dir build/native -j4` once per commit.

## Roadmap, in order

1. **Controls** (this document).
2. **Draw distance**: grow the terrain grid in a port patch (arrays, row spans, index stride, cell cap sized by the
   scale squared at level load, allocated in the game heap, whose arena is 32 MiB, not 8), then show the hidden N64 / Far / Max row.
   Spawners keep the N64 far plane. Record: `docs/port/decisions.md`, "Settings Task 7". Needs its own design.
3. **HUD placement per screen**: a setting for each of radar, shields and lives, and secondary weapon: top, bottom
   or both. Fills milestone 6's placement table.
4. **Picture**: mipmaps and anisotropic filtering on the game's own textures (today only HD pack textures get them),
   and frame pacing for the Thor's 120 Hz panel.
5. **Widescreen menus**: first the hangar and briefing 3D scenes use the sides, then extend or fill the 4:3
   backdrops. Moving menu text to the edges is left for later.
   Replaced by the remaster plan's item 0 (owner, 2026-12-21).
6. **Bottom screen**: the game's logo outside missions, then live medal targets.
7. **Save states**: last, as their own project.

## Controls

### What the player gets

The settings panel (Select on the Thor, F3 on the desktop) gets a second page. LB and RB switch pages; the header
shows `< GRAPHICS   CONTROLS >` with the current page highlighted. The graphics page is today's list, unchanged.

The Controls page lists:

| Row | Values |
|---|---|
| One row per bindable N64 button: A, B, Z, L, R, START, C-UP, C-DOWN, C-LEFT, C-RIGHT | the Thor input bound to it |
| STICK DEAD ZONE | five steps; the default step is today's 8000 (about 24%) |
| STICK RESPONSE | LINEAR (today) or SMOOTH (finer control near the centre) |
| INVERT Y | OFF (today) or ON |
| RESET CONTROLS | sets every row on this page back to its default |

Each N64 button row also shows the action the game's active control layout gives that button (for example
`Z  BRAKE`), read from `gControllerBindings[0]`, so the player sees actions, not just N64 button names. When a button
has several actions or none, the row shows the N64 name alone.

**Binding a button:** select a row and press A. The value reads `PRESS A BUTTON`. The next fresh press of any
bindable Thor input binds it. Select cancels; so does five seconds with no press. If that Thor input was already
bound to another N64 button, the two swap, so every N64 button always has exactly one Thor input and none can be
lost.

**Bindable Thor inputs:** A, B, X, Y, LB, RB, LT, RT, START, the four D-pad directions and the four right-stick
directions. Select is never bindable and always opens and closes the panel, and the panel's own navigation (D-pad,
A, B, LB, RB) is fixed while it is open, so a bad layout can never lock the player out.

**Defaults** are today's mapping exactly: A to A, B to B, LB to L, LT to Z, RT to R, START to START, right stick to
the C buttons. X, Y and RB start unbound. The N64 D-pad stays fixed to the Thor D-pad, unless a D-pad direction is
bound to an N64 button, in which case that direction drives only the bound button.

### Rules

- The left stick is always the N64 stick. Dead zone, response and invert apply to it only.
- SMOOTH response keeps the same full range (a full push still gives the N64's full 80) and the same dead zone.
- Invert Y flips the stick's vertical axis everywhere the game reads the stick, menus included.
- The keyboard mapping on the desktop does not change.
- Input scripts (`rs64_script_poll`) bypass the mapping, so scripted tests are unchanged whatever the settings say.
- Controls are saved in the same settings file as the graphics settings, as new keys (for example
  `bind_z=pad_lt`, `stick_dead_zone=3`, `stick_response=smooth`, `invert_y=on`). A missing or bad key leaves its
  default. Saving writes both pages' keys.
- Changes apply at once, without a restart.

### Anti-goals

- Any change to play at the default settings.
- A layout that leaves an N64 button unbound or makes the panel unreachable.
- Duplicating the game's own layout choice (Luke, Wedge, Janson, Hobbie): that stays in the game's options menu.

### Approaches considered

1. **Port-side remap of Thor inputs to N64 buttons, in the settings panel (chosen).** Small, lives entirely in
   `port/src/input/` and `port/src/panel.c`, works in every screen including menus, and leaves the game's own layouts
   working on top.
2. **Edit the game's `gControllerBindings` from the port.** Lets rows be pure actions, but only covers missions
   (menus read raw buttons), fights the game's own layout menu, and needs game patches. Rejected.
3. **Android-side remap in the Thor app's Java layer.** Desktop builds would not get it, and it cannot show the
   game's action names. Rejected.

### Left to the builder

- The five dead-zone values and their labels, and the SMOOTH curve's formula (any curve that keeps the endpoints and
  is gentler near the centre).
- How the action names are derived from `gControllerBindings[0]` and their short labels.
- The internal storage of bindings and how the settings file holds both pages.
- How the panel's height and line count grow to fit the longer page.

### Tests (written first)

- `test_input_map`: defaults give exactly today's output for every input; binding and swapping; unbound X, Y, RB do
  nothing; D-pad passthrough and override; dead zone steps; SMOOTH keeps 0 and 80 and is below LINEAR in between;
  invert Y.
- `test_settings`: control keys round-trip; bad or missing values keep defaults; graphics keys still round-trip.
- `test_panel`: page switch with LB and RB; capture binds on a fresh press, cancels on Select and on timeout; swap;
  Select never binds; reset; navigation still works after any layout.
- The nearest menu test (`menus_bridge`) and the boot tests pass at defaults.
