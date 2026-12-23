# main/level_config, main/080E0, main/controller_input (worker b6b8b0)

## level_config.c
- transformObjectColliderCenter, intersectSegmentWithObjectSphere, decrypt_ns_hmt: hand-written assembly, not compiler
  output (saves/uses `$fs0-$fs3` via mfc1/mtc1 as scratch, t-registers only, no frame, the first calls the second
  with `jal` and shares its register state, `j` to an address literal). Not attempted.
- applyLevelScreenAndCameraSettings (96): draft, score 27. Struct fields map onto `gBootConfig` (game_config.h):
  0x30=unk2C.unk04, 0x34=unk2C.unk08, 0x38=unk2C.unk0C, 0x44=unk2C.unk18, 0x28=unk1C.unk0C, 0x12/0x14/0x16=unk10.unk2/4/6,
  0x3C/0x3E=unk2C.unk10/12. Everything but the `D_main_bss_80130B63 != 0` block matches: the target loads the
  gBootConfig address fresh after the B63 test (v0) and keeps constant 0x4B000 in a1; ours reuses a1 for the address.
  Tried: local cfg pointer, inline helper taking `&gBootConfig`, statement orders, `||` form (worse).
  Needs a local `extern u8 D_main_bss_80130B63;` (no header declares it).

## 080E0.c
Both functions are hand-written (`trunc.w.s $f4` + `mfc1` in the jr delay slot; `dsll32/ddivu`), not compiler
output. `return (s32)f;` under every compiler in `--try-compilers` gives `$f0` and no delay-slot fill (score 3).
File left untouched; no Makefile pin is meaningful. They can only be matched as asm.

## controller_input.c
setNewAndPreviousButtonsPressed (29): draft score 13. Target frame is 0x28 (8 spare bytes), reproduced with an
unused `u32 why[2]` local (the old draft's `why`), but gPrevious/gNew base pointers get s1/s0 where target has s0/s1.
Variants with a `u32 old` temp fix the registers but drop the first store to gNew (cse), so don't match.

## Permuter pass (2026-11-29)

- `applyLevelScreenAndCameraSettings`: MATCH. The seeded permuter run reported score 0, but its candidate only set
  `unk10.unk6 = 0x10` on the `else` path. That is a behaviour change, and check_func showed the one jump target it
  moved (the permuter does not score jump targets). Writing the store at the end of both branches keeps the
  draft's behaviour and matches: jump.c merges the two copies into the target's shared block, and gcc no longer
  hoists `&gBootConfig` above the `unk23` test. The candidate's level-entry pointer and its swap of the `unk08` /
  `unk0C` stores are kept.

## Owner decision (2026-12-04)

`transformObjectColliderCenter`, `intersectSegmentWithObjectSphere` and `decrypt_ns_hmt` are now the `hasm` segment
`main/6B8B0_hasm` (ROM 0x6B8B0). The C file keeps the name `main/level_config` but now starts at 0x6BC00
(`applyLevelScreenAndCameraSettings`). `main/080E0` (`__udivdi3`, `floatToInt`) became a `hasm` segment in the same
change.
