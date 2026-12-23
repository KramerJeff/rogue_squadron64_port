# controller_si_polling report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- updateRumbleMotors (199): DRAFT, score 2, rodata-blocked. .text is identical apart from the relocation
  of the 1.0f, which lives in the separate yaml segment `[0x01060, rodata, "main/01060"]` (D_main_80000460).
  `extern const f32` gives `lui v0` instead of `lui at` (score 3).
- Likely unblock (not tested here; their yaml does this): change roguesquadron.yaml line 88 to
  `[0x01060, .rodata, "main/controller_si_polling"]`, change provisional.ld line 101 to `build/src/main/controller_si_polling.o(.rodata);`,
  re-split, enable the draft, and add `const u32 D_main_80000464[3] = { 0x80003318, 0, 0 };` at the end of the file.
- Local type RumblePattern (u16 len, u16 n, u16 *on, u16 *off) for gRumblePakSlots[].unk70. The draft keeps their
  `goto loop` loop and `goto on` / `goto fail`.

## Phase 4 trick cleanup, 2026-12-06

- `stopAllRumbleEffects`: the empty `do { } while (0);` after `osMotorStop` is now a statement macro around the
  call, `STOP_RUMBLE_MOTOR(pfs)` = `do { osMotorStop(pfs); } while (0)`. It is still the loop notes that match:
  without any do/while, loop.c hoists the 4 and `&gSIEventMesgQueue` out of the controller loop (as it does in
  `disableRumbleAndStopMotors`), which costs two more saved registers (size 0xBE0 against 0xBC0).
- Comments added to `bss_padding` and the three volatile flags (which thread writes and reads each).
- Final: `16 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Trick investigation, 2026-12-06

Outcome: **trick removed**. `stopAllRumbleEffects` matches with plain C: `osMotorStop` called directly and
`unk6A = 0` written once after the if/else instead of in both arms. The `STOP_RUMBLE_MOTOR` macro is gone.

- libultra: the game links the pre-J libultra (`asm/libultra/io/motor.s` has real `osMotorStop`/`osMotorStart`
  functions, and the code does `jal osMotorStop`). `ultralib/include/PR/os_motor.h` only turns `osMotorStop` into
  the `__osMotorAccess` macro for `BUILD_VERSION >= VERSION_J`, and that macro is a plain call, never a do/while.
  So the do/while macro had no libultra precedent.
- Mechanism (from `-dL`): loop.c hoists a movable only if `threshold * savings * lifetime >= insn_count`. The 4
  and `&gSIEventMesgQueue` have savings 1, lifetime 1, so they stay in the loop only when the loop has enough
  real insns. Without the trick the loop has 39 at loop time and both are hoisted (two more s-registers, frame 48,
  score 29). The do/while's LOOP_BEG note ended cse's block, so the call argument `&gRumblePakSlots[i].pfs` was
  recomputed (6 givs, 45 insns, later combined by strength reduction). The factored `unk6A = 0` does the same
  legitimately: it sits after the if/else join label, cse does not carry the element address across that label,
  the address is recomputed (44 insns), both moves are "not desirable"; reorg then copies the store into the
  delay slot of the then-arm's `j`, which is why the target shows two `sb zero,106(s0)`.
- Forms tried (score of `stopAllRumbleEffects`): no do/while 29; `switch` on the osMotorInit result 29; the
  whole if/else in a do/while(0) statement macro 29; the if/else as a `static inline` helper 29; `u8 status`
  local for errno 29; inverted condition (`!= 0` arm first) 34; `r`/`st` pointer loop like
  updateRumbleMotors 62; factored `unk6A = 0` after the if/else, with or without an `s32 ret` local, 0.
- Permuter: not needed.
- Final: `16 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.
