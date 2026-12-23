# src/main/video_scheduler.c report

Final state: `OBJECT MATCH` (21 matched in C, 9 still asm incl. fake_func padding), gcc 2.7.2 -O2 as pinned.

## Matched this pass (4)
- swapBufferWithViMode (52), selectAndApplyViMode (55): need separate externs `gViAntialiasFlag/864/865` (u8)
  and `D_main_bss_80128CC0/CC2/CD4/CD6` (u16), because the asm relocs name those symbols, not `gVideoFlags+N`.
  Mode selection written as `mode += 1/2/3` on a base pointer; the else branch must test `!= 0` first.
  swapBufferWithViMode reaches the second vStart through a pointer: `vs = &CC0; CC2 = *vs; vs += 10; CD6 = *vs;
  osViSetMode((OSViMode *)(vs - 0x22));`. The old `#if 0` draft of selectAndApplyViMode was replaced.
- bufferArbiterAllocSlot (87): needed (a) `ret` + `goto out` in place of direct returns (otherwise jump.c moves the
  found-block out of the loop), (b) `switch (mode)` for the 0/2 cases after a separate `if (mode == 1)`,
  (c) a separate pseudo `u32 *fbs = base - 10;` (base = D_main_bss_80128EC0) so loop.c keeps two givs and does not
  combine them.
- dpInterruptHandlerThread (53): `p = &D_main_bss_8011A89D`, store `((volatile u8 *)p)[-2] = 0` (the volatile
  stops the store going into the delay slot of the back-edge jump).

## Changes to existing code
- `waitOnVideoQueue` is now `inline void` (non-static). Its out-of-line copy still matches, and it is inlined into the
  later callers (AllocSlot, acquireFreeBufferSlot, waitForPostSwapAck), as the target does.

## Locals added at the top of the file
Externs for D_main_bss_80128EAA[], EAD, EAE, EAF, EA4[] (s16), E98[], EC0[], ECC[], 8011A890, 8011A408 (queue),
8011A830, 8011A7E8 (queue), 8011DC64, 8011A89B/89D/89E, 80128D30, 8011A4C0 (u64*), 80128CE0 (u8 msg), 80128CE4,
gspTask, rspbootTextStart[], findModelAnimKeyframeByPhase[] (used as rspboot text end, so the symbol is probably
misnamed), prototypes for discardFramebufferHeap/computeFrameDeltaTime/getTimeSinceLastFrame/patchFrameBufferCommands.
PR/sptask.h is not in include/, so I declared a local `RsOSTask_t`/`RsOSTask` copy of libultra's OSTask.

## Drafts (all `#if 0` under INCLUDE_ASM)
- bufferArbiterMarkSlotReady score 6: one `move a1,v1` missing. The target copies the count pointer before it computes
  the giv `arr = cnt - 3`. Best so far: `arr = cnt - 3` inside the loop body.
- acquireFreeBufferSlot score 3: the target loads EAD a second time into a0 after the guard, and ours does
  `move a0,v0`. do-while, goto and found-label variants are all worse. The extra 8 bytes of frame look tied to the
  `for` form.
- waitForPostSwapAck score 4: only s0 and s1 are swapped (the q = &C9 - 1 pointer and the hoisted constant 1). Tried
  declaration order, where q is computed, and writing out the inline body by hand.
- postSwapRdpReset score 37: the target keeps `&gspTask.t.data_ptr` in s0, stores data_ptr through it, and later
  stores `s0 - 0x30` to gRdpResetTaskMsgTask. Ours always folds to absolute addresses. A `dp` pointer and
  `(dp - 12)` did not help, because cse folds it back. The store order of the OSTask fields differs too.
- bufferArbiterProducerMark score 51: this is really one struct at 0x80128E98 (fb[3], s16[3] at EA4, st[3] at EAA,
  cnt at EAD, EAE, EAF, EB4.., EC0[3], ECC[3]) that splat split into per-address symbols. The pointer givs off
  `cnt = &EAD` are right. Still different: `t & -(t != -1)` (the target uses xor with a hoisted -1 register, ours a
  branch or nor), and the inner-loop count pointers (`a1 = &EAD` in loop 1, `a1 = &EAE - 1` in loop 2).

## Not attempted
viRetraceHandlerThread (215), spTaskSchedulerThread (265), initVideoSubsystem (1480): out of time and budget.

## Unblocking idea
The arbiter variables 0x80128E98..0x80128ED8 and 0x8011A8C8/C9 and 0x8011A89B..9E are structs in the original.
If the yaml/symbol files merged them into one symbol per struct, the near-miss drafts could be written as plain
struct accesses and would very likely match.

## Depth pass

Five of six assigned functions matched (acquireFreeBufferSlot, bufferArbiterMarkSlotReady, postSwapRdpReset,
bufferArbiterProducerMark, spTaskSchedulerThread); viRetraceHandlerThread is a score-2 draft. No symbol-file
change was needed: the arbiter struct is emulated in the file.

### Key mechanisms (reusable)
- **Struct-typed alias = the original's `arb.field`.** A field access through `extern struct {...} X __asm__("D_...")`
  goes through memory_address, so the constant address becomes its own pseudo (as the original's struct access did).
  That pseudo can be hoisted by loop.c, and cse (cse2 after loop) expresses other constants with the same symbol
  as `reg + offset` (use_related_value). A plain `D_x` access is `(mem (symbol_ref))` from the start and never does
  this. So: write register-relative accesses as constant offsets from ONE struct-alias symbol
  (`((u8 *)&D_EAD_s)[i - 3]`, `((u32 *)((u8 *)&D_EAD_s + 0x1F))[i]`), and write accesses that are plain
  `%lo(sym)` in the target with the ordinary extern. Relocations then carry the right names (EAD, EAE, 89C ...).
  The macros ARB_COUNT / ARB_STATE / ARB_EA4 / ARB_ECC at the top of the file do this for the arbiter.
- **A for-loop guard is a copy of its exit test.** When the target's guard and bottom test use different forms (one
  via a register, one via the symbol), write an explicit guard (`j = 0; if (j < A) do { ... } while (j < B);`).
- **Volatile flags.** 0x8011A89C..0x8011A8A0 (scheduler/RDP flags) and gViCurrentField / 0x8011A8C8 are volatile
  in the original. Evidence: unfilled delay slots (any volatile reference in reorg's scan makes every candidate
  conflict, so `move a0,v0` / `move a2,zero` are not pulled into a beqz/jal slot), reloads of a flag right after a
  test, and the flag store staying ahead of an unrelated load in sched. Declared locally as
  `extern volatile u8 D_x_v __asm__("D_...")` / a volatile struct alias.
- **QImode stores through a varying address invalidate everything in cse** (char may alias anything), so a reload
  of a stack local after `p->flag = 1` means the original's store address was a known constant (a global struct
  field), not a pointer variable.
- **`x = (G == -1) ? 0 : G` (G read twice)** gives the jump.c store-flag form `xor/sltu/negu/and` with -1 hoisted;
  `t & -(t != -1)` is folded back to a branch, and `if (t == -1) t = 0` is converted before cse (gives `nor`).

### acquireFreeBufferSlot (44): MATCHED
Loop test through the struct alias `D_EAD_s.v`: the guard load and the hoisted load stay separate (cse2 no longer
replaces the second with `move a0,v0`).

### bufferArbiterMarkSlotReady (22): MATCHED
`i = 0; if (i < *cnt) { u8 *p = cnt; do { ... } while (i < *p); }`: the separate pointer `p` gives the `move a1,v1`.

### postSwapRdpReset (70): MATCHED
data_ptr store written FIRST, `D_80128CE4 = &gspTask` written as a plain constant: cse keeps `&gspTask.t.data_ptr` in
s0 (the oldest related constant) and derives `&gspTask` as `s0 - 0x30`. Flag pointer `volatile u8 *`, D2C and
89D/89E through volatile aliases (fills the beqz/jal delay slots with nop and keeps `sb zero,(s0)` before the D2C
load). 89D volatile is not strictly required but matches the struct.

### bufferArbiterProducerMark (103): MATCHED
All arbiter fields as offsets from `D_EAD_s` (ARB_* macros); inner loop 1 as a plain for; loop 2 with an explicit
plain-symbol guard and a do-while whose test is `((u8 *)&D_EAE_s)[-1]` (gives `a1 = a0 - 1`); EAE/EAF through the
two-field alias `D_EAE_s`; the D34 value as `(D34 == (u32)-1) ? 0 : D34`.

### spTaskSchedulerThread (265): MATCHED
Message is `{ u8 type; RsOSTask *task; }`. Flags as a volatile struct alias `D_89C_s {busy, dp, b89E, yield,
audio}` (the hoisted s4/s3/s2 are its field addresses), and the plain-symbol accesses (89F, 8A0, 89C stores) through
separate volatile aliases. `u8 *evt = &D_80128C70` for the event message. In case 1, `D38 = msg->task` must come
before `busy = 1`. Local prototypes for osSpTaskLoad/StartGo/Yield/Yielded take RsOSTask*.

### viRetraceHandlerThread (215): NEW DRAFT, score 2
Written with the same arbiter emulation: EAE-based accesses through `D_EAE_s` (s6/s7 = EAE, EAE+6), ECC-based
`(u8 *)&D_ECC_s - 0x22` for the state giv, EA4-based `D_EA4_s.v[i]` (u16) with the loop-2 test
`((u8 *)&D_EA4_s)[9]`, explicit guards where guard and test differ, loop 3 test through `D_EAD_s.v`.
`D_80128D2C = osViGetCurrentField()` through a volatile alias moves `move s1,zero` into the osGetTime slot (score
11 -> 4); `do { EAA[best] = 4; } while (0);` (found by the permuter) fixes the store/E98-load order (-> 2).
Still differs: the target computes `sll v0,a1,2` (E98 index) before the store; ours after the do-while fence.
Tried: fence around the call instead, fence around both, volatile store, volatile EAA+E98 aliases, an index temp
before the fence, `(void **)` cast. Two permuter runs (900 s each, the second from the score-2 version) found nothing
better. The externs the draft needs are declared above its INCLUDE_ASM line.

### Outside this file
Nothing required. If the orchestrator ever merges 0x80128E98..0x80128EDF and 0x8011A89B..0x8011A8A0 into single
struct symbols, the ARB_* macros and the D_EAE_s / D_EA4_s / D_ECC_s / D_89C_s aliases can become plain field accesses.

## Phase 1f: issue B8 (2026-11-29)

State after this pass: `OBJECT MATCH`, 28 functions in C, 2 in asm (`initVideoSubsystem`, `fake_func_8001C3FC`).
No `__asm__` alias, no macro that indexes off a neighbouring symbol and no pointer arithmetic from one global
into another is left in the file.

### What became which declaration
- `FbArbiter gFbArbiter` (0x80128E98..0x80128ED7): `fb[3]`, `age[3]` (u16), `state[3]`, `count`,
  `shownRetraces` (EAE), `minRetraces` (EAF), `shownStart` (EB0), `lastShownTime`/`lastDpTime`/`lastFrameId`
  (EB4/EB8/EBC, read by `getLastFrameTimes`), `frameId[3]` (EC0), `dpTime[3]` (ECC). Slot states: 0 free,
  1 drawing, 2 drawn, 3 queued, 4 swap requested, 5 on screen. `gLastRetraceTime` and `gDpDoneTime` stay
  separate variables: they are only ever stored by plain `%lo`, nothing ties them to the struct, and display_list_builder.c reads
  them by name.
- `SpSchedFlags D_main_bss_8011A89B` (0x8011A89B..0x8011A8A0): `dpDone`, `rspBusy`, `dpNotify`, `gfxSent`,
  `yieldState`, `audioActive`, all `volatile u8` (the evidence from the depth pass holds: every function using them
  matches with plain field accesses on volatile fields).
- `PostSwapFlags gPostSwapFlags`: `rdpResetPending`, `ackPending`, not volatile (the set/clear stores are
  plain; a volatile field puts the address in a register). `postSwapRdpReset` and the wait loop in
  `waitForPostSwapAck` read `rdpResetPending` through a volatile access (`volatile u8 *` / `*(volatile u8 *)&`),
  which is what the target does: another thread clears it.
- `ViModeCopy gCurrentViMode`: `union { OSViMode mode; u16 half[0x28]; }`. The game writes the vStart words
  by halves (`half[0x18..0x19]` = `fldRegs[0].vStart`, `half[0x22..0x23]` = `fldRegs[1].vStart`), so a union is
  the one legal way to have both views. The four `CC0/CC2/CD4/CD6` externs are gone.
- `gViModes` is `OSViMode[4]` (the table really has four modes, the last one at 0x80128E40).
- `gViCurrentField` is `volatile u8` (the depth pass's two volatile aliases of it are gone).
- `gViAntialiasFlag/864/865` are `gVideoFlags[2]/[4]/[5]` (the header already declares the array).
- `include/main/bss_801128E0.h`: `gCurrentViMode` and `EB4/EB8/EBC` moved out (only this file used them),
  `D50` sized `[4]`, `D2C` made volatile.

### Relocations
46 `reloc_addrs.txt` lines (rom 0x1A4DC..0x1ADA4) name every reference to E9C, EA0, EA4, EAA..EAF, EB4, EC0, ECC
and ED8 in the then-assembly `viRetraceHandlerThread` and `initVideoSubsystem` as `gFbArbiter+0xN`. The
89B and 860 blocks needed none: no assembly in this file references them. The references to them in display_list_builder's
assembly (`initRenderSubsystem`, `setupCameraMatrices`) keep the per-byte names, because display_list_builder.c's C
and its `initRenderSubsystem` draft still use those names.

### Results
- Every function that matched before still matches, now with plain field accesses. Gone with the aliases: the
  `ARB_*` macros, `cnt - 3` in `bufferArbiterMarkSlotReady`, `fbs = base - 10` in `bufferArbiterAllocSlot`, the
  explicit loop guards in `bufferArbiterProducerMark`/`bufferArbiterMarkSlotReady`, `q = p - one` in
  `waitForPostSwapAck`, `p[-2]` in `dpInterruptHandlerThread`, and `(vs - 0x22)` in `swapBufferWithViMode`. All of
  these are plain `for` loops or field accesses now; the real struct gives gcc the same address pseudos the aliases
  emulated.
- **Newly matched: `viRetraceHandlerThread`** (was a score-2 draft), written with natural `for` loops: the explicit
  guards and the `do { } while (0)` fence are not needed with the real struct.
- Nothing went back to assembly.
- Tricks still in the file, all legal C and commented: `selectAndApplyViMode` takes `&gCurrentViMode.mode`
  into a local before the branches (otherwise cse rebuilds the argument from a vStart field address,
  `addiu a0,a0,-50`); `swapBufferWithViMode` walks the vStart halves with a `u16 *` inside `half[]`
  (`vs[1] = vs[0]; vs += 10; vs[1] = vs[0];`, which gives the target's `a0 += 20` and `a0 - 68`); the D34
  ternary in `bufferArbiterProducerMark` and the store order in `postSwapRdpReset` are unchanged.
- Tried and worse: `volatile` on `rdpResetPending` (set/clear keep the address in a register), the wait loop through
  a pointer to `ackPending` with `q = &rdpResetPending` (score 5), `PostSwapFlags *` forms (10-14); for
  `selectAndApplyViMode`, a `ViModeCopy *` (19), a `u16 *` to `half` (14), the local taken after the branches (6);
  for `swapBufferWithViMode`, `vs[0]`/`vs[10]` without the increment (5) and `(OSViMode *)(vs - 0x22)` (3).

### Left for other files
display_list_builder.c still declares `gPostSwapFlags`/`8011A8C9` (with a `__asm__` alias of C9), `8011A89D`/`89E`,
`80128EAA`/`EAD`/`EAE`/`EAF` as separate `u8` symbols. They link to the per-address labels splat keeps in
`main_bss.bss.s`, so the ROM is unaffected, but `gPostSwapFlags` now has two types across files (`u8` there,
`PostSwapFlags` here). Moving `FbArbiter`, `SpSchedFlags` and `PostSwapFlags` to a shared header and converting
display_list_builder.c is the follow-up.

## Depth pass 2: initVideoSubsystem (giant, 1480 insns)

Result: complete draft, **score 6, code byte-identical**; the only differences are three relocation pairs that need
orchestrator changes. The draft is `#if 0` under the INCLUDE_ASM line; its externs and the `initFrameSyncQueue`
inline are declared above the INCLUDE_ASM line (an unused static inline emits nothing, the file stays
`OBJECT MATCH`). No fork lead existed (the build-check fork has it as INCLUDE_ASM too).

### What the function does
Arbiter setup (fb[3] from the caller's array, count 2 or 3, minRetraces, lastShownTime = -1), the frame-sync queue,
optionally the three VI/SP/DP threads, clears the first framebuffer, then builds four `OSViMode`s in a local
`modes[4]` from `osViModeTable[D_main_800378xx[getViModeType()]]` (10 per-TV-type index tables, four layouts chosen
by is32bit x interlace), adjusts vStart (as two u16 halves), origin, xScale, width and yScale in a `u16 i` loop,
copies them to `gViModes[4]`, picks one like `swapBufferWithViMode` does and sets the special features.
Parameters: `(s16 width, s16 height, u16 top, u16 bottom, s16 bpp, u8 flag2..flag8, u8 is32bit, u32 *fbs,
u8 minRetraces, u8 noThreads)`; flagN = bit N of the callers' flags word (flag3 dither filter, flag4 divot,
flag5 gamma, flag6 interlace; flag2/7/8 play the roles of `gVideoFlags[2]/[4]/[5]`). The six u8 params
that live in 8-byte frame slots (0x15F..0x187) are spilled pseudos, not locals.

### Score history (check_func)
331 first full draft (right instruction count from the start) -> 291 count as if/else with a store in each arm,
rs_memset in each arm -> 287 `shift = 0` moved into the else arm (the target's bne delay slot steals it from there)
-> 246 same vs[0]/vs[1] statement order for both fields -> 182 chained ternary origin -> 178 chained yScale
-> 173/67 `initFrameSyncQueue` inline -> 17 stack tops as `stack + size` -> 8 size expression written in each arm
(no shared `size` variable) -> 6 (thread 2 stack back to plain `gRenderPassBuckets`).

### Mechanisms (reusable)
- **gcc 2.7.2 does not cse symbol addresses inside an inlined body.** In the main body `&D_x` goes through
  memory_address/force_reg, so two calls on the same queue share one saved register; inside a `static inline`
  each use is its own `lui aN`. The target's `osCreateMesgQueue(&q..); osSendMesg(&q..)` with two `lui a0` is an
  inline helper (`main_heap.c` `initHeapLock` is the same pattern). The extra saved register this frees fixed the
  allocation of the whole function (flag7 into fp, bpp into s6, frame 0x1C8 -> 0x1C0): 173 -> 67.
- **Thread stack tops are `stack + sizeof(stack)`.** The target keeps `&thread` in s0 across create/start but loads
  the DP thread's stack top (same address as the VI thread struct, 0x8011CD28) with its own `lui`: the stack top is
  a different symbol plus an addend, so cse cannot relate it. The VI thread's stack top (0x8011C928) must not be
  based on 0x8011C928 either, otherwise cse derives the DP stack top as `reg + 0x400` (tried). The bss layout
  shows the stacks: 0x8011A920 is a u32 followed by a 0x2000 stack at 0x8011A928, 0x8011C928 is a 0x400 stack,
  0x8011D094 is a 4-byte index followed by a 0x400 stack ending at 0x8011D498.
- **`a = b = c ? x : 0;` with memory lvalues** (store_expr's COND_EXPR-into-MEM case) stores x or 0 into b in each
  arm, then reloads b, stores it back into b and into a: the target's `sw s0,40(v1)` / `sw zero,40(v1)` then
  `lw v0,40(a1); sw v0,40(a1); sw v0,60(v1)`.
- **A product computed into the callee-saved register of its result** (`mflo s0; ... sll s0,s0,1` with the call
  arguments in each arm): no shared `size` variable; write `w * h * 2` in both calls of each arm, so the value is
  block-local and local-alloc ties the temporaries.
- **A constant set in a bne delay slot that the taken arm overrides** belongs at the start of the else arm, not
  before the `if` (sched2 otherwise moves it into an earlier call's delay slot).
- Float -> `u32` conversions (`c.le.s` against 2^31, `sub.s`/`or 0x80000000`) are `(u32)` casts; `(u16)` from
  float would be a plain signed fix. The four `2^31` literals are one per loop (hoisted `li.s`), so they need no
  work. `(u16)(u32)(x) * 2` gives the `andi 0xffff; sll 1` of the non-interlaced loops.

### Needs the orchestrator
1. `symbol_files/main_overlay.txt`: `D_main_bss_8011A928 = 0x8011A928; // size:0x2000` (VI retrace thread stack;
   0x8011A920 is the u32 before it). Alternative without a new symbol: use `gDpBufBusyTime addend:+0x2008`
   below and write the stack top as `(u8 *)&gDpBufBusyTime + 0x2008` in the draft.
2. `reloc_addrs.txt`:
   ```
   rom:0x1ADF0 reloc:MIPS_HI16 symbol:D_main_bss_8011A928 addend:+0x2000
   rom:0x1ADF4 reloc:MIPS_LO16 symbol:D_main_bss_8011A928 addend:+0x2000
   rom:0x1AE64 reloc:MIPS_HI16 symbol:dpInterruptThreadStack addend:+0x400
   rom:0x1AE68 reloc:MIPS_LO16 symbol:dpInterruptThreadStack addend:+0x400
   rom:0x1C310 reloc:MIPS_HI16 symbol:gViModes addend:+0xF0
   rom:0x1C314 reloc:MIPS_LO16 symbol:gViModes addend:+0xF0
   ```
   (the last pair is `&gViModes[3]`, which splat names `D_main_bss_80128E40`).
3. Re-split, then enable the draft by hand (try_enable_drafts does not handle rodata): remove the `#if 0` wrapper
   and the INCLUDE_ASM line, delete `INCLUDE_RODATA("asm/nonmatchings/main/video_scheduler", D_main_80000808);` (the draft emits
   all seven floats itself) and add the garbage padding word after the last literal at the very end of the file:
   `__asm__(".section .rodata\n.word 0x22257322\n.section .text\n");`. Verified in a scratch copy: with those two
   edits the whole file differs only in the six relocations above (no `.rodata` PROBLEM, score 6, 1480 insns).

## Data and bss

Defined in `.data` (`383C0.data.s`): `gGfxUcodeText`, `gGfxUcodeData` (`(s32)gspF3DEXTextStart` / `DataStart`, declared locally as `u8[]`),
`gspTask` (OSTask, nested initialiser; the header `bss_801128E0.h` already declares it extern), `gRetraceWaitActive`, the ten `viModeIndex*` tables.
`viModeIndexHpn2` is `u8[16]`: it holds the 3 index bytes and the 13 non-zero bytes after them that splat leaves in the same object.
Each other table is `u8[4]` with a zero fourth byte. No aliases. No INCLUDE_RODATA removed.

## Data and bss (2026-12-12, Task 8)

Range 0x16390-0x16610 of the old `asm/data/main/801128E0.bss.o`, now linked from this file. gcc orders the `.comm`
symbols by first declaration, and `include/main/video_scheduler.h` declared this range out of address order while
holding the typedefs `gCurrentViMode` (`ViModeCopy`) and `gFbArbiter` (`FbArbiter`) need. Those types are now in the
types-only header `include/main/video_types.h`. `OBJECT MATCH`. `gSpSchedMesgBuf` is declared `OSMesg [8]`, as
display_list_builder defines it.

- Definitions, in order, above the declaring includes: `gSpTaskDoneMsg`, `gGfxTaskRspStartTime`, `gAudioTaskMsg`
  (the three messages are `RsSpMsg`, which moves to the types header), filler `D_main_bss_80128C88[8]`,
  `gCurrentViMode`, `gRdpResetTaskMsg`, filler `D_main_bss_80128CE8[8]`, `gRetraceWaitMesgQueue`,
  `gRetraceWaitMesgBuf`, `gFbArbiterLockMesgQueue`, `gFbArbiterLockMesgBuf`, `gViCurrentField`,
  `gGfxTaskDpStartTime`, `gGfxTaskDpTime`, `gCurGfxTask`, `gQueuedGfxTask`, `gPendingAudioTask`, `gGfxTaskRunning`,
  filler `D_main_bss_80128D48[8]`, `gViModes[4]`, `gPendingViSetFlags`, `gPendingViClearFlags`, `gFbArbiter`,
  `gLastRetraceTime`, `gDpDoneTime`, `gRspGfxTime`.
- Fillers: the three 8-byte gaps before `gCurrentViMode`, `gRetraceWaitMesgQueue` and `gViModes` have no label
  and no alignment explains them.
- Code changes: `&gSpTaskDoneMsg.type`, `&gAudioTaskMsg.type` / `gAudioTaskMsg.task = (OSTask *)task`,
  `&gRdpResetTaskMsg.type` / `gRdpResetTaskMsg.task = &gspTask`. All functions still match.

## Aliases

- `gAudioTaskMsgTask` = `gAudioTaskMsg.task`; `gRdpResetTaskMsgTask` = `gRdpResetTaskMsg.task`
- `D_main_bss_80128CC0`, `..CC2`, `..CD4`, `..CD6` = `gCurrentViMode` +0x30, +0x32, +0x44, +0x46
- `D_main_bss_80128E40` = `gViModes[3]`
- `D_main_bss_80128E9C` .. `D_main_bss_80128ECC` (14 labels) = `gFbArbiter` fields (+0x4 .. +0x34)
