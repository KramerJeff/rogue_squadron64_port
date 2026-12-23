# src/menu_overlay/intro_crawl.c

## Port from build-check

All 4 tier A functions matched (build-check commit b470215), `OBJECT MATCH`: `initIntroCrawl`,
`selectPostCrawlCraft`, `updateIntroCrawlAudio`, `startIntroCrawlAudio`.
Still asm and not attempted: `loadIntroCrawlModels` (tier B, aliases), `buildIntroCrawlTextMesh` and
`runIntroCrawl` (tier D). `tickMultiPartVoiceLine`, which the hand-off lists here, belongs to `menu_voice_lines.c`.

Notes:
- `startIntroCrawlAudio` and `updateIntroCrawlAudio` share a `static inline` copy of
  `setIntroCrawlListenerMtx` (the out-of-line one comes later in the file).
- `selectPostCrawlCraft`: the six strings that the `.data` tables also reference stay as `INCLUDE_RODATA` + `extern`;
  the other strings are literals and the `switch` emits the jump table. It reads `gGameSettingsVehicleId`
  (`gGameSettings.vehicleId`); writing it as the struct field gives the same code but a differently named relocation
  (score 2 in `check_func.py`). The old `#ifdef NONMATCHING_DATA` version is gone.
- `startIntroCrawlAudio` starts with `m = NULL` and reads through `m` after the loop. It would read a null
  pointer only if `gPostIntroCrawlNumCraft[craft]` were 0. `v1`-`v3` are `f32[4]` with three elements used, and
  `v2` is passed twice to `sndAddListener`.
- Local types added: `UnkModelViewerView`, `UnkModelViewerSndCfg`; `UnkModelViewerCraft` (stride 0x90) now has the
  audio node at 0x8, volume byte at 0x4C and positions at 0x50 / 0x68.
- Header declarations that are wrong: `main/musyx_synth.h` has `void setEchoConfigIfSynthActive(void)`, but the caller here passes
  a config pointer; `main/dat_file_loading.h` has `loadDatFile(s32)` where callers pass a string. Neither is included here.

## Legitimacy fixes

`startIntroCrawlAudio` is back to INCLUDE_ASM. The target sets `m = 0` in the delay slot of the `beqz` at 800CAEC4 and reads through it at 800CB23C when the craft count is 0 (the table holds 3,4,4,4, so valid input does not reach it). The draft returns instead; score 3, the added test. Six forms tried.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass

Worker dintro. Default compiler (gcc 2.8.1 -O2). `startIntroCrawlAudio` left alone (original-game NULL read, see above).

### loadIntroCrawlModels (240) - MATCH

- `u8 craft` parameter (an `s32` parameter with `(u8)` casts spilled it to the stack).
- The logo colour call reads `gIntroCrawlModels[1].unk04` through a pointer assigned inside the `if (i == 1)`:
  `logo = &gIntroCrawlModels[1];` (commented in the source). gcc hoists it as base + 0x30 into `s8`; writing
  the element directly gives `52(s2)` and 12 points.
- The three `lw/sw` triplets per model are three `struct Struct3f` copies (pos, rot, scale) from the dat item.
- Local types: `UnkModelViewerDatXform` (dat item: pos/rot/scale at 0x10/0x1C/0x28); `UnkModelViewerModel` widened
  (0x00 name, 0x04 mesh, 0x08 dat item, 0x0C pos, 0x18 rot, 0x24 scale); `UnkModelViewerCraft` now has `f32 unk04`
  (spawn delay), `f32 unk5C[3]` (rotation), `u32 unk74[3]` (route), `Struct3f unk80`, `void *unk8C` (model instance).
  The struct and extern blocks moved above `runIntroCrawl` so that function can use them.

### buildIntroCrawlTextMesh (443) - NEW DRAFT, score 44

What it does: lays out the intro-crawl text of `gIntroCrawlTextId[textIdx]` into one meshdef1 per line. Each glyph is
a 0x38-byte face group + quad face in `gIntroCrawlGlyphFaces` and four vertices in a 0x1800-byte stack buffer; `*`
centres a line, `{`/`}` switch scale, lines wider than 8.7 rewind to the last space (`goto retry`). Returns the total
height. Second argument is a `struct meshdef0_inner` (0x4C, memset), its list is at 0x10.

What moved the score (455 -> 44): the line-finish code inside the character loop's `if` (the target places it right
after the test and the switch cases after it); a pointer to the quad face (`f = &g->face`) so the face stores go
through `+0x10`; case order `' '`, `'*'`, `'{'`, `'}'`; `text = getGameOrFrontText(...)` before `count = 0`;
`mesh->m.unk0C = 0x60009` before the per-line zeroing; `v` assigned just before the vertex loops.

Still differs: (1) the vertex base. The target computes `(vbytes + &spaces) + 16` with the +16 late in the block (the
`spaces` address is a spilled loop invariant at sp+0x182C); every legal form I tried folds the 16 into the store
offsets or uses sp+0x20 directly. A `struct { u8 spaces[16]; f32 verts[512][3]; }` with
`v = (f32(*)[3])((u8 *)&work + vbytes + 16)` gives the right two instructions but schedules them together (45).
Because of this the colour address `lui` lands in `v0` instead of `t5` and the four `0xFC0` uv stores move.
(2) `addu v0,s4,a0` operand order for the last vertex x (the form indexed by nverts gets it right but loses the
`vbytes` induction variable). (3) the char-loop `beq` delay slot holds `p++` where the target has `move s0,zero`.
Ruled out: `nverts`-only indexing (99-115, the inner loop is not strength-reduced or a second giv is made), separate
pointer variables for the vertex buffer (89-93), chained uv assignments, declaration reorders.
Permuter: one 900 s run, best was dead-code or uninitialised-variable tricks (not usable).

### runIntroCrawl (698) - NEW DRAFT, score 51

The frame loop of the post-crawl model viewer: scrolls the logo and text page (`state` 0-2), fades the text out (3),
then flies the crafts in (4) until one is past 0.98 or the player skips. Draw-list pushes are a `VIEW_PUSH` macro
(`if ((node->next = head) != NULL) node->next->prev = node; node->prev = NULL; head = node;`); case 1 and case 2
share the scroll tail through a `goto scroll` (gcc cross-jumped it in the target anyway).

What moved the score (181 -> 51): declaring the spilled locals in stack-slot order (`showLogo, done, soundPlayed,
state, counter, logoY, logoZ, fogNear, fogScale, speed, time, timer, textElem`; gcc gives spill slots in pseudo
order), the assignment-in-condition form of the list push, `m = &gIntroCrawlModels[showLogo]` inside
`if (showLogo == 1)` (cse knows `showLogo == 1`, giving `s5 + 48` like the target) with the matrix read as
`gIntroCrawlModels[1].unk04`, a separate matrix variable for the logo, the clamp written as if/else into the
`scale` variable, `time = timer = 0` after `insertLookupEntry`, and `fade = 0` after them (from the permuter).

Still differs: `m`/logo matrix get `s0`/`s1` swapped; the clamp keeps `t` in `f0` where the target keeps it in `f20`;
the skip flag is computed straight into `s0` (target: `v1`, copied to `s0` in the delay slot of
`stepScreenFade`; ternary, inline helper, s32 temp all tried); prologue constant loads (`li t0,1`)
scheduled earlier; one relocation the file cannot fix (below).
Permuter: one 900 s run (from the score-55 version). Apart from the `fade = 0` move, its best candidates keep 0.2f in
a variable assigned on only one path plus a `volatile` pad, which is not usable.

### Outside this file

- `reloc_addrs.txt`: `addiu $a0, $s6, 0x370` at rom 0x131498 (800CA2F8, `runIntroCrawl`) is an unpaired
  `%lo(gIntroCrawlCameraSetup)` (the `%hi` is at 0x130E3C). Proposed line:
  `rom:0x131498 reloc:MIPS_LO16 symbol:gIntroCrawlCameraSetup`. Until then C emits a relocation the target lacks.
- `include/menu_overlay/intro_crawl.h`: `runIntroCrawl` passes `craft` to `runMusyXTaskWrapper`
  (a0 set in the jal delay slot), so its definition here is now `void runMusyXTaskWrapper(u8 craft)` (the
  argument is unused; still MATCH). The header still says `(void)`; nothing includes it.
- `src/menu_overlay/menu_init_and_unlocks.c` declares `runIntroCrawl(s32, u8)`; both parameters are stored with `sb`, so it is
  `(u8 ctrl, u8 craft)`.
- Wrong shared prototypes worked around with local declarations (only the draft uses them): `format_text_elements.h`
  `releaseTextureContextIndex(void)` (takes the text element), `loadBackdropTextureContext(s32 ...)` (first
  argument is a string), `getTextureContextUiElement` (returns the `ui_element_mk2 *` that `insertLookupEntry` takes),
  `stepScreenFade`/`isScreenFadeActive` return `u8` (the caller masks with `andi 0xFF`).
- Missing prototypes declared locally: `placeOnSplineWithOrientation`, `setupCameraMatrices`,
  `updateCraftEnvMapAndEngineFlicker`, `strlen` (unsigned compare, so `u32`), `instantiateHobObjectByName`,
  `allocAndSetupModelInstance`.

## Original-bug reproduction (2026-12-01)

`startIntroCrawlAudio`: **MATCH**. The added `if (m == NULL) return;` is gone: with a craft count of zero the original reads the matrix through NULL (the counts are all non-zero).

## Depth pass 2 (2026-12-03)

Default compiler (gcc 2.8.1 -O2). Both drafts improved; the file is still `OBJECT MATCH` with both as `INCLUDE_ASM`.

### buildIntroCrawlTextMesh (443) - draft, score 44 -> 7

What moved the score:
- The stack buffer is one local struct `struct { u8 spaces[16]; f32 verts[0x200][3]; } work;`.
- The colour is read through a local pointer `yellow = (struct rgba *)introCrawlYellowColor;`, set as the first line
  of the default case, then `g->color = *yellow;`. The `%hi` is then rematerialized by reload (`lui t5`) instead of
  living in `v0`, which fixes the t-register rotation of the uv/colour stores (44 -> 21).
- The vertex base is assigned twice: `v = (f32(*)[3])(vbytes + (s32)&work); v = (f32(*)[3])((u8 *)v + 16);`.
  A single assignment gets sched1's register-birth boost and lands both instructions together; two assignments
  give the target's late `+16` (21 -> 9).
- Integer address arithmetic (owner-approved, commented): the glyph group is `face * 0x38 + (u32)gIntroCrawlGlyphFaces`
  (index first in the `addu`) and the last-vertex x is read as
  `((f32(*)[3])(vbytes + (s32)mesh->verts))[-4][0]`. Written `0x38` rather than `sizeof`: the permuter's
  pycparser rejects `face * sizeof(struct X)`.
- Group stores in the order prev_facegroup, next_facegroup, `f = &g->face`, face_offset, face_count (9 -> 7).

Still differs: the target has one more `move s0,zero` (s0 is the `u16 i`), in the delay slot of the char loop's
`c == '\n'` `beq`, and keeps `p++` before the compare (size 425 vs 424). Tried: `i = 0` at the loop head with the
following loops written `for (; ...)` (21, 174, 178, frame +8); a separate head counter for the centring loop (27);
`c = *p; p++;`; a dead `i = 0` (flow deletes it).
Permuter (900 s from the score-7 source): best 2, with `nv2 = nverts;` at the loop head tested later as
`if (nv2 != 0)`. That gives `move s0,s1` / `beqz s0` where the target has `move s0,zero` / `beqz s1`, so it is not the
original's shape; not used.

### runIntroCrawl (698) - draft, score 50 -> 7

What moved the score:
- Skip test: `res` (a new `u8`) is computed under `if (skip)` from the unlock result, then `skip = res;` before the
  `stepScreenFade` test. Reusing `skip` for the unlock result keeps the copy through cse1, so the
  value is built in `v1` and copied to `s0` in the call's delay slot, as in the target.
- Clamp written as the `static inline f32 clampUnitF(f32 x)` helper that assigns the bound back into `x`, called as
  `t = gPostIntroCrawlCraft[i].unk04; t = clampUnitF(t);` (23 -> 13; also fixed the `m`/logo matrix s0/s1 swap).
  A return-form helper gets the branch shape but coalesces the result with `t` in `f20` and grows the frame (89).
- The logo scale is the literal `* 0.2f` at each of the three uses, not a `scale` variable (13 -> 11).
- Init order: `logoZ = 10.6f; textElem = loadBackdropTextureContext(...); showLogo = 1; counter = 0;
  soundPlayed = 0; state = 0;` fixes the order of the prologue constant loads (11 -> 7).

Still differs: the clamp. The target keeps the result in `f0` with plain `bc1t`, `mov.s f0,f6` in the delay slot
for each bound, `mov.s f0,f20` on the fall-through and `mov.s f20,f0` at the join; this version differs in those
delay slots and moves, and `mov.s f20,f2` is scheduled one instruction early. Tried clamp forms: early-return,
nested ternary, separate result variable (with and without else), bounds as parameters.

The `reloc_addrs.txt` line proposed by the first depth pass (`rom:0x131498`) is now in the repo; the remaining score
is all the clamp.

## Depth pass 3 (wave 16, 2026-12-03)

No fork lead (the build-check fork has both as `INCLUDE_ASM`; its `runLegalScreen` is a different function
in menu_screens). Both drafts unchanged at score 7; the source file is back to its state before the pass (`OBJECT MATCH`).

### buildIntroCrawlTextMesh - score 7, unchanged

What the extra `move s0,zero` must be: it is filled into the `c == '\n'` `beq` delay slot from *before* the branch
(reorg's `fill_simple_delay_slots`; the target thread starts with `beqz s1` and the fall-through thread with a jump,
so it cannot come from either thread). At the hard-register level it is dead on every path (each later loop sets s0
first, and the default case overwrites it with `andi s0,s5,0xff`), so in the original it was a pseudo that flow saw
as live, set to 0 in the char loop's top block.
- `i = 0;` after `c = *p++;` with one or more of the following loops written `for (; ...)`: 174-183 (the extra
  live range costs a saved register; frame +8). Plain `i = 0;` there: flow deletes it (7).
- Permuter (900 s, `-j 2`): best was a pointer copy `q = p;` after `c = *p++`, used for `stop == q` and
  `stop = q - 2`. check_func: score 3, size 425 (count right), but it gives `move s0,s8` where the target has
  `move s0,zero`, and the retry code then reads `s0` instead of `s8`. So the target's value is a zero-valued pseudo
  that is live from the char-loop top into the line-finish code; no natural C for it found. Not kept.

### runIntroCrawl - score 7, unchanged

Diagnosis of the clamp from RTL dumps (`-dj -ds -dL -dl`):
- The target is the plain if/else layout *without* jump.c's "if (c) x = a; else x = b; -> x = b; if (c) x = a"
  transform: `if (!(t > 1)) goto ELSE; r = 1.0; goto J; ELSE: r = t;`. Reorg fills the `bc1f` slot with `r = 1.0`
  from the fall-through and then inverts the branch over the `j`, giving `bc1t J` / `mov.s f0,f6` / `mov.s f0,f20`.
  Reload inherits the `1.0` reload register (f6) from the compare into the copy.
- Every C form tried gets transformed. Conditions (gcc 2.8.1 jump.c): B (the else value) must be a REG, SUBREG or
  constant (`const_double` counts), with no notes except a matching REG_EQUAL. Forms where `t` is the else value
  (`(t > 1) ? 1 : t`, if/else with `r`, inline with `r`, early returns, `goto clamped`) give `r = t; if (...) r = 1`
  (score 17, size 659; the first bound is already right in all of them). Reading the else value from memory
  (`r = gPostIntroCrawlCraft[i].unk04`) blocks the jump1 transform but the jump pass after cse does it anyway (17).
- The reverse orientation (`!(t > 1.0f) ? t : 1.0f`, `t <= 1.0f`, if/else) is transformed into
  `r = 1.0; if (1 < t) skip; r = t`, which is the right branch shape, but the copy lands before the compare, so the
  `1.0` and `r` share f0 (`li.s f0` + `c.lt.s f0`) and `bc1fl` replaces `bc1t`. It also changes loop.c's
  decisions in the craft loop: `zero_extend(craft)` (regno 250) is hoisted into a saved register (`move s7,v1`) and the
  frame grows by 8 (83-91). loop.c's rule here: savings 2 x life 2 x threshold against the loop's real-insn count;
  113 insns with 11 earlier moves keeps it in the loop (as the target does), 111 insns or 10 moves hoists it.
- Clamp forms tried this pass (about 40, scripted): nested ternaries with every spelling of both compares
  (`<`, `!(>=)`, `>=`, `!(<)` x `>`, `1 <`, `!(>)`, `<=`, `!(1 <)`), if/else-if/else into `r`, inline helpers
  (ternary, `r`, early return, early return in reverse orientation, bounds as parameters), `goto` chains,
  `r = t; if ... ` (7, same as the base), the write-back if without else on `t` (83).

## Depth pass 17 (wave 17, 2026-12-03)

Default compiler (gcc 2.8.1 -O2). Both drafts matched; the file is `OBJECT MATCH` with no function left in assembly.
Each match uses one owner-approved trick, commented in the source.

### buildIntroCrawlTextMesh (425) - MATCH (score 7 -> 0)

The missing `move s0,zero` is a zero-valued pseudo set in the character loop's top block and kept live by a read in
the line-finish code that disappears only after register allocation. A dead clamp does that: flow deletes the clamp's
set but not its branch, so the read keeps the zero alive, and jump2 deletes the empty branch (and its compare, through
`delete_computation`) after reload and sched2. The added C is:
- `i = 0;` right after `c = *p++;` (the loop index, which every later loop resets anyway), and
- `if (i > nverts) { i = nverts; }` right after `resetMeshFrameStamp(&mesh->m);`, marked `TODO(revisit)`.

Because the clamp sits after the line-finish calls, the zero crosses calls and gets s0, the same register `i` already
has, so there is no new saved register. Other placements found with a separate `u16 n` (`n = 0;` at the char-loop top):
after `resetMeshFrameStamp` or just before `if (centered)` match (with `> nverts`, `> 4` or `!= 0`); after `zmemcpy`,
inside the `nverts` block, gives 30. With `i` itself, a clamp before `if (centered)` gives 2, and `> nspaces` gives 29. A
plain `i = 0;` at the start of the line-finish code (no clamp) is not deleted: cse then drops the centring loop's own
`i = 0`, `i` lives across the calls and the frame grows by 8 (179).

### runIntroCrawl (658) - MATCH (score 7 -> 0)

The clamp is the plain if/else-if/else into `r`, followed by `t = r;`, with a dead store `t = 1.0f;` next to `r = 1.0f;`
in the middle arm. jump.c turns `if (c) x = a; else x = b;` into `x = b; if (c) x = a;` only when the arm is a single
set followed by the jump. A second set in the arm stops that on every jump pass, and flow then deletes the dead
store, which leaves the target's plain layout: `bc1t`, `mov.s f0,f6` in each delay slot, fall-through `mov.s f0,f20`,
join `mov.s f20,f0`. A dead store in both bound arms gives 2; the same with each `t = bound` before the `r = bound`
also gives 2; without the dead store it is 17 (the jump.c transform). The `clampUnitF` inline helper is gone.

Nothing outside the file needs changing.


## B11 fix, 2026-12-07

MvVec3 union (f32 v[3] / struct Struct3f s) for the craft pos/prevPos members and the locals of updateIntroCrawlAudio; sound calls get .v (sndUpdateEmitter via (struct Unk3DVec *)). Object still matches.

## Data and bss

All data and bss defined. Fillers: D_menu_overlay_800D0118, D_menu_overlay_800D0368 (u8[8] each). Alias: gIntroCrawlListenerInvMtx = gIntroCrawlCameraSetup.invMtx. INCLUDE_RODATA removed: strVwing, strAwing, strXwing, strPlCraftsVwing, strPlCraftsAwing, strPlCraftsXwing (literals in the tables; selectPostCrawlCraft uses literals too). OBJECT MATCH.

## Aliases

- gIntroCrawlListenerInvMtx = gIntroCrawlCameraSetup.invMtx

## Naming wave 9 (2026-12-13)

Tag `UnkModelViewerSndCfg` is `IntroCrawlEchoConfig` and `gIntroCrawlSongConfig` is `gIntroCrawlEchoConfig`: the same
echo (delay line) config as `MenuEchoConfig` in `menu_screens.c`, read by `configureEchoDelayLine` in `main/8F970`.
