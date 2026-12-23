# main/controller_input

No breadth report existed for this file; this one starts with the depth pass.

## Depth pass

Final state: `OBJECT MATCH` (11 matched in C, 2 still in assembly). Nothing outside the file needs to change.

### setNewAndPreviousButtonsPressed (29) - IMPROVED, score 13 -> 6

Worked from `cc1n64 -dsLtjflgcSR` dumps of a standalone test file (scripts in `~/rs64_work/depth_7A8E0/`).

What decides the registers: both array pointers are strength-reduced givs of `i`. Each has 9 refs
(init + load/store + increment at loop weight 2). Their live lengths differ only by where their
preheader `addiu` lands: the one set first lives 2 insns longer (17 vs 15) and so has the lower global-alloc
priority and gets s1. loop.c reduces the givs of one biv starting from the last giv in the loop body
(the giv list is built by prepending), and the first-reduced giv's init is emitted first. In the old
draft `gPrev` was reduced first, so it was set first, lived longer, and lost s0.

- Two counters, `for (i = 0, j = 0; i < 4; i++, j++)`, with `gNew[j]` and `gPrev[i]`: `j` is
  eliminated, its givs are reduced first, `gNew` is set first and `gPrev` wins s0. The whole loop body and
  the s-register map then match. What is left: the preheader emits `gNew`'s lui/addiu before `gPrev`'s
  (3 lines).
- That last difference cannot be fixed by order alone. The target sets `gPrev` first and still gives it s0,
  so in the original `gPrev` must have more refs than `gNew` (for example 11 vs 9). A one-level
  `do { t = gPrev[i]; } while (0)` around the load plus one around the store does give the target's
  registers and preheader order. It leaves `i++` below a block boundary (my metric: 6 lines), and it uses
  loop depth as a weight, which is not approved.
- No effect (every form gave the same swapped allocation): local base pointers in either declaration
  order; `p = &gPrev[i]` / `n = &gNew[i]` inside the loop in either order; user-pointer bivs (`*p++`);
  `static inline` helpers (by index, by pointer, `unsetNew`-style); `u8`/`u16`/`s32` counters;
  `s32 buttons`; while/do loops; every legal statement order (stores do not reorder, so the order must stay
  new, new, prev); single and paired `do {} while (0)` ranges in every position (102 variants).
- Frame: the spare 2 words can also come from an unused array inside an inlined helper (same 0x28 frame),
  so `why[2]` might be a helper's local. It does not affect the registers.
- The permuter was not run (the earlier note said it had already failed).

## Depth pass, wave 16 (setNewAndPreviousButtonsPressed, still score 6)

Fast loop: standalone cc1n64 2.8.1 compiles of the function against a hand-written gcc-syntax target, diff-line
count plus the `.lreg` "used N times across M insns" line of both pointer pseudos (scripts in the session
scratchpad; ~1000 variants). Nothing reached 0 in an approved form; the draft is unchanged.

What the dumps settle:

- **Live lengths are recomputed by sched1** (flow 18/17 -> lreg 17/15), and sched1's block-0 order is the final
  order (both `lui` use v0, so sched2 cannot swap the pairs). So whichever pointer is set first in the output is
  always 2 insns longer-lived. With gPrev first (target) and lengths 17/15, gPrev needs at least 2 more weighted
  refs than gNew (9 vs 9 now; 11 vs 9 works, 10 vs 9 does not). There is no live-length way out.
- The single-counter form already gives the target's preheader order and increment order; only the refs are
  missing. So the original most likely used one counter, and something gave gPrev's pointer 2 extra refs at loop
  weight 2 that later disappeared (an insn removed after flow: a combined copy, or a branch deleted late), or a
  deeper loop level.
- Extra refs seen, none clean: (a) `if (p != 0)` around the `&=` with `p = &gPrev[i]` (score 15) gives exactly the
  target registers and preheader (gPrev 11 refs), but the branch stays in the output; (b) two counters, gPrev on
  `j`, with `do { j++; } while (0);` (score 4) or gNew on `j` and `do { i++; } while (0);` (score 6). The
  inner loop doubles the weight of the increment, but its notes block the scheduling of the increments. A full sweep of
  two counters x call/test counter x increment order x load split x every single `do {} while (0)` range (784
  variants) bottoms out at 4. That is loop-depth weighting anyway, so it is not acceptable.
- No effect (9/9 refs, score 6 or 20): struct or `[2][4]` array for the two globals (loop then combines the givs into one
  register with offset 16, which is wrong), user pointer bivs in every increment form, `p` initialised before the loop
  (non-replaceable giv), `p` used after `i++`, `j += 2; j--;`, gcc 2.7.2 and -O3 (same split), `t = gPrev[i]`
  before or after the gPrev store, identical if/else arms (cse makes them differ).
- Build-check fork body uses `__asm__("" :: "r"(&gPreviousButtonsPressed[i]))` to add the use, which is not a legal port.
  That use is exactly the "+2 refs on gPrev" this analysis predicts.
- Permuter not rerun (no restructure worth a run).

## Depth pass 17 (setNewAndPreviousButtonsPressed MATCHED, was score 6)

File ends in `OBJECT MATCH` (12 matched in C, only the `fake_func` padding left in asm). Nothing outside the file
needs to change.

The kept form uses one counter and a pointer local, plus an approved dead store behind a NULL check:

```c
prev = &gPreviousButtonsPressed[i];
if (prev == NULL) { buttons = 0; }   // TODO(revisit) dead-store trick, commented in the source
buttons = readControllerInputs(i);
gNewButtonsPressed[i] = buttons;
gNewButtonsPressed[i] &= ~*prev;
*prev = buttons;
```

Why it works (dumps from a standalone cc1n64 2.8.1 harness in `~/rs64_work/depth17_7A8E0/`, diffed against the
fork's output, which matches the target): wave 16 showed that the single-counter form already has the target's
preheader and increment order, and only lacks 2 weighted refs on gPrev's reduced giv. The fork's
`__asm__("" :: "r"(&gPrev[i]))` adds exactly that use. A conditional branch on `prev` gives the same use legally:
`buttons = 0` is dead because `buttons` is reassigned before any read, so flow deletes it *after* jump1 (jump1 only
deletes sets of registers that are never used anywhere, and `buttons` is used). The empty `beqz prev` survives flow,
which counts its use of prev at loop weight 2 (gPrev 11 refs vs gNew 9, so gPrev wins s0), and jump2 deletes it after
sched2. Placed at the loop top, before the call, the branch splits off a block holding only itself, so the
call-to-branch block keeps the target's schedule and `buttons` stays block-local (in v0).

- Other test forms that also give 0: `(s32)prev < 0` (meaningless test, not used), `if (*prev == 0) buttons = 0;`,
  `if (*prev != 0) buttons = *prev;`, `buttons = 0; if (prev != NULL) buttons = *prev;`, `if (!prev)`, and the
  `&gPreviousButtonsPressed[i]` form without a pointer local in the rest of the body.
- Do not work: a dead store into an *unused* local in the arm (`dead = 0`, even two of them): jump1 deletes it, the
  branch goes with it and no ref is added (score 6). A NULL test on `&gPreviousButtonsPressed[i]` written in place
  is folded by fold-const (address of a global is never null); it must go through the local. Identical-arms no-op
  branches after the call (`if (buttons > prev[i]) prev[i] = buttons; else ...`): gPrev's registers come right, but
  `buttons` becomes global (a `move v1,v0`) and `i++` stays below the block boundary (score 13). Tests that compare
  `prev` against `gNewButtonsPressed` or `&gPrev[4]` (13-14). Base pointer locals at the top (the npc_spawn_groups lead) in every
  counter/order combination with an empty `do { } while (0);` in every position: 90 variants, best 6 (cse folds
  the constant pointers away).
- Legitimacy: this is the dead-store class (a store overwritten before it is read) with a NULL check as the test.
  The test is always false here, so the orchestrator should confirm it counts as "real-looking" rather than as the
  rejected `(s32)self == 2` class. If it is rejected, restore the wave-16 draft (score 6) and keep this note.
- `why[2]` (frame 0x28) is still unexplained; kept with a comment.
- No permuter run.

Orchestrator (wave 17): the NULL-check match was first held for the owner (an always-false test, close to the rejected
`(s32)self == 2`). The repo keeps the wave 16 draft at score 6; the matching file is saved in the session scratchpad
as `7A8E0_null_check_match.c`.
Owner decision 2026-12-03: always-false NULL checks are allowed. The match is enabled.

## Data and bss

Defined (80139990 0xFC0-0xFE0): `u32 gPreviousButtonsPressed[4]`, `u32 gNewButtonsPressed[4]` (declared extern in `main/controller_input.h`). No aliases. check_func: OBJECT MATCH.
