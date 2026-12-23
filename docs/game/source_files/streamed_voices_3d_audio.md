# main/streamed_voices_3d_audio

## Port from build-check

Matched under the file's setting (gcc 2.7.2 -O2): `sndStreamAlloc`, `SetFXParameters`,
`sndAddEmitterEx`. `CalcEmitter` is tier B and was not attempted.

- `sndStreamAlloc`: the target reaches the `streamInfo` fields through the separate symbols
  `streamInfoUpdateFunction`..`A34`, so they have one-field view externs. `musyxInitVoiceFromSample` is called through a
  cast to an `s32` first parameter (its definition in musyx_synth takes `u8`, which adds an `andi`). New local type:
  `struct UnkStreamedSample` (0x1C bytes).
- `SetFXParameters`: needed two `static inline` clamp helpers (their version). The unused `extern f32 D_main_8003DE90`..
  `DEB8` lines were removed; the compiler now emits those literals.
- `sndAddEmitterEx`: same shape as `sndAddEmitter`. `key = arg7` alone leaves one extra `andi`
  (score 1); a `u16` key scored 30. Copying through a second `s32` (`group`) matches.
- The file-level rodata asm blocks already in the file were left alone.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Audit fixes, 2026-11-29

U4 (`s3dHandle`: `mix[]` filled only under `unk8 & 0x20001`, `mix[0]` read on other paths): not a bug in
practice, code unchanged apart from a comment. The matching C is the original's logic. Nodes enter
`s3dEmitterRoot` only through `sndAddEmitter` / `sndAddEmitterEx` with a non-NULL node, which also
set `0x30000`. Every such caller (all C callers, and every asm caller with a non-NULL `$a0`) passes flags `7` or
`0xF`, so bit 0 is always set, and nothing clears it while the node is listed (removal masks with `(u16)`, which
keeps it). The `0x20001` test is therefore always true here. Object match.

## Depth pass (wave 16)

`CalcEmitter` (223 insns): MATCHED. Ported from the build-check fork's `csImpl` (same position in the
file, aliased to this name there). Port changes: the `__asm__` alias became the real name; the fork's
`CsSrc`/`CsLis` byte-offset structs map onto this file's `struct Unk3DAudioNode` and `struct Unk3DListener`
(`unk24`..`unk30` and `unk78`..`unk84`, `unk48` is the matrix); `*(s32 *)vol = 0` became `*vol = 0.0f` (still
`sw zero`). Both struct definitions and the `s3dListenerRoot` extern moved above the function, which now
precedes them in the file; no code change from that.

- First compile scored 6: `s4`/`s5` swapped between the `front` stack argument and `panX` (`a3`). The fork's copy of
  the last parameter into a local (`f32 *front = frontArg;`) fixes it: the copy is a separate pseudo created
  later, which lowers its priority. Matched with that.
- The four rodata literals (1.0f, 1/60, 1.0f, -1.0f) come out in place from the C; no `INCLUDE_RODATA` to remove.
- `sqrtf_recomp` is a real call here (not `sqrt.s`), so no helper was needed.

File: 25 functions in C, only `fake_func_80099C4C` left as asm. OBJECT MATCH.

## Phase 4 trick cleanup, 2026-12-06

- The seven `__asm__` `.rodata` blocks (`D_main_8003DEC0`, `DEC4`, `DECC`, `DED0` = 127.0f; `DED4` = 0.08f,
  `DED8` = 0.15f, `DEDC` = 0.3f) and their externs are gone; each use is the literal in its own function. gcc 2.7.2
  emits each function's constants at its end, so the order is unchanged. OBJECT MATCH.
- `s3dHandle`: `*(volatile s32 *)&node->unk34 != -1` is now a plain `node->unk34 != -1`. Without the
  volatile, `node->unk34 = call(); if (node->unk34 == -1)` let gcc thread the "known != -1" edge past the later
  re-test (two branch targets off, score 2). Storing the call result in a local first
  (`s32 handle = ...; node->unk34 = handle; if (handle == -1)`, in both arms) keeps the target's re-test and matches.
- `gS3dEmitterFadeLimit` (1.0f plus padding) stays an `INCLUDE_RODATA` read through an extern; it was not in this pass.

## Data and bss

Defined (801499F0 0x9030-0x9A30), in target order: `streamInfo[32]`, `tmp_em`, `startGroup[32]`, `startGroupNum`, `startListNum[32]`, `startListNumnum`, `runList[32]`, `runListNum`, `s3dEmitterRoot`, `s3dListenerRoot`, `gS3dEmitterCount`. The target objects are 16-aligned where the tool aligns to 8, so fillers: `D_main_bss_80152D64`, `D_main_bss_80152D68`, `D_main_bss_80152D6C` (u32, after `tmp_em`), `D_main_bss_80152EF1` (u8), `D_main_bss_80152EF2` (u16), `D_main_bss_80152EF4`, `D_main_bss_80152EF8`, `D_main_bss_80152EFC` (u32), `D_main_bss_80153281` (u8), `D_main_bss_80153282` (u16), `D_main_bss_80153284`, `D_main_bss_80153288`, `D_main_bss_8015328C` (u32). A one-field wrapper struct for the counters did not match (the counter is then reached by address, not `lui`/`lbu`). The RunList/StartList/StartGroup structs moved up.

## Aliases

- `streamInfoUpdateFunction`, `streamInfoBuffer`, `streamInfoSize`, `streamInfoLast`, `streamInfoUser` = `streamInfo[0].updateFunction/buffer/size/last/user`
- `D_main_bss_80152D74`, `D_main_bss_80152D78` = `startGroup[0].list`/`.running`/`startGroup[1].id` area (fields of `startGroup`)
- `D_main_bss_80152F04..80152F18`, `D_main_bss_80152F18` = fields of `startListNum[]`
- `D_main_bss_80153294`, `D_main_bss_80153298` = fields of `runList[]`

check_func: OBJECT MATCH.
