# src/main/musyx_synth.c report

This was a pilot file, so there is no breadth-pass report. The notes from that pass are the `NON_MATCHING`
comments on the drafts.

## Depth pass

Compiler: gcc 2.7.2 -O2 (Makefile pin). Final state: `OBJECT MATCH`.

### Matched
- **inpAddCtrl** (52). Non-static `inline void inpAddCtrl(struct UnkEffectQueue *, u8 *)`.
  Local structs: `UnkEffectEvent {u8 type; u8 value; s16 amount}` and `UnkEffectQueue {events[4]; u8 count}` (0x12
  bytes). It is not inlined into the seqCmdHandler4x functions (see below).
- **synthVolume** (218). The fifth parameter is s32 (it is stored with `sw` and never masked; song_sequencer.c already
  casts the pointer to call it that way). Worked around locally with `#define synthVolume
  dispatchAudioCommand_hdr` around `#include "main/musyx_synth.h"`. The header should say
  `void synthVolume(u8, u16, u8, u8, s32);`. Notes:
  - The fader struct views (UnkAudioFader, UnkAudioFaderWord, UnkFaderWordB and their externs) were moved up above
    the function. They are unchanged. New views: `synthMasterFaderSeqId` (UnkFaderWordB, +0x10 word) and
    `synthMasterFaderSeqMode` (UnkAudioFader, +0x15 byte).
  - The three loops go through `static inline setFaderRampA(u32 idx, u8 vol, u32 *time, u16 dur)`. Passing `&time`
    is what puts `time` in the 8-byte stack slot, which each loop reloads. The default case writes the fields
    directly from the register. Inside the inline, the step has to be computed into a local before
    `B28 = -1; B20 = step;`, which gives the target's store order.
  - Cases 0xFA/0xFB/0xFD/0xFE share one loop through `type = N; goto setType;`. The `case 0xFE:` falls into the
    `setType:` label, and the loop compares `synthMasterFaderType[i].unk00 == type` (u8).
- **mcmdStartSample** (206). The old draft was at score 20. It needed three changes:
  1. The third argument to musyxInitVoiceFromSample comes from two calls,
     `if (!(unk24 & 0x200)) musyxInitVoiceFromSample(slot, p, 1); else musyxInitVoiceFromSample(slot, p, 0);`, with
     `u8 slot = arg0->unk67;` read before the `if`. Cross-jumping merges the two calls, which leaves the target's
     branchy a2. Every single-call form (ternary, `!`, `== 0`, flag = 1/0 in either order) gives a branchless sltiu.
  2. The call argument `mcmdStartSampleNewSmp` is read through a scalar alias,
     `extern u32 D_main_bss_8013ACA0_u __asm__("mcmdStartSampleNewSmp");`. Through the `UnkWordBox` struct its address
     was CSEd into s0 across the call. The second read (`arg0->unk60 = mcmdStartSampleNewSmp.v`) stays on the box, so
     that it is ordered after the `unk9C` store.
  3. The order is `unk60 = ACA0; unk5C = ACA4.v; unk24 |= 0x20; flag = unk24 & 0x100; if (!flag)`. When the unk5C
     store comes between the `|=` and the test, unk24 is reloaded.

### Drafts
- **mcmdVolumeSelect..46** (66 each). All seven have the same draft, score 9 each. The only differences between them
  are the queue index and the flag bit. Handler 40 uses queue 0 and bit 0x100000, 41 uses 1 and 0x200000, 42 uses 3
  and 0x400000, 43 uses 5 and 0x800000, 44 uses 6 and 0x2000000, 45 uses 7 and 0x2000000 (the same bit as 44; this
  is in the target), and 46 uses 8 and 0x1000000. Voice struct: `UnkEffectVoice {pad[0x24]; u32 unk24; pad;
  UnkEffectQueue queues[9] at 0xC0}`. The condition is `((((unk24 >> N) ^ 1) & 1) | (arg1[7] == 0))`, a bitwise `|`.
  With `||` the code has an extra branch.
  What is left: the target copies the voice pointer to a2 and uses a0 for the flags and the count, then computes
  voice+0xC0 into a3 in the delay slot of the count test. The best draft (the push code written out, with
  `count = q.count; q.count = count + 1; ev = &arg0->queues[n].events[count]`) gets the `move`, but into a3, and it
  adds the 0xC0 at the end. Tried without a match:
  - calling the inpAddCtrl inline. That gives the right shape (queue computed in the delay slot), but
    voice stays in a0 (score 21).
  - an outer inline taking (voice, cmd, idx), including one with the count accessed through the voice (score 10).
  - a local copy of arg0, a local for flags, or storing the condition in a local.
  - a queue pointer or events pointer computed at the top, inside the `if`, or before the count read (18-22).
  - `count++` forms, and u8/u32/s32 count.
  The permuter does not help here. On this function (jump table plus the out-of-line inline in base.c) its scores
  were meaningless (1600 and up even for `return 0`), so the run was stopped.
- **voiceAllocate** (224). New draft, score 102, 226 instructions against 224. The structure is right:
  - the `arg1 < AD0` and `limit < AD0` tests go through a goto into the search block. A plain `||` gets
    if-converted into an `or`.
  - the u8-to-u8 compares come out as sltu because the C front end shortens them.
  - the counters are initialised inside the search block.
  - the priority/age compare is an inline (`isVoiceLowerPriority`).
  - the return blocks are in this form: block 1 `if (keyBest != -1) { if (arg0 >= prio) return keyBest; }
    return -1;`, block 2 `if (groupBest != -1 && arg0 >= prio) return groupBest; return -1;`, and the final block
    the same as block 2.
  What is left is mostly register allocation, consistent across the function. The loop index and the 0x17C offset
  are swapped (t0/t1), and so are the arg0 copy and the loop-bound copy (t8/t9). In the compare the b-offset lands
  in v0 instead of a0. In the last loop best is in a3 instead of t2. On top of that, block 1 branches the other way
  (target: `bnez -> -1; j; move v0,keyBest`) and the early `return -1` is not merged with the final one (that is
  +2 instructions). Tried: every return-block form (8 variants), declaration order (it has no effect in 2.7.2),
  separate loop variables, reusing keyBest/groupBest for `best` (cross-jumping then merges blocks), a ternary or
  if/else or early return in the compare helper, and one 15-minute permuter run (only noise).
  Views added: `D_main_bss_8013ACF4_nv` (non-volatile alias of the volatile flag), `synthVoiceFxFlag` (+0x50
  byte), `synthVoiceAllocId` (+0xB6 half), `D_main_bss_8013D939_b` (byte alias of D939). The voice age
  `synthVoiceAge` is compared unsigned (cast to u32).

- **do_voice_portamento** (237). New draft, score 4, same length. The only difference is one register pair: the
  old key (`lhu D8D4`) lands in v1 and the masked new key in v0, and the target has them the other way round.
  What got it from 92 down to 4:
  - `u32 i` (sltu/beqz). Index-based view accesses. `voice = &synthVoice[i];` as the first statement of the loop
    body. Assigning it later leaves a `move a1,s1` copy in the glide inline, and a `voice++` loop pointer breaks the
    induction variables.
  - nested `if (flags & 8) { if (!(flags & 0x4000000)) continue; }`
  - calling the existing `computeVoiceGlidePitchInline`, plus `vidMakeNewInline`, a static inline copy of
    vidMakeNew, which the target inlines (with its `move a3,s1`).
  - volatile aliases for D8D4 (both the read and the write) and D8D5, so the D8D5/D8E0 call-argument loads stay after
    the halfword store. Volatile aliases for D890/D894 in the else branch, so the two stores keep their order. In
    the original these were one symbol at different offsets, so gcc treated them as possibly aliasing.
  - the inner `D890[prev & 0xFF]`. After the loop the code really uses the end index `i`
    (`D8CF[i]` with i == count), which is in the target.
  Tried for the last pair: oldKey as u8/u16/s16/s32/u32, a separate `key` local (in place, or at the loop top: worse),
  moving the D93D store around, declaration order, and a 15-minute permuter run (nothing better than the base).
  New views: D8CE, D8D4, D8D5, D8E0, D8F0, D894, D914, D91C, D93D (all UnkPoolByte/Half/Word), and the four volatile
  aliases.

### Needs the orchestrator
- `include/main/musyx_synth.h`: `synthVolume`'s fifth parameter should be `s32` (it is worked around locally with
  the `_hdr` define). Once the header is fixed, the `#define`/`#undef` around the include in musyx_synth.c can go, and so
  can the cast in song_sequencer.c.
- Nothing else is blocked outside the file.

### Tricks found in this file
- Views of the same pool entry under different symbols never alias for gcc 2.7.2 (the original accessed one symbol
  at different offsets, so to it they may alias). When the target keeps a load after a store to a neighbouring
  field, or keeps two stores in order, the fix is to make both accesses go through `volatile` aliases
  (`extern volatile struct UnkPoolHalf D_x_v[] __asm__("D_x");`). If only the store is volatile, the scheduler
  moves a non-volatile load of the *same* address past it, which is a miscompile.
- Writing two calls that differ only in a constant argument gives a branchy argument selection after cross-jumping.
- The permuter is not usable on functions with a jump table in this file (base scores are nonsense).

## Depth pass, wave 3

Final state: `OBJECT MATCH`, 152 functions in C, 12 still in assembly.

### Matched
- **mcmdVolumeSelect..46** (60 each). The handlers call a new `static inline pushEffectEventInline(queue, cmd)`, a
  copy of inpAddCtrl whose stores are wrapped in four nested `do { } while (0)` loops:
  `if (!(arg0->unk24 & BIT) | (arg1[7] == 0)) { arg0->unk24 |= BIT; arg0->queues[N].count = 0; }
  pushEffectEventInline(&arg0->queues[N], arg1); return 0;`.
  Why it works (checked in the `-dflg` RTL dumps, see "Tricks" below): gcc 2.7.2's global allocator allocates
  pseudos in order of `floor_log2(refs) * refs / live_length`, and flow counts every reference inside a loop with
  the loop depth as its weight. The target needs the queue count pseudo allocated before the voice pointer (the
  count takes a0, its preference, and the voice moves to a2). With a natural body the voice pointer (7 refs over
  18 insns) always wins. Four nested loops around the stores give the count's last use weight 5, which is just
  enough. Three loops is not enough. The out-of-line inpAddCtrl does not match with the loops
  (its queue pointer then outranks the jump-table index), which is why the handlers have their own copy.
  `||` with a local `u8 comb = arg1[7]` gives the same code as the bitwise `|`: fold turns `a || b` into `a | b`
  when b's operands are plain variables.
- **macStart** (260). New. What mattered:
  - Its parameters are `(u32, u16, u8, u8, u8, u8, u8, u16, u16, u8, u8)`: the 9th is u16 (the callee loads it
    with `lhu`) and the 10th is u8 (`lbu`). The local prototype before mcmdPlayMacro was changed to
    match. That caller still matches.
  - `u8 lo = arg0;` passed to voiceAllocate. The u8 copy is what lives across the first call, in s0; arg0
    itself dies early, in v0.
  - The nested `if (table != NULL) { ... if (slot != -1) { ... } } return -1;` gives the shared `li v0,-1`.
  - The key is stored straight into D8E4 and the function returns `D8E4[slot]`, which CSE turns into the stored
    value. Computing the key into a local first lets sched1 hoist it into the if/else arms.
  - Stores to different view symbols never alias, so the scheduler reorders them. The D8DA store has to come
    before the D890/D894/D888 stores in the source to come out after D888 (score 8 to 0).
  - New views: D884, D888, D8AC, D8C0, D8D2, D8D6, D8D7, D8D8, D8DA, D8E8, D93B, D93C. A local prototype
    `void inpResetMidiCtrl(u8, u8);` was added. The handle allocation at the end is
    vidMakeNewInline.
- **StartLayer** (319). New. It inlines dataGetLayer (with its
  sndBSearch), check_portamento and vidMakeNewInline. The first two are now
  non-static `inline`, and their out-of-line copies still match. Local struct
  `LayerEntry {u16 id; u8 lo; u8 hi; s8 transpose; u8 volume; s16 prio; u8 pan; pad to 12}`. What mattered:
  - The loop indexes the table (`entry = &base[i];`). With a `base++` pointer the strength reducer biases the
    pointer by 6.
  - The note clamp is a ternary written back to the same variable:
    `note = (note < 0x80) ? ((note < 0) ? 0 : note) : 0x7F;`. The prio clamp has the same form.
  - The pan clamp goes through a temporary (`if (pan >= 0) { t = 0x7F; if (pan < 0x80) t = pan; } else t = 0;
    pan = t;`), with `pan = entry->pan - 0x40; pan = arg4 + pan;` as two statements. In one expression gcc
    reassociates the -0x40 onto arg4.
  - `prio = (arg0 >> 8) & 0xFF; prio += entry->prio;`. Written as `base + entry->prio`, loop.c hoists the arg0
    byte out of the loop and it gets a spill slot. Written as `entry->prio + base`, the add operands come out
    swapped.
  - `vol = (arg3 * entry->volume) / 127;` with u8 vol.
  - `key = arg0 & 0xFF; key |= prio << 8; key |= entry->id << 16;`. This was the last v0/v1 pair (score 9 to 0);
    every one-expression form gets reassociated.
  - The two chain stores in the else branch go through the existing volatile D890/D894 aliases, so that they keep
    their order.
  - `voice = check_portamento(...); if (voice != -1) return voice;` returns the found voice, not -1.

### Draft
- **do_voice_portamento**, still score 4. The `-dflg` dumps show that both registers in question are
  block-local: the old key (HI, 2 refs over about 7 insns) and the zero-extended new key (HI, 2 refs over 1 insn).
  Local-alloc ranks quantities by the same refs/lifetime formula, so the short-lived masked key always gets v0
  first. The target's assignment needs the old key to have a register suggestion (a copy to or from a hard reg),
  or the masked key to be global. Moving the D93D store next to the read makes no difference, because sched1
  moves it back down before local-alloc runs. Not permuted again.

### Permuter
Started on macStart and on StartLayer. Both base scores were again nonsense (16800 for a
check_func score of 27), so both runs were stopped early. Both functions were then matched by hand.

### Tricks found in this pass
- **RTL dumps.** Run the file through cpp, then run `cc1n64.exe` (under wibo, with the check_func flags) plus
  `-dflg`. That writes `a.i.flow`, `a.i.lreg` and `a.i.greg` next to the input. The `.lreg` dump prints, for each
  pseudo, "used N times across M insns" and whether it is block-local. The `.greg` dump starts with
  ";; N regs to allocate: ..." in priority order, then each pseudo's conflicts and preferences, then the final
  "Register dispositions". This turns regalloc guessing into arithmetic: priority =
  `floor_log2(refs) * refs / live_length`. A pseudo whose preference sits in `regs_someone_prefers` is avoided
  by every other pseudo allocated before the one that prefers it.
- **Loop depth as a weight.** `do { } while (0)` (and any loop) multiplies the reference counts of everything
  inside it by the loop depth. Nesting raises one pseudo's priority without changing a single instruction.
- **Expressions split into statements.** Building a value in several statements (`key = a; key |= b; key |= c;`
  or `x = p - k; x = y + x;`) stops fold from reassociating it, which changes both the operand order and the
  register choice.

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `mcmdRandomKey` (107; their file is model_animation.c): matched under our gcc 2.7.2 -O2, old score-27 draft
  removed. What mattered: u8 k1/k2, s16 intermediates with nested ternary clamps, reading the command as `u32`
  words through one `cstep` pointer, `sndRand()`, and the whole result built in one expression.
- Tier B and C functions were not attempted.

## Legitimacy fixes

`setEchoConfigIfSynthActive` takes the song config and passes it to `setEchoConfig` (and so to `configureEchoDelayLine`). `sndFXStart` takes `u16`. `musyxInitVoiceFromSample` is declared in `main/8F970.h` as `(s32, void *, u8)`. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Audit fixes, 2026-11-29

- **C9** `mcmdIfKey` / `...Thirty`: the permuter fake match (an `if (arg0)` whose else
  branch dereferenced the NULL voice) is gone. The command is now read the MusyX way, as a `MacroStep` of two `u32`
  words: level `(u8)(para[0] >> 8)`, target macro `(u16)(para[0] >> 16)`, step `(u16)para[1]`, through one shared
  inline `macroGotoStep`. That alone gives the target s0 = voice / s1 = step allocation (the byte/halfword `u8 *`
  form always swapped them), and the `s32 pad[2]` had to go (the frame is 40 without it). The unused
  `gosubIfLevelAtLeast` inline was removed. Both match.
- Same shape brought **`mcmdIfRandom`** to a match (the old score-17 draft is deleted): level is
  `sndRand() & 0xFF`; a `(u8)` cast or a `u8` local schedules the rand store earlier (score 14).
  `mcmdIfModulation` already matched with `jumpToMacroTable` and was left alone.
- **C7** `salMalloc`: blocked on `include/main/musyx_synth.h` (included by 12 files). The asm is
  `jal rs_malloc` with `move a1,zero` and `v0` left untouched, so the real function is
  `void *salMalloc(u32 size) { return rs_malloc(size, 0); }`. Checked with the header line changed to
  `void *salMalloc(u32);` (in a temporary copy): `MATCH`, `OBJECT MATCH`. There are no callers in the ROM
  (no `jal`, no stored pointer, no `%hi/%lo` pair), so the header change affects no other file. Until then the old
  `void (void *)` form stays.

## Depth pass, wave 4 (d84830)

Final state: `OBJECT MATCH`, 158 functions in C, 6 still in assembly (the 3 drafts below, macHandleActive,
synthHandleVoices and `fake_func_8008ED6C`).

### Matched
- **do_voice_portamento** (237, was score 4). The last v0/v1 pair, the old key (`lhu D8D4`) against the masked
  new key, came from local-alloc priority. Both are block-local, and the masked key (2 refs over 1 insn) always
  outranked the old key. Six nested `do { } while (0)` around `oldKey = D8D4_v[i]` raise the old key's weighted
  reference count (refs times loop depth) above it. Five are not enough. Loops around the later `D93D = oldKey`
  store do nothing; they also act as scheduling barriers and reorder the block. After the loop the code still reads
  `D8CF[i]` with `i == synthInfoVoiceNum`, which is what the target does (one past the last active voice).
- **mcmdSendKeyOff** (52, was score 10). The command is read through `MacroStep`:
  `key = unk52 + ((u8)(para[0] >> 8) << 8) | ((u16)(para[0] >> 16) << 16)`. gcc narrows these to the target's
  `lbu 2` / `lhu 0`, and that alone fixed the v0/v1 pair. The `s32 pad[2]` in the `SendSingleKeyOff` inline then
  made the frame 8 bytes too big (24 against 16), so it was removed. This function is its only user.
- **synthStartSound** (304, new). The signature is `(u32 key, u8 note, u8 vol, u8 pan, u8 midi,
  u8 midiSet, u16, u16, u8, s16)`. The local prototype that said `(s32, u8, u8, u8, s32 x6)` was removed: the
  definition now comes first, and synthFXStart still matches. What mattered:
  - `dataGetKeymap` is now non-static `inline` (its out-of-line copy still matches). The target
    inlines it, with sndBSearch, into the 0x4000 case. That loop takes s0-s4, which is why seven
    of the parameters live in stack slots in the target: they are spilled, not addressable.
  - Local struct `KeymapEntry {u16 id; s8 transpose; u8 pan; s16 prio; u8 pad[2]}` (8 bytes).
  - The first prio clamp goes through a temporary (`if (prio >= 0) { p = 0xFF; if (prio < 0x100) p = prio; }
    else p = 0;`). The second is the usual nested ternary. The key is rebuilt in three statements.
  - `idx = note & 0x7F` is computed once, then `table[idx]` is used everywhere except
    `n = (note & 0x7F) + table[idx].transpose`, which the target recomputes. That balance also decides which
    values are spilled: with idx used for n too, `note` is spilled; with no idx at all, pan and note swap s7/fp.
  - The pan is computed as `p = table[note].pan - 0x40; p += pan;` (the original indexes with the unmasked note
    here, as the target does), then clamped with `if (p < 0) pan = 0; else if (p >= 0x80) pan = 0x7F; else
    pan = p;`, all inside `if (!(table[idx].pan & 0x80)) {...} else pan = 0x80;`.
  - Use `table[idx].id` directly. A `struct KeymapEntry *e = &table[idx]` local swaps the operands of one addu.
- **inpResetMidiCtrl** (373, new). It starts with two loops of the form
  `for (i = 0; i < 0x86; i++) D_801440C8[set][chan][i] = 0;`, which index the 3-D array directly. Through a
  pointer, the loop runs backwards or the base is added in the wrong place. After that come ten inlined
  inpSetMidiCtrl stores, then inpSetMidiLastNote(chan, set, 0xFF) and inpSetMidiPortState(chan, set, 0).
  Each is a static inline copy, so that every block re-masks its u8 arguments.
  - In the target, the stores to the default records each go through their own symbol (`D_main_bss_80140A17`,
    `..1A`, `..50`, `..51`, `..6B`, `..90`, `..91`, `..93`, `..94`, `..95`, each `fx_ctrl + field`).
    These are declared as `u8 [][134]` views. The inline `resetMidiCtrlInline(ctrl, chan, set, value)` picks the
    view with a `switch (ctrl)`, which folds away for the constant argument. Passing the view as a pointer
    parameter does not work: the address is materialised in a register.
  - The inpSetMidiLastNote copy needs a `u8` value parameter. With `s32`, the 0xFF value is CSEd with the 0xFF
    compare constant.

### Drafts
- **synthIsFadeOutActive** (21), score 12 -> 10. The draft is now the form with two early returns. In the
  target, local-alloc puts the B2C byte in a0 and the B24 word in v1, and the offset lands in a1, so v0 = 0 stays
  live through both tests. That needs a hard-register v0 set before the first branch. Every form tried leaves v0
  free in the RTL: an `&&` chain, a ternary, if/else, nested ifs, early returns, `r = 0` first, `u32` and `s32`
  return types, `(u32)x >> 31`. The B24 load then takes v0, and the second return needs `beqzl ...; move
  v0,zero`. The permuter's scores are meaningless here too (base 445 for a score-10 draft).
- **inpGetInputValue** (162), score 16 -> 10, now the right length. Both bipolar clamps in the
  combine switch are written out as `if (value < -0x2000) v = -0x2000; else if (value >= 0x2000) v = 0x1FFF;
  else v = value; value = v;`. The earlier inline and `>=` forms keep one extra insn. What is left is in case 2's
  clamp. The target jumps (`bnezl`) into case 1's `-0x2000` arm, so cross-jumping merged the two then-arms, and
  it tests `value < 0x2000` with 0x1FFF preset. Tried without a match:
  - about 40 clamp forms, paired between cases 1 and 2: if/else in both orders, ternaries, preset forms and the
    clampBipolar inline.
  - all six case orders. With case 2 first the `bnezl` appears, but the layout is then wrong.
  - a shared `goto clamp` tail. It comes out shorter, because nothing is duplicated.
  The permuter run was useless (base 1065).
- **voiceAllocate** (224), score 102 -> 20, now the right length. What moved it:
  - The whole body sits inside `if (D_main_bss_8013ACF4_nv == 0) { ... } return -1;`, so the early exit shares
    the final `li v0,-1`.
  - The second loop reuses `keyBest` as its best variable; the target has it in t2 in both loops.
  - The second loop's compare is `best == -1 || AE[i] < AE[best] || (AE[best] == AE[i] && A8[best] > A8[i])`,
    and the final block is `if (keyBest != -1 && arg0 >= AE[keyBest]) return keyBest;`.
  - Six nested `do { } while (0)` around `groupBest = i;` and `keyBest = i;` weight the loop index above its
    0x17C offset (t0/t1). One `do { } while (0)` around block 1's `arg0 >= AE[keyBest]` test lifts arg0 over the
    loop-bound copy (t8/t9); their priorities differed by 1%.
  - isVoiceLowerPriority's age compare is now `A8[b] > A8[a]` (only this draft uses it), which moved the best
    offset into a0.
  What is left is inside the inlined compare: AE[i] and AE[best] land in v1/v0 (the target has v0/v1), and the A8
  pair is loaded best first. In the `.greg` dump both AE pseudos are global with equal refs, and AE[best] wins on
  its shorter life. Ten inline variants did not change it: operand order, locals, u8/u32 temps, and loops inside
  the inline (these break the block structure).

### Needs the orchestrator
- `synthStartSound`: `src/main/song_sequencer.c` still declares it locally as
  `(s32, u8, u8, u8, s32, s32, s32, s32, s32, s32)`. The real signature is
  `s32 synthStartSound(u32, u8, u8, u8, u8, u8, u16, u16, u8, s16);`. It belongs in
  `include/main/musyx_synth.h`; song_sequencer.c needs re-checking after that.
- The ten field symbols listed under inpResetMidiCtrl (`D_main_bss_80140A17` and the rest) exist only
  because splat named `%lo` offsets into fx_ctrl. If they are removed, or reloc_addrs points them at
  `fx_ctrl + n`, inpResetMidiCtrl can call the existing `setMidiCtrlInline` and drop the
  switch and the views.

### Tricks found in this pass
- Loop-depth weighting works for local-alloc too (do_voice_portamento). A block-local qty's priority is
  `floor_log2(refs) * refs / lifetime`, with refs weighted by loop depth. Wrapping only the defining statement in
  loops raises one qty above another without moving any instruction.
- In gcc 2.7.2, a parameter that sits in a narrow stack slot is a spilled pseudo, not an addressable one. The
  pattern is `lbu t0,0xA3(sp); sb t0,0x3F(sp)` at entry, then a reload before each use. Look for an inlined loop
  that takes the saved registers.

## Depth pass (2026-11-30)

Final state: `OBJECT MATCH`, 159 functions in C, 5 still in assembly (the 2 drafts below, macHandleActive,
synthHandleVoices and `fake_func_8008ED6C`).

### Matched
- **inpGetInputValue** (162, was score 10). Two changes to the bipolar combine switch:
  - both clamps are written with the -0x2000 arm last:
    `if (value >= -0x2000) { if (value < 0x2000) v = value; else v = 0x1FFF; } else v = -0x2000; value = v;`
  - the cases are in the order 0, 1, 2 (case 0 first).
  Why (worked out from `-dgJ` dumps): cross-jumping happens only in jump2 (after reload). For an unconditional
  jump it first tries to match the code that falls into the target label (one matching insn is enough), and only
  then other jumps to the same label (two matching insns needed). A one-insn then-arm (`v = -0x2000`) can only be
  merged into a copy that falls into the label. With the natural orientation both -0x2000 arms end in jumps, so
  they are never merged (score 16, one insn too many). With case 0 last, case 1's tail is cross-jumped into case
  0's `value = v` before case 2's is, which leaves the two then-arms jumping to two different labels at the same
  place. The script that tried all 6 case orders x 3 clamp orientations per case is in the scratch folder
  (`genvm4.py`); only "both reversed, order 0/1/2" (and 1/0/2) matches.

### Drafts
- **synthIsFadeOutActive** (21), score 10 -> 8. New draft: `r = 0; if (B2C != 4) { r = B24; if (r != 0)
  r = B20 < 0; } return r;`. Reusing `r` for the B24 value makes it global and puts the offset in a1 as in the
  target. What is left: in the target the block-local regs of blocks 0 and 1 all avoid v0 (the 4 constant in v1,
  the B2C byte in a0, B24 in v1), so v0 = 0 is live from block 0 to the return. Local-alloc runs before
  global-alloc and only avoids a hard register that is live in the block, so this needs a hard `v0 = 0` in
  block 0 of the RTL. Returns of a non-constant go through a pseudo in this compiler (checked in the `.rtl`
  dump: `return a && b && c` sets a pseudo, then `v0 = pseudo`). jump.c's "if (...) x = a; else x = b;" ->
  "x = b; if (...) x = a;" transform allows hard registers on MIPS, but needs the conditional jump directly before
  a single `x = a` insn, which the B24 test in between rules out. Tried about 35 forms: early returns, `&&`
  chains, ternaries, goto, do/while(0) with break, switch, `inline` on the function, return types
  u8/s8/u16/s16/s32 (through a local `#define` around the header), r as u32/s32, a second temporary.
- **voiceAllocate** (224), unchanged at score 20. In the `.greg` dump the AE[i] pseudo (3 refs, life 4) loses
  to AE[best] (3 refs, life 3), so AE[best] takes v0. To flip them AE[i] needs at least one more weighted
  reference. Tried: u8/s32/u32 locals for either value, the values as inline parameters (also with the parameter
  reassigned), the result computed before the test, `==` tested first, a ternary, `A8[a] < A8[b]`. Any loop
  inside the inline (a do/while(0) around the AE[i] load or around a copy of it) makes loop.c turn A8[i] into its
  own giv (+2 insns, score 98-115). Not permuted again; the structure is unchanged.

### Needs the orchestrator
- Nothing new.

## MusyX reference (2026-12-04)

A decompiled GameCube MusyX (AxioDL/musyx, CC0) is cloned at `~/rs64_work/musyx_ref` in WSL. Read it for structure
only; write our own C and rename nothing in a matching change. The field map and the owner decisions are in the
"MusyX wave" entry of the decomp repository's `docs/HISTORY.md`:
- voiceAllocate is the ancestor of `voiceAllocateFind` (`src/musyx/runtime/synthvoice.c`).
- macHandleActive is `macHandleActive` (`synthmacros.c`).
- `synthVoice` + i * 0x17C is `synthVoice[i]`.

## Depth pass, giant: macHandleActive (2026-11-30)

Final state: `OBJECT MATCH`, 159 functions in C, 5 still in assembly. macHandleActive (871 insns) is a new draft at
score 104 (869 insns). 44 of the diff rows are relocation names only; the real differences are two layout and
scheduling details, listed below.

### How the draft is built
- The function is MusyX's `macHandleActive`: a `do { copy the step into cstep; switch (op & 0x7F) {...} } while
  (!(done & 0xFF))` loop. `cstep` is the static `cstep` (declared `extern MacroStep`). Almost every case
  is one of this file's op functions, inlined. Those functions are now non-static `inline` (their out-of-line copies
  still match): mcmdEndOfMacro, ReturnFromGosub, GosubLoopCounterFiftyFour/Thirty, GosubModulatorLoop,
  GosubRandomLoop, Gosub, GosubAltReturnFrame, mcmdUntrapEvent, LoopRandomCount, KeyOffByNote,
  AddPitchBend, mcmdSetAgeCounter, SetPitchBendGlide, AddKeyByte, mcmdSetPriority,
  StoreGlobalRegister, mcmdSetPitchWheelRange, KeyOff, setChannelFlag24Bit80, SetProgramTableValue,
  StartPitchEnvelope, SetVolumeRamp, SetPitchRelativeToNote, soundMacroSetFlagBitVibrato/Tremolo,
  inpInit, inpGetMidiLastNote, inpSetMidiLastNote. Calls stay calls where the target has a `jal`
  (wait, key-on, ADSR, volume, volume ramp, sample keymap, the sweeps, pitch target, pan sweep, seqCmdHandler4x).
  The init block's channel-parameter store uses the existing `setMidiLastNoteInline` (u8 value: `lbu 0x53`).
- The voice is a local `struct UnkChannelVoice` with the fields the giant uses directly (`unk67` is the low byte of
  the word at 0x64; `lfo[2]` are the 12-byte entries at 0x164).
- The ops whose out-of-line copies return a byte (`soundMacroOpWaitTicks` with `& 0xFF`, `mcmdPitchSweep`
  returning `u8`) are split into `static inline` s32 bodies (`waitTicksInline`, `startVibratoInline`) that the giant
  calls; the out-of-line wrappers keep the mask and still match. With the masked versions, cases 4/7/0x1D/0x1E do not
  share the `mcmdWait` tail.
- cstep reads that must stay after a voice store are struct reads (MEM_IN_STRUCT): StartPitchEnvelope, SetVolumeRamp
  and StartVibrato now read the step through `MacroStep *` (`(u16)(step->para[0] >> 16)` and so on). Through
  `u8 *`/`u16 *` the loads were scheduled above the voice stores.
- The frame (vars = 72) comes from the `(u8)(step->para[0] >> N)` narrowings. In gcc 2.7.2 a narrowed struct-word
  read that is compared, with the same word also read in full, leaves an unused 8-byte stack slot, and an inlined
  function brings its slots into the caller. GosubModulatorLoop, StoreGlobalRegister and SetPitchRelativeToNote now
  read their step that way, and their `s32 pad[2]` hacks are gone (their out-of-line frames are unchanged). Cases 2,
  3 and 0x13 give 8 bytes each, case 9 gives 16, case 0x50 (the addressable `val`) 8, those three 24.
- LoopRandomCount's `unk6C = 0` path returns directly (`return 0;` instead of `goto end`).
- Loop top: `C448++` first, then `word = cur->para[0]; cstep.para[0] = word;`. loop.c moves a loop-invariant
  `(set reg (symbol_ref))` when `61 * savings * life >= real insns` (61 measured for this compiler in a loop with
  calls; this loop has 658 insns). With the natural order the `&cstep` register lives 14 luids and is hoisted into s2
  (one more saved register, and para[1] is then stored through it). This order cuts its life to 10.

### What is left
- The `default: done = 0` block. In the target it is last (C8E4, falling into the loop test), and the other cases'
  `done = 0; break` tails are cross-jumped into case 5's copy (C140), not into the default. Written last, jump2
  cross-jumps them all into the default's fall-through (score 151, 841 insns). Written anywhere else (every position
  tried, all identical) it is merged into C140 itself (score 104, two insns short). `done = 0` before the switch
  instead (MusyX's `ex = FALSE`) gives the C140 layout, but dbr puts the `move a0,zero` into the bounds check's delay
  slot (score 119). Also tried: `continue` in the default, a dead store after the switch, a `u8` done, a `while`
  loop, a goto loop. The build-check fork needed an `asm volatile("")` in the default here.
- `lui a0,0x4000` (the 0x4000AC44 for unk60) is scheduled before the unkBB/unk24 loads instead of after them. Moving
  the unk60, unkBA and unk24 statements to every position in the store block changed nothing (60 orders, scripted).
- No permuter run: what is left is layout, and this file's permuter base scores are meaningless (jump tables).

### Needs the orchestrator
- `reloc_addrs.txt`: splat names `%hi`/`%lo` offsets into cstep as their own symbols (`D_main_bss_8013ACC1`, `..C2`,
  `..C4`, `..C5`, `..C6`, `..C7`); only macHandleActive uses them. These 44 lines fold them:
```
rom:0x8CB3C reloc:MIPS_HI16 symbol:cstep addend:+0x4
rom:0x8CB40 reloc:MIPS_LO16 symbol:cstep addend:+0x4
rom:0x8CB8C reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CB90 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CBBC reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CBC0 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CBF0 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8CBF4 reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8CC0C reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CC10 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CC40 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8CC44 reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8CC9C reloc:MIPS_HI16 symbol:cstep addend:+0x4
rom:0x8CCA0 reloc:MIPS_LO16 symbol:cstep addend:+0x4
rom:0x8CCD0 reloc:MIPS_HI16 symbol:cstep addend:+0x4
rom:0x8CCD4 reloc:MIPS_LO16 symbol:cstep addend:+0x4
rom:0x8CD48 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8CD4C reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8CD94 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8CD98 reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8CDCC reloc:MIPS_HI16 symbol:cstep addend:+0x5
rom:0x8CDD0 reloc:MIPS_LO16 symbol:cstep addend:+0x5
rom:0x8CDFC reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CE00 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CEE0 reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CEE4 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CF18 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8CF1C reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8CF34 reloc:MIPS_HI16 symbol:cstep addend:+0x1
rom:0x8CF38 reloc:MIPS_LO16 symbol:cstep addend:+0x1
rom:0x8CFE4 reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8CFE8 reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8CFEC reloc:MIPS_HI16 symbol:cstep addend:+0x7
rom:0x8CFF0 reloc:MIPS_LO16 symbol:cstep addend:+0x7
rom:0x8D0B8 reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8D0BC reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8D0F4 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8D0F8 reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8D280 reloc:MIPS_HI16 symbol:cstep addend:+0x6
rom:0x8D284 reloc:MIPS_LO16 symbol:cstep addend:+0x6
rom:0x8D2F8 reloc:MIPS_HI16 symbol:cstep addend:+0x2
rom:0x8D2FC reloc:MIPS_LO16 symbol:cstep addend:+0x2
rom:0x8D3C0 reloc:MIPS_HI16 symbol:cstep addend:+0x4
rom:0x8D3C4 reloc:MIPS_LO16 symbol:cstep addend:+0x4
```
  After the re-split the draft still has the default-block and `lui` differences, so it stays a draft.

### Tricks found
- gcc 2.7.2 loop.c hoists a symbol-address set when `61 * savings * life >= real insns` (61 for this compiler in a
  loop with calls; read `life` in the `-dL` dump). Loading the source into a local before a struct store moves the
  address set later and shortens its life.
- An unused 8-byte frame slot per `(u8)(p->word >> N)` comparison (with the full word also read) explains `s32 pad[2]`
  hacks in 2.7.2 files; inlining carries the slot into the caller.

**Orchestrator (2026-11-30):** the 44 addend lines went into `reloc_addrs.txt`; after the re-split `macHandleActive` scores 60 (the default-block cross-jump and the early `lui 0x4000` remain; the draft note is updated).

## Depth pass, giant: synthHandleVoices (2026-11-30)

Final state: `OBJECT MATCH`, 159 functions in C, 5 still in assembly. synthHandleVoices (1005 insns) is a new draft
at **score 2**: the code is identical, and the only difference is the name of one `%hi`/`%lo` pair (below). The
build-check fork has no lead (it is `INCLUDE_ASM` there too, in `model_animation.c`).

### How the draft is built
- MusyX's per-frame voice handler: for each voice, macro tick (`macHandleActive`), then (unless `unkB9`) the two
  LFOs, vibrato, the two pitch sweeps, pedal/portamento flags, attack/stop/0x40000 events, the volume (0x8000) and pan
  (0x10000) sweeps, portamento glide, pitch bend, vibrato depth, pitch, volume/pan/surround/fx; then the 32 faders.
- `sv = (struct UnkChannelVoice *)&synthVoice[i];` at the top of the body. loop.c reduces this long-lived
  DEST_REG giv into s5 (initialised `move s5,fp`), while the short-lived `&synthVoice[i]` arguments of the inlined
  modulator calls stay `addu aN,s1,fp`. An explicit `sv++` pointer biv instead loses the `fp` hoist and reduces
  `sv + 0x150` into a saved register of its own.
- `inpGetVolume..Eight` and `refreshVoicePlaybackRate` are now non-static `inline` (their
  out-of-line copies still match); the target inlines them (`andi 0xFFFF` after each call). Accesses the target makes
  through `sv` (0x24, 0x94, 0x98, 0x70, 0x9C, rec 2 and rec 8) use `sv`; the rest use the field views.
- New views (all `UnkPool*`, stride 0x17C): D8AF, D8B0, D8B8, D8BC, D8C4, D8C8, D8EE, D8EF, D8F4, D8F8, D8FC, D900,
  D901, D90C, D910, D924, D928, D930, D934, D93A, D9E4; faders B34/B38/B3C; `synthTrackVolume[]`.
  `D9E8`/`D9EC` are retyped to `UnkPoolLfoWord`/`UnkPoolLfoHalf` (two 12-byte LFO entries), and
  synthInit now writes `.e[0].unk0` (still matches). Through a pointer cast the LFO loop got pointer givs.
- `SynthVoice` gained `sweepOff[2]` (0x44), `sweepNum[2]` (0x4C), `sweepAdd[2]` (0x84), `sweepCnt[2]` (0xAC);
  `UnkChannelVoice` gained `unk70` and `unk9C`. The fader struct definitions moved above the giant (unchanged).
- What mattered, in order of score (316 -> 2):
  - nested ifs for `!(flags & 0x1000)` / `!(flags & 0x10)` and for `(flags & 0x80)` / `!(flags & 0x4000000)`; with
    `&&` fold merges each pair into one mask test.
  - `goto noBend` when bend is on and the MIDI channel is 0xFF; `bend = 0x2000` is not threaded past the test.
  - `frac = bend & 0x7F` before the computeNoteRatePair call (kept in s0), and `bend` reused for the product.
  - `s32 v = scaleByPitchTable*()`: the target masks the call result once and never again.
  - the portamento glide as a `static inline` with a local `r` assigned in both arms (gives `move s2,v1` at the join).
  - the pitch and volume modulator results in their own locals (`mp`, `mv`) before the multiply: the target masks
    them before the other operand is shifted, with the operands in the original order.
  - `flags = D8A4[i]` re-read after each if-block at the join, not inside the then-block: the reload must stay after
    `gSynthVoiceStopsThisFrame++` (a struct-view load and a scalar global store never conflict in 2.7.2). jump threading
    still skips the reload on the paths that did not store, as in the target.
  - `(s16)(fader.unk00 >> 16)` for the `lh` fader volume reads (a constant index through `*(s16 *)&` materialises the
    base).

### Needs the orchestrator
- `reloc_addrs.txt`: the sweep loop's address pair is `synthVoice + 0x4C` in the original (cse anchors the four
  sweep field addresses on it); splat names it `synthVoiceSweepNum0` because synthInit indexes that field.
  These two lines fold it, after which the draft should match (code identical now):
```
rom:0x8D800 reloc:MIPS_HI16 symbol:synthVoice addend:+0x4C
rom:0x8D804 reloc:MIPS_LO16 symbol:synthVoice addend:+0x4C
```
  Writing the loop through the D8CC view (or the four separate views) cannot give one anchored base; so the draft keeps
  the pool-symbol form.
- macHandleActive's draft is unchanged at score 60 with the struct changes.

## Reloc fix applied (2026-12-01)

The two `reloc_addrs.txt` addend lines went in. The `synthHandleVoices` draft then matched as written: **MATCH**.

## Depth pass (2026-12-03)

**synthIsFadeOutActive: MATCH (21).** Write `if (a && b && c) { return 1; } return 0;`. A constant return sets v0
directly, but a returned expression (`return x < 0;`, `return flag;`) goes through a pseudo in gcc 2.7.2
(expand_assignment does not move straight into the return register). jump.c then turns the last test plus `return 1`
into the `srl` store-flag, with v0 = 0 live from the first test.

**voiceAllocate: MATCH (224).** Two tricks decided it:
- **No-op branch in the `isVoiceLowerPriority` inline.** `if (AE[a] != 0) return AE[a] < AE[b]; return AE[a] < AE[b];`
  has identical arms that jump2 merges away. The test adds references to the AE[a] byte before register allocation,
  which raises its priority above AE[b]'s, so AE[a] gets v0.
- **Loop-depth weights (`LOOP_WEIGHTn` macros, nested `do { } while (0)`).** Flow weights each reference by loop
  depth, and each level raises a pseudo's allocation priority without changing the code.
  - Weighted stores: `groupBest = i` and `keyBest = i`, 18 levels each. 18 to 20 levels match; 17 and 21 do not.
  - Smaller weights go on the A8[a]/A8[b] loads in the inline and on the arg0 test (arg0 in t8, above the loop
    bound in t9).

**macHandleActive: unchanged, score 60.** Two things still differ:
- **The `lui a0,0x4000` schedule.** It is understood but not fixed.
  - Cause: the unkBB and unk24 loads are pseudos set exactly once, so sched1 gives them "register birth" priority
    (7f000001), and they beat the lui.
  - Fix for the schedule: load both into locals that are set twice (`b2 = voice->unkBB; f2 = voice->unk24;` before
    the unk60/B4/BE stores, then `b2 &= 0xFF; voice->unkBA = b2; f2 &= 8; voice->unk24 = f2;`).
  - Why it is not kept: local-alloc then gives BB v1, 24 a0 and the constant a1, where the target has BB a1, 24 v1
    and the constant a0. That scores 66.
  - Variants tried, all still 64 to 71: about 80, covering b2 types, load order, `&` placement, the constant as a
    variable, loop weights on the constant and `f2 &= 8`, and reusing a u8 temp with unk5A (62).
- **The default case.** The target keeps `done = 0` last, at C8E4, falling into the loop test, and nothing is
  cross-jumped into it. Every "default last" C form tried gives 841 instructions, because jump2 cross-jumps it into the
  loop test:
  - `continue`;
  - `goto` past the switch;
  - cases that `continue`;
  - no default, with `done = 0` after the switch.

  Default first gives 869 (score 60). It looks as if something invisible to cross-jumping (a USE or CLOBBER) sat
  before the test label in the original, but no C form that produces one was found.

## Depth pass, wave 16: macHandleActive (score 60 -> 58)

**Result.** Still a draft, now score 58, and the only difference left is the default case's placement (2 missing
instructions, plus the jump offsets that shift by them). The file is `OBJECT MATCH`.

**Fix 1: case 0xA, outside the draft.** `mcmdIfModulation` now calls `macroGotoStep(arg0, step)`
instead of the `jumpToMacroTable` inline, which is deleted. The old inline read the step index as
`*(u16 *)(arg1 + 6)`, a plain pointer and not an in-struct access. Under gcc 2.7.2 that read could not be moved past
the `sw` to `voice->unk00`, so case 0xA's stores came out in the wrong order inside macHandleActive. The standalone
function still matches.

**Fix 2: the `lui a0,0x4000` schedule and the a0/a1/v1 registers.** The init tail is now written as:
```c
{
    u32 f2;

    word = voice->unkBB;      /* the loop's `word` local, so the pseudo is global and set more than once */
    f2 = voice->unk24;
    voice->unk60 = 0x4000AC44; voice->unkB4 = 0x2000; voice->unkBE = 0;
    voice->unkBA = word;
    f2 &= 8;
    voice->unk24 = f2;
}
```
- **Why the loads have to be set twice.** sched1 gives a SET of a live register with REG_N_SETS == 1 the
  "birthing" priority 0x7f000001. The split 0x4000AC44 constant gets REG_N_SETS = 2 from update_n_sets, so it never
  gets that priority, and set-once loads always beat the lui.
- **Why BB uses `word`.** `word` is set in several blocks, so it is a global pseudo, and global-alloc gives it the
  first free register, a1. A block-local `b2` makes local-alloc pick BB v1 / 24 a0 / const a1 (the old 66).
- **What did not work.** BB in `flags` scored 15, BB in `t` 36. Dead-store initialisers do not count as a second set.
  Sharing BB with setMidiLastNoteInline's arg0 (unk4E, also a1 in the target) scored 6 to 75, never better.

**What is left: the default `done = 0` block.**
- In the target it is last (C8E4) and falls into the loop test, yet nothing is cross-jumped into it.
- **Cross-jump rules** (gcc jump.c `find_cross_jump`, checked in the 2.8.1 source):
  - For an unconditional jump, the fall-through code is tried first, and one matching insn is enough.
  - Other jumps to the same label need at least two.
  - USE and CLOBBER insns are compared but not counted. A volatile asm sets `lose`.
- So the original must have had an insn that cross-jumping cannot see between the default's move and the test label.
- **Proof** (scratch only, not legal): default last plus `__asm__ volatile("")` after `done = 0` gives score 2, with
  only the lui rows left (before fix 2).
- **Legal sources of an invisible insn that were tried:**
  - `{ union { s32 a; u32 b; } u = { 0 }; }` in the default emits a CLOBBER. It gives 871 insns and score 10, but
    the frame grows by 8 and the code is not natural, so it was rejected.
  - `done = (word >> 31) >> 1` gets a combine-created `(use (reg))`, but it lands before the move: 870 insns, 80.
  - Nop inlines, a narrower `done` type, and `done = 0` before the switch (73: the move goes into the bounds-check
    delay slot) all failed.
- Default last without a barrier gives 829 insns, because cases 2, 3 and A get cross-jumped as well. The draft
  keeps the default first (869).
- **Lead:** the 8 unused 8-byte frame slots in the target suggest reload USEs for subregs of pseudos with no hard
  register. A pseudo like that, live into the default block, might be what supplied the USE.

Scratch (variants, RTL dump scripts, gcc 2.8.1 pass sources): `~/rs64_work/depth16_84830/`.

## Depth pass 17

**macHandleActive: unchanged, score 58.** The draft is kept as it was, with a new note. Fork lead
`build-check-fork/src/main/model_animation.c` gives no legal lead for the default block. It needs
`default: none: done = 0; __asm__ volatile(""); break;`, plus `asm volatile` barriers inside cases 3 and A and
register pins for BB/24. All of those are rejected.

What is left, with the reasons:

- **The default block (most of the score).** In the target, `done = 0` sits last at C8E4. 33 jump-table entries
  point to it, and it falls into C8E8. When the default goes last in C, jump2's `find_cross_jump` merges the
  tails of cases 2, 3 and A into it (829 insns, score 119). The default needs one insn that is invisible in the
  output but breaks the cross-jump compare.
  - Proof with an illegal `__asm__ volatile("")` after `done = 0`: **score 2**. Only the loop-top rows below
    remain.
  - A struct or union init in the default (`struct { s32 v; } s = { word };`, or `union {...} u = {0}`) leaves a
    CLOBBER-only pseudo. flow keeps it, because an insn of just a CLOBBER is not deleted, and the cross-jump is
    broken: **score 10**. But that pseudo has no hard register, so reload gives it a stack slot and the frame
    grows 104 -> 112. That is still a mismatch, and the code is not natural.
  - Where the 8 unused 8-byte slots (sp+24..+80) come from: combine's `distribute_notes` makes `(use (reg N))`
    insns for the `(u8)(step->para[0]>>8)` narrowings of the inlined macro ops. Their pseudos get no hard register,
    so each gets a reload slot. All 8 are accounted for by the frames of the standalone ops (GosubLoop* 40,
    KeyOffByNote 16, StoreGlobalRegister 8, SetPitchRelativeToNote 8). None is free for the default. A combine USE
    always lands at the start of its block (after the first label), before `a0 = 0`, so it cannot stand in for the
    barrier.
  - One route remains in theory and is untested: `done = 0; if (c) X; else X;`, where X makes a combine USE and
    jump2 then removes the duplicate arms. It would read as obvious nonsense, so it was not pursued.
- **The loop top, rows 0x314/0x320 (missed by wave 16's "only default left" claim).** The target loads `para[0]`
  into v0. Because `word` is function-scope, the draft loads it into a1.
  - A block-local `u32 w0` at the loop top fixes those rows (variant lt1). But `word` then has `reg_n_sets == 1`
    in the init tail, so the `unkBB` load is "birthing" (gcc 2.7.2 sched1 `birthing_insn_p`, priority
    0x7f000001). In backward scheduling that places it late, so `lbu a1,0xBB` lands at 0x248 after the lui, not at
    0x240. Net score: still 58.
  - Tried, to keep BB non-birthing:
    - BB into `flags` / `t` / `done`: 71 / 92 / 117.
    - `word` also for unk5A: 60.
    - `word = unk4E` before setMidiLastNoteInline: 62. Before inpGetMidiLastNote: 58.
    - A shared `b` for unk4E and unkBB (u8, u16, u32 or s32, at function or block scope): 62 or 64.
    - Statement reorders in the init tail: 58.

Scratch: `~/rs64_work/depth17_84830/`. It holds `vars/*.txt` edit sets, `score.sh` / `ck.sh`, the RTL dump
script, and `gen_p2.py`.

**Matching version (not legal under the current rules):** the draft with the default moved last, plus
`__asm__ volatile("")` after `done = 0`, plus the loop-top block-local, if the BB order can be recovered. A proper
fix would need an approved invisible-insn trick for gcc 2.7.2 jump2.

## MusyX phase 1 (2026-12-04): voiceAllocate

**MATCH (224), no tricks.** The `LOOP_WEIGHT` draft (PENDING_OWNER) and the `isVoiceLowerPriority` inline with its
no-op branch are gone. What decided it is MusyX's best-candidate shape, written out in full:

```c
if (best != -1) {
    if (AE[i] != AE[best]) {
        if (AE[i] < AE[best]) best = i;
    } else if ((u32)A8[i] < (u32)A8[best]) best = i;
} else best = i;
```

in both first-loop blocks, and in the second loop
`if (best != -1) { if (AE[i] < AE[best]) best = i; else if (AE[best] == AE[i] && A8[best] > A8[i]) best = i; } else best = i;`.

Measured with `.lreg`/`.greg` dumps (global priority = floor_log2(refs) * refs / live length; a reference inside the
loop counts 2):
- The target needs i > offset giv (i * 0x17C, 25 refs / 61-63 insns, about 1.6) > keyBest > groupBest. Without
  weights i had 22 refs / 95 insns (0.93), score 79.
- Idea 1 alone (`if (best != -1) { if (lower) best = i; } else best = i;` around the inline): i 26 refs, score 79
  (no change). The same shape in loop 2 with three stores: i 30, still 79.
- Three stores per first-loop block (the compare as nested ifs, no inline) plus three in loop 2: i 34 refs / 101
  insns (1.68) passes the giv (1.64); keyBest 40 / 132 (1.52) stays under it. MATCH.
- The nested-if compare also fixes the v0/v1 order that needed the no-op branch and the A8 weights: the two
  `sltu v0,v0,v1; beqz v0` tails are identical after reload, so jump2 cross-jumps them, and reorg puts the AE
  `sltu` in the `bne` delay slot, the exact target shape. The value-returning inline was never the source.
- Idea 2 (one struct view over `synthVoice`): loop.c turns the shared base symbol into one pointer giv
  (`lbu v0,0xB9(t0)`), 194 instructions, score 164. Dead end; no reloc change is needed.
- Duplicating `i++` into each `continue` path (while loop): loop.c duplicates the giv increment too, so the
  offset giv gains as much as i (score 60).

## MusyX phase 2 (2026-12-04): macHandleActive

**Unchanged, score 58.** Both MusyX leads are ruled out by the target itself, so the draft and its note stay as they
were. The file is still `OBJECT MATCH` (nothing in `src/` changed).

**What the target says (checked before writing C):**
- **No step guard.** The `gSynthMacroStepsThisFrame` increment at 0x8CB50 is a plain `lw / addiu / sw`. There is no
  compare against 32 (or any constant) after it, no `break` out of the loop, and the counter is not reset before the
  loop. This version predates MusyX's `if (++DebugMacroSteps > 32) break;`.
- **Every case assigns `done`; none is a plain call.** Two independent proofs:
  - The out-of-range dispatch (`beqz v0, C8E4`) goes to the default's own `a0 = 0`, and the `sltiu` delay slot holds
    `sll v0,v1,2`. With `done = 0` before the switch, that zero would sit before the dispatch.
  - `done` lives in a0 and is set after each call (`jal musyxStartVoiceRelease; ...; j C8E8; addu a0,zero,zero` for
    0x11; the call-free case 0x12 also sets a0 itself). A value set before the switch would be live across those
    calls and need a saved register; the target saves only s0 and s1.
  - The out-of-line ops that always return 0 still feed their result: case 0xC is `jal mcmdSetADSR;
    j C8E8; addu a0,v0,zero` (the same for 0xD, 0xF, 0x10, 8). In MusyX `mcmdSetADSR` is a `void` plain call. So in
    this older version every op returned a value and every case was `done = op(...)`.

**Scores (scratch `C:\Users\jeffk\AppData\Local\Temp\claude\s\113981718621\scratchpad\musyx_p2\`):**

| Variant | Insns | Score |
|---|---|---|
| Current draft (base) | 869 | 58 |
| MusyX shape: `done = 0` before the switch, no default, 23 always-0 inline ops called without `done =` | 824 | 189 (done is live across calls) |
| Same, only the 12 call-free always-0 ops made plain calls | 865 | 146 |
| `done = 0` before the switch, every case still assigning (the known case) | 870 | 73 |
| `if (++C448 > 32) break;` added | 880 | 96 |
| Default last, plain | 829 | 119 |
| Default last with `do { } while (0);` after or before `done = 0` | 829 | 119 (no effect: the loop notes and labels are skipped) |

**Why the empty `do { } while (0)` cannot be the barrier.** In `find_cross_jump` (jump.c), the walk back from the
target label skips every NOTE and CODE_LABEL (`while (i2 && (NOTE || CODE_LABEL)) i2 = PREV_INSN (i2)`), so loop
notes, block notes and labels between the default's `a0 = 0` and the loop-test label are invisible. Only a real insn
(INSN of a USE or CLOBBER, or a non-matching insn) stops it. The no-op-move-to-USE conversion in jump.c needs
`PRESERVE_DEATH_INFO_REGNO_P`, which MIPS does not define, and the reload USEs are only for broken `asm` operands. So
the barrier list from wave 17 stands: none of the approved tricks makes such an insn without a stack slot.

**Lessons for the brief:**
- Before trying a reference-source shape, read the target for its fingerprints. Here the jump-table default target,
  the delay slot of the bounds check, the saved-register set and `addu a0,v0,zero` after always-0 calls each
  settled a lead in one look, and the C experiments only confirmed them.
- A later library version is a guide to structure, not to the case bodies. MusyX's `void` ops and the step guard
  were added after this game's version.
- Labels, loop notes and empty loops cannot stop gcc 2.7.2 cross-jumping at a fall-through. Only a USE/CLOBBER insn
  or a different insn can.

**Recommendation:** close macHandleActive as "won't match without a barrier" (score 58), as the MusyX plan's stop
rule says.

## Phase 4 trick cleanup, 2026-12-06

Worker D. Every `__asm__` alias and both deep `do { } while (0)` nests are gone; the two permuter fakes stay, with
comments. The file is `OBJECT MATCH` when relocations are compared by address. The strict `check_func.py` shows three
functions that differ only in relocation names, because they now use one symbol plus an offset; see below.

| Item | Outcome |
|---|---|
| `D_main_bss_8013ACF4_nv` alias (non-volatile view) | Replaced. One `extern volatile u8 synthIdleWaitActive` (MusyX `synthIdleWaitActive`). The menus poll `sndIsIdle` (sndIsIdle) from the game thread while the audio side allocates voices. A plain declaration breaks `initMusyXEngine` (the store goes into a delay slot); the volatile read in voiceAllocate still matches. |
| `D_main_bss_8013D939_b` alias | Replaced. One `extern struct UnkPoolByte synthVoiceBlock[]`; `struct UnkVoiceSlotRecord` (the same layout) is deleted. Strict match. |
| Volatile `D8D4_v`/`D8D5_v`/`D890_v`/`D894_v` aliases (do_voice_portamento, StartLayer) | Replaced with the one pool symbol: `synthVoice[i].unk54` (new `u16` field at +0x54), `[..].unk10`, `[..].unk14`. The +0x55 byte load is the `u16` key passed to the `u8` parameter of musyxComputeNotePlaybackRate (gcc narrows the MEM to the low byte). Same base symbol means gcc sees the real overlap, so no volatile is needed. |
| 6-deep nest in do_voice_portamento | Removed. Not needed with the struct form: the plain read matches. |
| `D_main_bss_8013ACA0_u` scalar alias (mcmdStartSample) | Replaced. The seven `UnkWordBox`/`UnkByteBox` externs at 0x8013ACA0..B8 are now one `struct SynthSampleInfo mcmdStartSampleNewSmp` (MusyX `SAMPLE_INFO newsmp`, the layout of the stack record in streamed_voices_3d_audio.c). The call takes `&mcmdStartSampleNewSmp` in place of `(u8 *)&ACA8 - 8`. The rate computation is a small inline, `setVoicePlaybackRateInline` (MusyX DoSetPitch). |
| 4-deep nest in `pushEffectEventInline` | Removed with the copy. `inpAddCtrl` is written in MusyX's inpAddCtrl shape (`n = dest->count++; dest->events[n].type = ...` three times, no `ev` pointer). It matches out of line and inlined, so mcmdVolumeSelect-46 call it directly. |
| Permuter fakes (sndFXPedal, sndFXReverb) | Kept, with `// Matching trick, no legitimate form found yet` comments. |
| `justify`: `void *volatile D_main_bss_8013AF14` | Comment added. A removal test shows the target loads it twice (score 7 without volatile). No writer was found. Marked `TODO(revisit)`. |
| `justify`: two-call third argument | Marked `TODO(revisit)`. The MusyX one-call form `(flags & 0x200) == 0` and a flag local both score 20. |

**Relocation names.** do_voice_portamento, StartLayer and mcmdStartSample now relocate
against `synthVoice+0xNN` and `mcmdStartSampleNewSmp+0xNN`, where the reference object has splat's per-address
names (`synthVoiceCurNote`, `D_main_bss_8013ACA8`, ...). The addresses are the same: both name sets are defined at
those addresses in `build/tyler.elf.map`, so the ROM bytes do not change. The strict check passes after the next
full build, hash check and `--snapshot`. These are C functions, so `reloc_addrs.txt` needs no change. Verified with
a copy of `check_func.py` that maps `D_[main_][bss_]XXXXXXXX` names to their address before comparing.

**Why the permuter fakes stay.** In the `-dL` dump, loop.c reports 123 real insns for the loop with the fake. The
always-true `if (synthVoiceId)` and its duplicate arm survive until after loop.c, so the move of the
loop-test `-1` (life 1, savings 1) is "not desirable". Without the fake the loop has 87 insns, and the `-1` is
hoisted into t3 (score 6). These shapes give score 6 or worse:
- MusyX synthFXSetCtrl (`if (vid == id) {...} else return/break`);
- a `for` loop;
- the loop in an inline helper called between the mutex calls (score 25-28).

A legitimate form needs about 26 more pre-loop insns that later passes delete.

**Reusable:**
- Per-field symbols (`D_main_bss_8013D8xx`) for one struct array make gcc 2.7.2 treat neighbouring fields as
  independent. Indexing the real base symbol (`synthVoice[i].field`) restores the alias relation that the
  volatile views were faking. That can also remove loop-weight nests. The strict check then differs only in
  relocation names, so compare by address.
- gcc 2.7.2 forces the constant address of a global *struct member* into a pseudo (`memory_address` through
  `change_address`). A scalar global's DECL_RTL is used directly. When one field is read twice in an extended block
  around a call, CSE shares that pseudo, and the address lands in an s-register. A statement inside a small inline
  ends the block at the inline's return label, so each read gets its own `lui`.
- Writing `dest->events[n].f` three times, rather than through an `ev = &dest->events[n]` pointer, changes the global
  allocator's order as much as a 4-deep nest did.

## Trick investigation, 2026-12-06

**Outcome: removed.** sndFXPedal and sndFXReverb no longer have the always-true
`if (synthVoiceId)` / `if (synthVoiceCFlags)` with a duplicated arm. Both now call a new static inline
`inpSetMidiCtrl14(ctrl, channel, set, u16 value)`, under MusyX's own name (the GameCube dispatch:
`ctrl < 0x40` gives an MSB/LSB pair at `ctrl & 0x1F` / `+0x20`, `0x80/0x81` and `0x84/0x85` a pair at `ctrl & 0xFE`
/ `+1`, every other controller the MSB `value >> 7`), with the 7-bit value passed as `arg1 << 7`. For controllers
0x40 (pedal) and 0x5B (reverb) the dispatch folds to one store of `arg1 & 0x7F`, the same bytes as before. Both
functions MATCH and the file is `OBJECT MATCH`.

**Mechanism (gcc 2.7.2 loop.c, `move_movables`).** A movable is moved when
`threshold * savings * lifetime >= insn_count`, with `threshold = 2 * (1 + n_non_fixed_regs)` for a loop without
calls, and `threshold -= 3` after every movable actually moved ("the more regs we move, the less we like moving
them"). Here the start value is 120. The loop-test `-1` (life 1, savings 1) is considered last:
- plain 7-bit setter: 87 insns, 4 moves before it, threshold 108 >= 87, so it is hoisted into t3 (score 6);
- old trick: 123 insns, 4 moves, 108 < 123, not hoisted;
- 14-bit setter: 97 insns, but the value arithmetic (`<< 7`, u16 truncation, `>> 7`, `& 0x7F`) adds hoisted
  invariant chains, 9 moves, threshold 93 < 97, not hoisted. Match.
- `(u16)(arg1 << 7) >> 7` passed to the 7-bit setter: 95 insns, 8 moves, threshold 96 >= 95, hoisted (score 6).

The threshold was measured first by padding the loop with junk stores (moved at 107 insns, not at 109) and the `-3`
rule then confirmed against the gcc 2.95 loop.c source, which has the same code.

**Forms tried (trick-free), score of sndFXPedal:**
| form | loop insns | score |
|---|---|---|
| plain (trick deleted) | 87 | 6 |
| `result = 0; arg0 = next;` duplicated into both arms | 94 | 6 |
| unlock-and-return inside the loop on the id mismatch (loop.c moves the exit block out of the loop, so no call is left in it) | 87 | 6 |
| `while (arg0 != -1 && D8E4[arg0 & 0xFF] == arg0)` | 88 | 11 |
| `(u16)(arg1 << 7) >> 7` with the 7-bit setter | 95 | 6 |
| 14-bit setter with `arg1 << 7` | 97 | **0** |

The permuter was not needed. A side check: sndFXModulation (controllers 1 and 0x21 with `arg1` and 0) is
not this setter with `arg1 << 7` (size 182 against 177, score 172), so it keeps its two explicit calls.

**Reusable:** when a loop-invariant constant is hoisted but must not be, count the movables moved before it, not
only the loop size: every move lowers loop.c's threshold by 3, so extra invariant work in the loop body (which the
target's hoisted prologue absorbs) can tip a late movable to "not desirable" with fewer insns than padding needs.

## Naming pass, 2026-12-07 (wave 5)

Names and comments only; the file stays `OBJECT MATCH`.

- **Voice views.** Every `Unk*Voice` struct (and `SynthVoice`) is a partial view of the 0x17C-byte MusyX
  `SYNTH_VOICE`, so each field now has the SDK name of its offset: `addr` 0x00, `curAddr` 0x04, `retAddr` /
  `retCurAddr` 0x08/0x0C (the one-deep gosub return), `child` / `parent` 0x10/0x14, `vidList` 0x18,
  `trapEventAddr` / `trapEventCurAddr` 0x1C/0x20, `cFlags` 0x24, `age` 0x28, `ageSpeed` 0x2C, `prio` 0x2E,
  `track` 0x2F, `volume` 0x30 (`volumeHi` in the u16 views, `volumeInt` for the byte at 0x31), `orgVolume` 0x34,
  `panning` 0x38 (`panningInt` 0x39), `panDelta` 0x3C, `wait` 0x40, `sweepOff0/1` 0x44/0x48, `sweepNum0/1`
  0x4C/0x4D, `midi` 0x4E, `midiSet` 0x4F, `fxFlag` 0x50, `orgNote` 0x52, `curNote` 0x54, `setupVol/Pan/Midi/
  MidiSet/Track` 0x56-0x5A, `sampleAddr` 0x5C, `sInfo` 0x60, `id` 0x64 (`idSlot`, its low byte, at 0x67 is the
  hardware voice index), `macroId` 0x68, `loop` 0x6C, `pbLowerKeyRange` / `pbUpperKeyRange` 0x6E/0x6F, `curPitch`
  0x70, `vibCurTime` 0x74, `vibPeriod` 0x78, `vibCurOffset` 0x7C, `vibKeyRange` / `vibCentRange` 0x80/0x81,
  `sweepAdd0` 0x84, `envDelta` 0x8C, `envTarget` 0x90, `portTime` 0x94, `portDuration` 0x98, `portStartPitch`
  0x9C, `portType` 0xA0, `panTime` 0xA4, `panTarget` 0xA8, `sweepCnt0` 0xAC, `envTime` 0xB0, `pbLast` 0xB4,
  `allocId` 0xB6, `block` 0xB9, `vGroup` 0xBA, `setupVGroup` 0xBB, `curDetune` 0xBC, `lastNote` 0xBD,
  `curOutputVolume` 0xBE. The CTRL_DEST records at 0xC0 (`rec[9]`) are `{ctrl, combine, scale}` of their first
  source plus `numSource` at +0x10; the two LFOs at 0x164 are `{time, period, value}`.
- **Data tables.** FX entries (`FxTab`, MusyX FX_TAB) are `{key (fx id), macro, maxVoices,
  priority, volume, panning, note, vGroup}`; SDir entries are `{data, base, key}`; the macro main table is
  `{num, subTabIndex}`; `SampleHeader` is the SAMPLE_HEADER `{info, length, loopOffset, loopLength}` and
  `DataSampleInfo` / `SynthSampleInfo` the SAMPLE_INFO `{info, addr, offset, length, loop, loopLength, compType}`.
- **Single-field pool and fader views** name their one field `value` (`prev` for `vidListPrev`).
- **Static inlines** took MusyX names: `get_newvid`, `get_vidlist`, `vidGetInternalIdInline`, `vidMakeNewInline`,
  `SendSingleKeyOff`, `inpSetMidiCtrl14`, `setMidiCtrlInline`, `resetMidiCtrlInline`, `setMidiLastNoteInline`,
  `setMidiPortStateInline` / `setMidiPortStateInlineB` (two copies of the same body; both are needed to match).
- **Parameters** use the SDK spelling: `svoice` / `cstep` for every macro op, `vid` for voice handles, `fid` for
  sound-effect ids, `(ctrl, channel, set, value)` for the MIDI controller table, `(vol, duration, vGroup, ...)` for
  the faders. `sndInit` / `reinitMusyXSound` take `(mixFrq, voices, music, sfx, mixerParam, flags)`: `mixerParam`
  is passed on to `initN64RspMixer` unexamined, `flags` is tested bit by bit in `initAudioSubsystem`.

## macHandleActive: MATCHED (2026-12-07)

**MATCH, with one owner-approved trick (`TODO(revisit)`).** The file is `OBJECT MATCH` with 163 functions in C; only
the padding `fake_func_8008ED6C` is left in assembly. Full build hash unchanged.

What changed from the score-58 draft:

- The default case is last, as in the target: `done = 0; word = (MacroWord){ 0 };`. `MacroWord` is
  `typedef union { u32 w; } MacroWord;` and `word` is now of that type (`word.w` in the init tail).
- The loop top reads `para[0]` through a block-local `u32 w0`, not `word`.

Why it works:

- A constructor assigned to a union in a register expands to `(clobber (reg word))` followed by the set; flow deletes
  the dead set and keeps the clobber (an insn that is only a CLOBBER is not deleted). sched1 leaves it after
  `done = 0`, so find_cross_jump stops there and cases 2, 3 and 0xA keep their own tails (871 instructions).
- The older `union { s32 a; u32 b; } u = { 0 };` local did the same but cost 8 bytes of frame (score 10). The
  `.lreg` dump shows why: `Register 629 used 2 times across 1 insns in block 141; ST_REGS or none.` The union
  appears in no recognised insn, so regclass has no class for it and it never gets a hard register. `word` is used
  in real insns in the init tail, has class GR_REGS, and is dead inside the loop, so its clobber costs nothing.
- The clobber is a second set of `word`. The setupVGroup load in the init tail is therefore still not a "register
  birth" for sched1 although the loop top no longer uses `word`, so the block-local `w0` (which fixes the loop-top
  rows 0x314/0x320) no longer moves that load after the `lui`.

Tried in the same session (scratch only):

- Clobbering `flags`: score 2 (the loop-top rows remain). Clobbering `t`: 34. `word` with the loop top unchanged: 2;
  with `cstep.para[0] = voice->curAddr->para[0]` written directly: 20.
- Union spellings `{ u32 w; s32 s; }` and `{ u32 w; u8 b[4]; }` match too. `struct { u32 w; }` makes no clobber (829
  instructions). The C89 form `{ MacroWord z = { 0 }; word = z; }` scores 10 (the temporary gets the stack slot).
- 64-bit locals in the default (`u64 z = 0; done = z;`, `z >> 32`, a `u64`/`u32[2]` union, `f64`): all folded away,
  829 instructions.
- A whole-file sweep of 96 compiler and flag settings: the file matches only under gcc 2.7.2 `-O2` (and flags that
  change nothing here); no setting moved the draft below 47, and that one broke every other function.

## Data and bss (2026-12-12, Task 8 batch B2)

The file now defines its whole range of `asm/data/main/80139990.bss.s`, 0x1290-0xFAE0 (0x8013AC20-0x80149470),
as tentative definitions in target order, in one block after `sndSin`. The table structs (`DataTab`,
`LayerTab`, `SdirTab`, `FxTab`, `MacMainTab`, `VidList`,
`SynthSampleInfo`, `MacroStep`) moved up above it. `OBJECT MATCH`.

- **Voice pool.** `SynthVoice` is now the full 0x17C-byte voice, `synthVoice[32]`. Every single-field view
  (`synthVoiceCFlags[i].value` and the other 59 `synthVoice*` symbols, plus the `UnkPool*` view structs) is gone;
  the 317 accesses are `synthVoice[i].field`. Two code changes were needed, both because the fields now share one
  base symbol, which lets cse share addresses the separate symbols kept apart:
  - synthHandleVoices: `synthVoice[i].pbLast = inpGetPitchBend(...); bend = synthVoice[i].pbLast;` in two
    statements. As one chained assignment, cse reused the inline's `&synthVoice[i]` for the store (one insn short).
  - dataGetMacro: `dataGetMacroBase = ...subTabIndex;` before `dataGetMacroKey.key = id;` (MusyX's order).
- **Faders.** New `struct SynthFader` (0x28 bytes), `synthMasterFader[32]`. `synthMasterFaderMusicVolume` is
  `[21].volume`, `synthMasterFaderSfxVolume` `[22].volume`, `D_main_bss_80142004` `[31].type`.
- **Search keys.** Each `dataGet*Key` is one entry of the table it searches (`DataTab`, `...Wide`,
  `...Tagged`, `FxTab` for the FX key); the `*KeyId` symbols are its `.key`.
- **synthInfoPbInfo.** `struct SndPlaybackInfo` (MusyX's SND_PLAYBACKINFO: `frq`, `stereo`, `bits`,
  `deviceName[0x100]`, `versionText[0x100]`, 0x208 bytes with padding). 8F970.s writes `stereo`, `bits` and
  `versionText` as `synthInfoPbInfo+5`, `+4` and `+0x106`, set by six `reloc_addrs.txt` overrides (rom 0x926A0-0x926C8)
  at the Task 8 flip; before that splat named them `D_main_bss_8014080C`, `..0D`, `..90E`, and this file needed six
  fillers around small globals of those names.
- Sizes: `synthTicksPerSecond[9]`, `vidList[32]`, `dataSmpSDirs[256]`, `dataKeymapTab[256]`, `dataMacMainTab[512]`,
  `dataFXTab[256]`, `fx_ctrl[32][134]`, `midi_ctrl[8][16][134]`, `dataMacSubTabmem[1024]`, `dataLayerTab[256]`,
  `dataCurveTab[256]`.

Fillers (no label in the target; alignment does not explain the gap): `D_main_bss_8013AC38[8]`,
`D_main_bss_8013AC88[8]`, `D_main_bss_8013AF10` (u32), `D_main_bss_8013AF18[0x120]`.

No INCLUDE_RODATA lines removed. No header changes needed (no header declares these symbols).

## Aliases

| Alias | Field |
|---|---|
| `dataGetMacroKeyId`, `dataGetSampleKeyId`, `dataGetCurveKeyId`, `dataGetKeymapKeyId`, `dataGetLayerKeyId` | `dataGet*Key.key` |
| `D_main_bss_8013ACA4` .. `ACB8` | `mcmdStartSampleNewSmp.addr`, `.offset`, `.length`, `.loop`, `.loopLength`, `.compType` |
| `D_main_bss_8013ACC1`, `ACC2`, `ACC4`-`ACC7` | bytes of `cstep` (+1, +2, +4..+7) |
| `D_main_bss_8013ACF0` | `synthTicksPerSecond[8]` |
| `vidListPrev` | `vidList[0].prev` |
| `D_main_bss_8013B04C`, `B050`, `B054`, `BC40` | `dataSmpSDirs[0].base`, `[0].key`, `[1].data`, `[255].base` |
| `D_main_bss_8013BC4C`, `BC50` | `dataKeymapTab[0].key`, `[1].value` |
| `D_main_bss_8013C482`, `CC74` | `dataMacMainTab[0].subTabIndex`, `[509].num` |
| `D_main_bss_8013CC82`, `CC84`-`CC89`, `CC8C` | `dataFXTab[0].macro`, `.maxVoices` .. `.vGroup`, `[1].key` |
| `synthVoiceCurAddr` .. `synthVoiceLfo1Value` (60 names), `D_main_bss_8013D898`, `D_main_bss_8013D8D5` | `synthVoice[0].<field>`; D898 is `.vidList`, D8D5 the low byte of `.curNote` |
| `D_main_bss_80140A17`, `A1A`, `A50`, `A51`, `A6B`, `A90`, `A91`, `A93`, `A94`, `A95` | `fx_ctrl[0][7]`, `[10]`, `[64]`, `[65]`, `[91]`, `[128]`, `[129]`, `[131]`, `[132]`, `[133]` |
| `synthMasterFaderTarget` .. `synthMasterFaderPauseTime` (10 names) | `synthMasterFader[0].<field>` |
| `synthMasterFaderMusicVolume`, `synthMasterFaderSfxVolume`, `D_main_bss_80142004` | `synthMasterFader[21].volume`, `[22].volume`, `[31].type` |
| `D_main_bss_801420B8` | `midi_lastNote[7][8]` |
| `D_main_bss_801420C4`, `420C8` | `dataMacSubTabmem[0].key`, `[1].value` |
| `D_main_bss_80148448` | `midi_portstate[7][8]` |
| `D_main_bss_80148454`, `456`, `458` | `dataLayerTab[0].key`, `[0].tag`, `[1].value` |
| `D_main_bss_80148C52` | `dataMacTotal` + 2 (the code uses it as s32) |
| `D_main_bss_80148C60`, `C67` | `synthGlobalVariable[8]`, `[15]` |
| `D_main_bss_80148C6C`, `C70` | `dataCurveTab[0].key`, `[1].value` |
