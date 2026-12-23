# menu_overlay/jfif_handling

## Legitimacy fixes

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass

### jfifReadTile (923 insns): new draft, score 88

The JPEG output stage: decode more MCU rows when the tile runs past the decoded band (zmemcpy of the kept rows,
`jfifDecodeMcuRow` loop), pick the range tables (`rangeLimit5` for mode 2, `rangeLimit` for mode 3, plus the
`adjust[]` offsets), then convert one `tileWidth x tileHeight` tile into `dst`: mode 4 packs 4-bit grey, mode 5
8-bit grey, mode 2 RGBA5551 (flag 8 = point-sampled chroma, flag 0x10 = 10/3/3 averaged chroma, flag 0x80 =
scaled by `height/scaleDivH`, `width/scaleDivW`), everything else 3-byte RGB with the 8/0x10 choice made per pixel.
No fork lead (INCLUDE_ASM there too). Arguments are `(JfifState *s, u8 *dst)`; callers in `format_text_elements` pass `void *`.

Draft state: same instruction count (923), same frame (0x48, `dst` lives in its home slot 0x4C, spill reg s6 with
slots 0x10/0x18 like the target), every block in the right order. What is left is register allocation:

- The six address temporaries of the averaging blocks get different local-alloc registers (target b0=v1 q0=a0
  b1=t0 q1=t1; mine b0=a0 q0=t1 b1=v1 q1=t0). Because q0 is computed before `p += dx`, it conflicts with `dx`, so
  `dx` (one function-level pseudo) takes t0 where the target has t1, in all three dither blocks. The same pattern
  in the generic branch leaves `cb`/`cr` in a2/t1 instead of t0/v1. Tried without change: pointer temps vs
  `cbp[p]` index loads (with and without u8 temps), all 70 interleavings of the cb/cr statements, all 720
  declaration orders of the u8 temps, block-local vs function-level `cb`/`cr`, `dx`/`dy`/`p`/`y` block-local.
- The generic preheader has `andi s8,s1` before `andi s4,s7` (target: hs first), a side effect of the tie-break
  below.

What decided the structure (in the order found):
- `cb`/`cr` in the point-sampled branches are single-assignment block temporaries (`u32 cb2 = ...`); as
  function-level variables (multi-set) the scheduler orders the Y/Cb/Cr loads differently.
- Averaging: separate statements (`cb = v0 * 10; cb += v1 * 3; ...`), `u32` so the `>> 4` is `srl`; a single
  expression folds `b1*3 + b2*3` into `(b1+b2)*3`. The six bytes go through `u8` locals: that adds RTL insns at
  loop time and pushes the 0x10 non-scaled inner loop over loop.c's hoisting threshold (between 113 and 117 real
  insns here), so the `hs` zero-extension is not hoisted there, as in the target.
- In the generic branch the Cb sum is accumulated in `cr` (`cr = b0*10; ...; cb = cr >> 4; cr = q0*10; ...;
  cr >>= 4;`). A separate temporary gives one more instruction; accumulating `cb` in place gives the wrong order.
- Dither: `if (c != 0 && c != max - 1) d = (c & 1) ? 1 : -1; else d = 0;` everywhere except `dx` in the scaled
  0x10 branch, which is `dx = 0; if (...) dx = ...;` (the other form gives a `beql`).
- 0x10 non-scaled: `y` before `p` (preheader multiply order); 0x10 scaled: `p` before `y`.
- `hs` vs the hoisted `(row >> vs) * w1` of the 0x10 non-scaled branch tie exactly in global-alloc priority
  (30/297 = 10/99). Swapping the operand order of one index expression (`(row >> vs) * w1 + (col >> hs)` in the
  generic point-sampled arm) lengthens `hs`'s life by one insn and breaks the tie the target's way: 122 -> 88.
  Every other way of adding one insn of `hs` lifetime changed the code.
- Permuter: one 15-minute run (-j 2) from score 88; nothing better than the base.

## Depth pass (2)

Both functions stay drafts. `loadJfifAsset` went from 12 to 5, and `jfifReadTile` from 88 to 25. The file is `OBJECT MATCH`.

`loadJfifAsset` (12 -> 5):
- `size` is the hoisted error code. `size = 11;` sits before the `do {`, and the default arm writes `*err = size`.
  That gives the target's s1/s2/s4 allocation. The default arm uses two identical arms, `if (size > (s32)s)`, to
  keep cross-jumping and cse from folding it away. A plain `*err = size` allocates differently, and a literal 11
  scores 20.
- The one remaining diff is scheduling: the target emits `li s1,11` after the jump-table `lui/addiu` and
  `lw v0,48(s0)`. Eight statement-order and loop-shape variants did not move it (`while`, `for` with ptr/done init,
  `size = 11` at the top of the loop).

`jfifReadTile` (88 -> 25):
- Dither blocks 1 and 2: `cb2 = ((v0 << 2) + v0) << 1;` (and the same for `cr2`) instead of `v0 * 10`. The
  accumulator's first set is then the shift expression itself, so sched1 no longer treats it as a "birthing" insn
  (one that gets top priority 0x7f000001 in the backward list scheduler). This moved the pre-schedule order, and
  local-alloc then gave the target registers (88 -> 54 -> 25 together with the next item).
- Block 2 also needs `{ u8 yy = ...[col + row * w0]; y = yy; }`. Without the extra RTL, loop.c counts 116 real
  insns in the inner loop and hoists the `hs` zero-extend (one more insn). With it the count is 117 and nothing is
  hoisted.
- Generic averaging is written `cr = v0 * 10 + v1 * 3 + v2 * 3; cb = cr >> 4;`, then the same for `cr` with
  `w0_ w1_ w2_`.
- Still different: `cb` is in t1 (target t0); the generic preheader has the `andi` for hs/vs in swapped order;
  the target loads b2 before b1 in the averaging (`lbu a1` at 0xce8/0xd1c); and the `addu` at 0xc60 has its
  operands swapped, a side effect of the earlier operand-swap tie-break.
- Tools (in `~/rs64_work/depth_jfif/`, not in the repo): a gcc 2.8.1 local-alloc simulator (`lsim2.py`, which
  reproduced a 75-block function's allocation exactly), a global-alloc order table (`gstat.py`) and a loop.c
  real-insn counter (`vloop.py`).

## Depth pass (3)

`loadJfifAsset` (score 5 -> MATCH, 180 insns): the build-check fork's shape matched on the first compile. It differs
from the old draft in three ways: the marker byte goes into its own `u8 m` (`if ((m = *s->ptr++) != 0xFF)`), the
default error is written as explicit `case 0xD9:`, `case 0xDD:`, `case 0xDC:` and `default:` arms, each doing
`*err = 0xB; goto out;`, and the 0xFE length is computed as `hi = ptr[0] << 8; len = (ptr[1] | hi) - 2;`. The hoisted
`size = 11` and the identical-arms default are gone.

`jfifReadTile` (still score 25, stopped early because the wave was paused): diagnosed from the
`.sched`/`.lreg` dumps of block 111 (the generic averaging arm).
- Reordering the six `u8` loads in the declaration makes no difference: all 36 b/q orders score 25. Combine places each
  load at its use.
- The local-alloc simulator (`~/rs64_work/depth_jfif/try.py`, `climb.py`) reproduces our allocation exactly. It
  finds a sched1 order that gives the target's local registers (v0 for the b1 byte, a0 for b1*3, a1 for the b2 byte;
  sched2 then hoists the b2 load as in the target): `2013` (b2 address) before `2032` (b0 load), `2042` before
  `2038`, `2070` before `2064`.
- For `cb` (pseudo 99, global) to get t0, the q0 address (801) must also die before `cb >>= 4`: the q0 load `2058`
  has to come before `2056` in the sched1 order. Then 801 and 802 tie in priority (3000 each), and the tie gives them
  a3 and t0, the wrong way round. The next step is to find C that gives sched1 this order (for example the b2
  address before the b0 load, and the q loads before the cb shift). `climb2.py` in `~/rs64_work/depth_jfif2/` adds the
  2058<2056 constraint but has not been run yet (its arguments still need fixing).

## Depth pass (4)

`jfifReadTile` (score 25 -> MATCH, 923 insns), no permuter. Two changes, both found from the dumps and
a 0.6 s scratch compile loop (`~/rs64_work/depth16_jfif/`: `xcheck.py` scores a scratch copy against build/ref,
`var.py` runs a list of text edits, `blk.py` prints one block's sched1 order with the hard regs from `.greg`).

- Generic averaging arm (25 -> 3): the third sample is read in its own block after the first two terms are summed,
  `cr = v0 * 10 + v1 * 3; { u8 v2 = cbp[p]; cr += v2 * 3; } cb = cr >> 4;`, and the same for Cr. The `b2`/`q2`
  pointer locals are gone. This moves the b2 address insn after the `b1 * 3` insns in the chain (sched1 keeps
  original order between "birthing" insns), which stretches the `b1 * 3` quantity by one insn. Its local-alloc
  priority then ties with the `*b1` byte's and the lower quantity number wins: `*b1` gets v0, `b1 * 3` a0, the b2
  byte a1, and sched2 then hoists the b2 load as in the target. The q0 address also dies before `cb = cr >> 4`, so
  global-alloc gives `cb` t0. About 60 other forms of the sums (shift forms, temporaries, accumulators, index
  forms, u8/u16/u32/s32 locals, inline pointers) all stayed at 25 or got worse; the local-alloc simulator from
  depth pass 3 (`lsim2.py`, `climb2.py`) showed the needed shape: any insn inside the `b1 * 3` live range.
- The hs tie (3 -> 0): `hs` (pseudo 92, 10 refs / 297 insns) and the 0x10 non-scaled row product that loop.c hoists
  (5 / 99) tie exactly in global-alloc priority, and the first one allocated is the one spilled. The loop.c pseudo
  always has the higher number, so `hs` lost. Writing the row product through a function-level `s32 rowoff`
  declared before `hs` (`rowoff = (row >> vs) * w1; p = (col >> hs) + rowoff;` inside the inner loop, still hoisted
  by loop.c) gives it a lower pseudo number, so it wins the tie and is spilled, as in the target. Declared after
  `vs` it scores 37; assigned before the `y` load it adds an insn. The operand swap `(row >> vs) * w1 + (col >> hs)`
  from depth pass 1 is gone with it, and so is the `{ u8 yy = ...; y = yy; }` loop-threshold padding in the 0x10
  non-scaled loop (no longer needed).
