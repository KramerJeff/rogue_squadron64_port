# mission_overlay/npc_wingman.c

## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. All 11 tier A functions
match with the file's default compiler (gcc 2.8.1 -O2); the file is `OBJECT MATCH`.

Matched: `npcTieVariantResetState`, `initWingmanFireCallback`, `npcWingmanResetState`,
`npcWingmanUpdateWingsAndAudio`, `npcWingmanState0`, `npcTieVariantUpdateCrash`,
`npcTieVariantTickAttachmentEffect`, `npcWingmanSpawnBurstEffects`, `npcWingmanPlaySpeech`,
`npcWingmanUpdate`, `npcTieVariantUpdate`.

What it took:
- Most needed no change beyond using our prototypes. Local structs (`TieVec3`, `TieSlotMsg`, `WingSpeech`,
  `WbCtx`, `WmObj`, `WmSpawn`, `TvVec`, `TvMsg`, `TvObj`) are copied from their file; offsets elsewhere are raw.
- `npcWingmanUpdateCrash` (still asm) needs a full prototype `(void *, f32)`; unprototyped, the float is
  promoted to double.
- Their `FABSF` / `FABSF_VAL` macros are replaced by `fabsfAsm`.
- Removed a type-punned `*(s32 *)&v[0] = 0` (now `v[0] = 0.0f`).
- `npcWingmanState0` still uses `extern` strings: `D_..._800A781C/7820/7824` are shared with
  `npcWingmanState1` (asm) and the State2-6 code, so their `INCLUDE_RODATA` lines stay.
- Deleted the `INCLUDE_RODATA` lines for 800A7C0C..800A7CF8 (now emitted by `npcTieVariantUpdate`) and for
  800A7D00; the three words after the final `15.0f` are `const u32 D_mission_overlay_800A7D04[]`.

Matching artifacts (all defined behaviour):
- `npcWingmanPlaySpeech`, `npcTieVariantTickAttachmentEffect`: `0.0f` held in a local `zero`.
- `npcWingmanUpdate`: `(u16)act != 1 ? (s32)rec : 0` is always 0 inside `case 1`.
- `npcTieVariantTickAttachmentEffect`: the counter pointer is `index * 4 + (s32)base` with `base` in its own
  local. `&arr[i]` and `i + base` both differ.
- `npcWingmanState0`, `npcWingmanUpdate`, `npcTieVariantUpdate`: `goto` layout, including a jump into an
  `else` branch (`snd4`) and into an `if` block (`destroy`).

Not attempted (tier B/C): `npcWingmanStateEffectShared`, `npcWingmanState1`, `npcWingmanUpdateCrash`,
`npcTieVariantTickEffects`, `npcTieVariantHandleDestruction`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`sndAddEmitter` is declared as defined in `main/streamed_voices_3d_audio.c` (header, or a matching local prototype where `main/streamed_voices_3d_audio.h` clashes with this file's `sndRemoveEmitter`); arguments are cast. `rs_free` comes from `main/main_heap.h`. Object match.

## Depth pass

All five remaining functions match; the file is `OBJECT MATCH` with 22/22 functions in C (default gcc 2.8.1 -O2).

- `npcWingmanState1` (125): takes `(void *, s32)`; the second argument gates
  `setActorGunBarrelDelay(obj, 1/30, 0)`. Needed `u8 st` reused for the effect result (s32 gave an extra
  `andi`), the switch written `case 0: default:` first, then `case 1`, then `case 4` (the explicit `case 0` gives the
  target's `st < 2` range test). Local prototype at the top changed to `(void *, s32)`.
- `npcWingmanStateEffectShared` (163): signature `u8 (u8 *npc, u8 *buf, f32 unused, s32 mode)`. `mode` as s32 removes
  re-masking; the message struct `WsMsg` is 0x20 bytes (frame size). A `void *` parameter copied into `u8 *` put the
  `s0` move after `s1`; a `u8 *` parameter fixes it. Callers State2-6 now cast `(u8 *)ctx`. Default/0/1 case returns
  early; cases 2/3/5 share the trailing sound call, case 4 has its own.
- `npcTieVariantTickEffects` (230): `(void *, s32)`, same `WsMsg`. Cases 0/2/3 and 4 write the texture lookup in
  both arms of the `arg1 == 0` test (literal name, idx 0/1); case 1 writes both lookups in both arms too. With a
  shared `name` variable the target's `lui s0 / addiu s0,s0` (a la-style load) can not be produced: the variable is
  global to the function so its HIGH temp lands in `v0`, and the address of the second texture gets CSE'd into an
  extra saved register. Duplicating the lookups lets the compiler cross-jump the tails exactly like the target.
  An inline helper holding the two lookups matched too. The permuter (one 900 s run) only reached a wrong-semantics
  candidate (it dropped the second texture).
- `npcWingmanUpdateCrash` (351): parameter must be `u8 *s` (a `void *` parameter plus local copy moved one `lui` in
  the prologue). The angle clamps are ternaries in the call argument, `quatFromAxisAngleSafe(q3, axis, ang > 0.6f ?
  0.6f : ang)`; an if/else or `a = ang; if (a > ..)` gives a `bc1tl` with the move in the delay slot. The terrain
  height reuses `ang`. `up` is a local `{0, 1, 0}` initializer, so `INCLUDE_RODATA D_mission_overlay_800A7954` is
  deleted. The second arm reads the terrain normal at `terr[3]` (sp+0x44) of the `sampleTerrainHeightAtWorldXz` output.
- `npcTieVariantHandleDestruction` (353): signature `(u8 *s, u16 a, u16 b, s32 c)` (`c` compared unmasked, `a`/`b`
  masked). Switch is `case 0`, `case 1`, `case 2: default:`; the case-0 debris loop reuses `mode` (known 0) as the
  counter, which is what keeps the constant 1 in `s3`. `fabsfAsm` for the three `abs.s`.

Local prototypes fixed in the file: `sampleTerrainHeightAtWorldXz` now `(f32, f32, void *, f32 *)` as defined in
`main/terrain_sampling.c` (was `s32` last argument), and local `vec3Cross` / `orthonormalizeFrame` prototypes added (their
headers `main/192E0.h`, `main/matrix_frame_math.h` are not included). `gHomingShotMaxSpeed`, `gWingmanShotScales`,
`gTieVariantShotScale` declared `extern` locally.

Nothing needed outside the file.

## Vec3f cleanup, 2026-12-06

TvVec became struct { f32 v[3]; }; sp28.v uses rewritten; 2 region warnings fixed. All functions still match.

## B11 fix, 2026-12-07

`WmObj` and `TvObj` now start with `union PlayerFrame frame; /* 0x00 */` (from `include/player.h`) in place of
`x, y, z`, the 0x18 pad and `vel[3]`; later offsets are unchanged. Every whole-object pass became a member pass:
`frame.m` for `setFrameFromEulerAngles` / `buildMat34FromFrame` / `buildMat34FromFrameScaled3`; `frame.v.pos` for
`submitMeshInstanceIfVisible`, `isNpcWithinActiveReferenceRange`, `spawnExplosionSprite`, `spawnTerrainPointLight`,
`spawnWaterSprayDebrisAndBurst`; `(struct MovingPoint *)&o->frame` for `checkDatTriggerZoneCrossings`;
`(struct BankingBasis *)&o->frame` for `updateCraftShadow`; `(struct SndFVector *)` / `(struct Unk3DVec *)` /
`(struct UnkVec3 *)` casts of `frame.v.pos` / `frame.v.vel` for the sound and effect calls.

The `u8 *npc` / `u8 *tie` helpers (signatures kept, and they precede the typedefs) now name the frame through
`((union PlayerFrame *)npc)->v.pos/fwd/up/vel` / `->m` wherever they passed the object or `npc + 0xC/0x18/0x24` as a
vector or frame. Raw scalar reads (`TF(0)`, `*(f32 *)(npc + 0x24)`) were left. All functions still match
(`OBJECT MATCH`). Remaining clang warnings in the file are other issues (mesh `+ 0x28` matrices, `u8[48]` texture
buffers, `NpcContext` / `SndEmitter` views).

## Data and bss

Defined in C: gWingmanShotScales (f32[8][3]), gWingmanShotSpeeds, gTieVariantLodDistances (f32[2]; the one use got a (u8 *) cast), gTieVariantShotScale, pad D_mission_overlay_8010A944 (u32[3]). No aliases, no INCLUDE_RODATA removed (the attach strings are not in the data). check_func: OBJECT MATCH.
