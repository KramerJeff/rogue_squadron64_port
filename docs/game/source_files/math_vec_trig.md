# src/main/math_vec_trig.c

## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check` (b470215). Compiled as the Makefile pins it
(gcc 2.7.2 -O2 -ffast-math). `check_func.py` ends in `OBJECT MATCH`. `sqrtfAsm` moved to the top of the file.

### The sqrt form

Their file uses a non-volatile `__asm__("sqrt.s %0, %1" ...)` macro (`SQRTF_PURE`), which the quality bar does not
allow. As an experiment only (not kept), their code with `volatile` removed from our helper matched
`asinfApprox`, `normalize_vector` (returning `f32`), `convertMat3x4ToQuat` and `slerpQuaternions`, and left
`quatFromAxisAngleSafe` at score 5. So the original was probably a non-volatile inline sqrt. With the allowed
volatile helper, nothing moves across the asm, so the C has to compute the later values before the call.
Plain `sqrtf` (a builtin here) is scheduled as a long-latency instruction and was worse in the cases tried
(`asinfApprox`, `normalize_vector`, `slerpQuaternions`; about equal on the other two).

If the owner allows a non-volatile variant (for example `sqrtfAsmPure`), `normalize_vector` and
`convertMat3x4ToQuat` should match straight away with their bodies.

### Matched

- `asinfApprox`: their body with `sqrtfAsm`; two extra temporaries removed. `x` is assigned only under `!mid`
  and read only under the same test, so it is never read unset. `a & b` and `c & d` are deliberate non-short-circuit
  tests.
- `slerpQuaternions`: with the volatile helper, the first sinf angle must be computed before the sqrt and held in
  its own `f64` local (`angleA`). An `f32` local left one `cvt.s.d` out of place (score 4), and reusing
  `var_fa0` scored 8.

### Drafts (all better than the old ones)

- `normalize_vector`: 8 (old 13). Divide order is x, z, y. Only `$f2`/`$f4` are swapped. Returning `f32` scores 7,
  but then the draft conflicts with the header's `void`, so the draft stays `void`. Tried: separate quotient
  temporaries, pre-loaded x/y/z, summed temporary, comma expression, plain `sqrtf` (23).
- `quatFromAxisAngleSafe`: 17 (old 18). The target runs `c.eq.s` for `half != 0` above `add.s`/`sqrt.s`, and
  branches after them. Storing the flag before the call creates the branch too early (25-33). Plain `sqrtf` gave 18.
- `convertMat3x4ToQuat`: 2 (old 122). Needed two separate 0.5f locals (a block-scoped one in the first branch),
  each set before its sqrt; one shared local or literals score 11-28. What is left: `addu v1,t0,a0` (`&rj[k]`) and
  `addu v0,t1,t4` (`&q[i]`) are in the opposite order. Tried: explicit address forms for `q[i]`, a pointer to
  `rj[k]`, temporaries for the product or difference, `do { } while (0)`, moving `q = arg1 + 1`, and a plain
  2D-index version (much worse).

### Header

`normalize_vector` very likely returns `f32` (the length stays in `$f0`; their version and our
`src/main/debris_npcs.c` both treat it as `f32`). `include/main/math_vec_trig.h` says `void`. Change it only when the function
is matched, and re-check the callers.

### Not attempted

`mat3x3InverseInto` is tier C (register pins and a barrier); the old draft is untouched.
`isSphereInViewFrustum` is tier B.

## Legitimacy fixes

`normalize_vector` is declared `f32` (it leaves the magnitude in f0); the NON_MATCHING draft returns it. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass

All three assigned functions stay drafts. Two of them are blocked by the volatile `sqrtfAsm` rule.

### convertMat3x4ToQuat: score 2, unchanged (blocked: needs a non-volatile sqrt)

- What still differs: after the second `sqrt.s`, the target computes `addu v1,t0,a0` (`&rj[k]`) before `addu v0,t1,t4` (`&q[i]`).
  The volatile asm is a full scheduling barrier, so both `addu` come after it in source order.
- With builtin `sqrtf` in the second branch, the `addu` pair comes out in the target order. But then `sqrt.s` is
  scheduled above the 0.5f load, and the registers change (score 17; 27 with `sqrtf` in both branches). Together
  with the earlier finding that the body matches with a non-volatile asm, this says the original sqrt was a
  non-volatile asm.
- Tried, all worse: a block-scoped `f32 *rjk = &rj[k]` after the sqrt (52), `(-rj[k] + rk[j])` (54), computing
  `half / s` before the `q[i]` store through a temporary (12).
- Permuter: one 900 s run, about 5850 iterations, nothing better than the base.

### quatFromAxisAngleSafe: score 17 -> 15 (blocked: needs a non-volatile sqrt)

- In the target, `c.eq.s` for `half` and `li v0,1` come before `sqrt.s`, and the `bc1tl` comes after it. In the
  compiler's own `.s` output, reorg did not choose `sqrt.s` for the delay slot and used the likely form with
  `move v0,zero` instead. A builtin `sqrt.s` is a delay-slot candidate: our compile puts it in the `bc1f` slot,
  and modern-asn64 then moves it out and leaves a `nop`. So the original sqrt was an asm that reorg will not
  move. The volatile helper cannot let the compare move above it (score 17), so it cannot match.
- The new best (15) uses builtin `sqrtf`. A dead store `len = sqrtf(sum);` comes before the condition, and
  `sqrtf(sum)` is used again in the condition and the division. CSE reuses the first `sqrt.s`, so it lands in the
  first block and writes `$f22` directly, without the extra `mov.s`. What is left is the `bc1f`+`nop` versus
  `bc1tl` delay slot.
- Plain `len = sqrtf(...)` gives 18: CSE puts the temporary into the compare, so `len` needs its own register and
  a `mov.s`. Splitting the sum out gives 19, and `sqrtf(sum)` only inside the condition gives 25.

### isSphereInViewFrustum: new draft, 374 insns, score 54

- Local struct `NpcViewParams`: s32 `unk10` and `unk14`, f32 `unk20` (FOV in degrees), `unk24` (near clamp),
  `unk28` (far), `Mat4x3 unk2C`.
- Externs: `gCachedFovDegrees` (cached FOV), `gCachedFovCotangent` (cached cot), `Vec3f gUnitDiagonalVec3`,
  `gScreenWidth` and `8011A844` as u32 (they convert through double with the 2^32 fix-up), and
  `gViewAspectScale` f32.
- Rodata: the C version emits `1.0f` itself, so the `INCLUDE_RODATA(D_main_80000984)` line goes. The two
  padding words after it (0x3A20496C, 0x6C656761) become `const u32 rodata_pad_1D000[]` at the end of the file.
  With that, `.rodata` matches.
- What moved the score (157 -> 54):
  - `r` is the parameter reused (`r *= sqrtf(...)`).
  - `arg0` is used through a cast macro rather than a local copy, which fixes the prologue.
  - The FOV/cot cache goes through `f32 *cache = &gCachedFovDegrees`, so the address is held in `v0` and the store
    goes into the likely slot. It is written `if (== cache) {...} else {...}`, and the same macro is used in both
    branches.
  - The cos and sin angle reuses `s`, which stops `y` and `p[2]` sharing `$f20` with `s`.
  - The ±1 literals are assigned to `d` and `c` first, after the aspect expression, then `d -= y; c -= y;`.
  - Branch B returns through `if (A & B) return C & D; return 0;`.
  - In branch B, `x = p[0];` is loaded before the aspect expression and `x *= s;` comes after it (56 -> 54).
- What still differs:
  - Branch A: `a` and `b` have their registers swapped (`$f0`/`$f2`), which costs two missing `nop`s after the
    `mul.s` tails.
  - Branch B: the scheduling of the `x` multiply and the `unk10 / unk14` divide.
- Tried on the `a`/`b` swap, none better: declaration order, putting the product into `b` instead of `a`, a
  separate `aspect`, and `b -= x` after the `a < 0` block (85).
- Permuter: one 900 s run from the score-56 version, about 3200 iterations. Its best candidate (permuter score
  1055 -> 845) was the early `p[0]` load that is already in the draft. Nothing else.
- Enabling the draft: delete `INCLUDE_RODATA(... D_main_80000984)` and add the `rodata_pad_1D000` array at the end
  of the file (the draft comment says the same). The struct, the externs and the `COT_SCALE` macro stay outside
  the `#if 0`. `npc` is a function-local `#define` of `((NpcViewParams *)arg0)`, with an `#undef` at the end of
  the function.
- Nothing needs changing outside this file.

## Depth pass 2 (2026-12-03)

### isSphereInViewFrustum: score 54 -> 18; OBJECT MATCH with a one-line modern-asn64 fix

- Ported the build-check fork's version (`TvCam` -> `NpcViewParams`, `__asm__` bss aliases -> the real
  `D_main_bss_*` externs, its non-volatile `SQRTF_PURE` -> builtin `sqrtf`, which is `sqrt.s` here under
  `-ffast-math`). First compile: 25. Keeping the parameters `void *` (header prototype) and reaching the struct through
  `#define cam ((NpcViewParams *)arg0)`, with `mat` the parameter itself, fixed the prologue: 18. The fork's unused
  `dxp` local was removed (no change).
- Everything that is left is two missing `nop`s: the target has `mul.s $f0,$f0,$f0; nop; mul.s $f2,$f6,$f6; j; nop`
  at 0x2EC and 0x350. cc1n64 emits `mul.s $f0,$f0,$f0` then `j $L142` with `mul.s $f2,$f6,$f6` in the noreorder
  delay slot. `tools/modern-asn64.py` moves the delay-slot `mul.s` in front of the branch but does not add the mulmul
  `nop` against the `mul.s` before it. The whole linked ROM has **no** pair of adjacent `mul.s`/`mul.d` (objdump of
  `build/tyler.elf`; 313 `mul nop mul` triples), so the real asn64 does insert it.
- Fix (scratch copy tested): in `modern-asn64.py`, remember the previous instruction's `prev_fmul` across the
  branch and prepend a `nop` when the moved delay-slot multiply follows a cop1 multiply:
  ```python
  prev_fmul: bool = False
  branch_prev_fmul: bool = False          # new: fmul status of the insn before the current branch
  ...
  elif identifier in ["mul.s", "mul.d"]:
      if delay_slot and not is_reorder and mfhilo_delay_count <= 0:
          preprocessed.insert(len(preprocessed) - 1, ("\tnop\n" if branch_prev_fmul else "") + line)
          line = "\tnop\n"
  ...
      branch_prev_fmul = prev_fmul            # new, just before `prev_mul = new_prev_mul`
      prev_mul = new_prev_mul
      prev_fmul = new_prev_fmul
  ```
  With it, `check_func.py` (patched copy) gives `isSphereInViewFrustum MATCH` and `OBJECT MATCH` for the
  file, `test_modern_asn64.py` passes (12 tests), and every other `src/**/*.c` still gives `OBJECT MATCH` under the
  patched assembler (159 files; only `cutscene_player` and `font_and_player_anim` failed, both mid-edit by other workers and failing with the
  stock tool too). Suggested test: `"\t.set\tnoreorder\n\tmul.s\t$f0,$f0,$f0\n\tj\tL\n\tmul.s\t$f2,$f6,$f6\n"` ->
  `["mul.s $f0,$f0,$f0", "nop", "mul.s $f2,$f6,$f6", "j L", "nop"]`.
- To enable after the fix: replace the `INCLUDE_ASM` line with the draft, delete
  `INCLUDE_RODATA("asm/nonmatchings/main/math_vec_trig", D_main_80000984);` (the C emits `1.0f` itself) and add the two
  rodata padding words at the end of the file:
  `__asm__(".section .rodata\n.word 0x3A20496C\n.word 0x6C656761\n.section .text");`
  (verified: `.rodata` bytes identical). Then full build and hash.
- The old `COT_SCALE` macro is gone (only the old draft used it); the struct and externs stay above the draft.

## Owner decisions (2026-12-04)

The owner approved a non-volatile `sqrt.s` helper, `sqrtfAsmMovable`, next to the volatile `sqrtfAsm`. Three drafts
now match with it:
- `convertMat3x4ToQuat` (was score 2) and `quatFromAxisAngleSafe` (was 15, its `sqrtf` calls now use the helper).
- `normalize_vector` (was 7) with the divides back in v[0], v[1], v[2] order. The reversed order only suited the
  volatile barrier.

Only `mat3x3InverseInto` is left in assembly.

## Last-four pass (2026-12-06): mat3x3InverseInto

### mat3x3InverseInto (132): UNCHANGED in assembly, draft now score 12 in the standard shape

The old `#if 0 ... #else INCLUDE_ASM #endif` block is now the usual `INCLUDE_ASM` line plus a `NON_MATCHING` draft, so
`depth_queue.py` sees it. The draft writes the negation as its own statement (`t = a - b; t = -t;`), which leaves
the code one `neg.s` short and gives score 12. The old `-(a - b)` form scored 25.

What blocks it:

- **Without `-ffast-math`, gcc 2.7.2 `-O2` matches this function exactly** (`check_func.py --try-compilers`). With
  `-ffast-math`, `-(a - b)` turns into `b - a`: at tree level for the one-expression form, and in `combine`
  (`simplify_rtx` NEG of MINUS) when the negation is a separate statement. `t = 0.0f - t`, `t * -1.0f` and
  `-1.0f * t` fold the same way.
- The file does need `-ffast-math`: without it, 10 other functions differ. `vec3Length` gets the `sqrtf` NaN-check call
  and `quatFromAxisAngle` stops folding `x * c / d`. The text address `0x...774` is not 16-aligned, so
  `mat3x3InverseInto` cannot be the start of a separate source file either.
- `combine` keeps the `neg` if one input of the subtraction is written again between the subtraction and the
  negation (`use_crosses_set_p`). Reusing the variable that holds `ft3 * fv0` for `arg1[0][2]` does that, and
  the target's registers agree: both values are in `$f0`. That is how the build-check fork gets the `neg`, with
  `register asm` pins and an `asm` barrier added. In plain C the reuse makes that product's register set twice,
  so sched1 no longer treats the product as a "birthing" insn: `adjust_priority` raises only insns whose
  `birthing_insn_p` is true, and that needs `reg_n_sets == 1`. The product then moves to the top of the block
  (score 70 with a separate `q` variable, 67 reusing `temp_fv0`).
- An identical-arms branch around the negation is a block boundary `combine` respects, but it also splits the
  scheduling region (score 38, and it would need the owner's approval anyway). A `do { } while (0)` around either
  statement scores 31-34.
- A permuter run of 15 minutes on the `q`-reuse version is logged in the decomp repository's `docs/HISTORY.md` for this pass.

Lesson for the brief: under gcc 2.7.2 `-ffast-math`, a source `neg.s` that feeds on a `sub.s` survives only if
`combine` cannot substitute the subtraction. Check `--try-compilers` first: a function that matches only without
`-ffast-math` in a `-ffast-math` file is blocked by that fold, not by the shape of its C.

## mat3x3InverseInto: MATCHED, and the file no longer uses -ffast-math (2026-12-12)

**The file is `OBJECT MATCH` with all 32 functions in C and no trick.** The `Makefile` line
`build/src/main/math_vec_trig.s: CFLAGS += -ffast-math` is gone; the file is plain gcc 2.7.2 `-O2`.

- The open MusyX decomp (AxioDL/musyx, `snd_math.c`) has this routine as `salInvertMatrix`, with
  `b = -(in->m[1][0] * in->m[2][2] - in->m[2][0] * in->m[1][2]);`. That is the old one-expression draft, which matches
  only without `-ffast-math`.
- A three-file split (13 matrix functions without the flag) was checked and rejected: `.text` has no padding at
  0x8001C774 or 0x8001CF2C, `.rodata` has none at +0xA4 either, and the jump table at +0xA8 is 8-aligned only as
  part of one section. It was one source file.
- So the ten functions that "needed" `-ffast-math` had to differ in source. They did, in two ways only:
  - `sqrtf(x)` (3 calls: `atan2Approx`, `vec3Length`, `isSphereInViewFrustum`) is now `sqrtfAsmMovable(x)`, like the
    file's other square roots. Without the flag `sqrtf` adds the NaN check and a call.
  - `DEGREE_TO_RADIAN_F(degrees) / 2.0f` (3 uses: `quatFromCardinalAxis`, `quatFromAxisAngle`) is now
    `degrees * (M_DTOR_F / 2.0f)`. The flag had been folding the division into the constant.
  The other seven differed only through shifted `.rodata` offsets.
- Verified: `check_func.py` 32 matched, `OBJECT MATCH`; full build hash; `check_all.sh` 157 files, 0 failing.

## Data and bss

Defined in `.data` (`38440.data.s`): `quatNextAxis` (`u8[4]`), `gCachedFovDegrees`, `gCachedFovCotangent` (zero floats stay in `.data`),
`gUnitDiagonalVec3` (0.57735026f x3). Filler: `D_main_80037858` (`u32[2]`, 0xCB460483 0x4A062814, the non-zero bytes after `gUnitDiagonalVec3`).
The local extern of `quatNextAxis` was removed. No aliases. No INCLUDE_RODATA removed.
