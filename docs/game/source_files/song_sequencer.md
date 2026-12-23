# song_sequencer.c report (gcc 2.7.2 -O2, as pinned)

Final state: `22 matched in C, 9 still asm, 0 not matching`, `OBJECT MATCH`.

## Matched (4)
- HandleNotes (76): the old `#if 0/#else` draft only needed `var = head; if (!var) return 0; tmp = var; do {...} while (tmp)` (a separate copy so the head gets loaded into v0 first).
- seqVolume (145)
- seqPause (154)
- seqStop (159)

How they matched:
- The asm reaches per-slot fields of seqInstance through separate symbols (seqInstancePlaying/C1/C4/E0/EE/F0, seqInstanceTrackVolGroup). I added stride-0xEF8 "view" structs near the top of the file (`SongSlotU8View`, `SongSlotU32View`, `SongSlotArrView`) and one extern per symbol.
- `findSongSlotByHandleAlt` is a static inline copy of findSongSlotByHandle that uses the seqInstanceFree view. Its result is written back into the handle argument (`arg0 = findSongSlotByHandleAlt(arg0)`).
- seqVolume needs `s32 handle = arg2;` before `arg2 = find(arg2)`, and `handle` goes to synthVolume as the 5th argument. The header prototype `synthVolume(u8,u16,u8,u8,u8)` is wrong for that 5th argument: the target passes the full s32 with no andi. I worked around it with a cast at the call site, `((void (*)(u8,u16,u8,u8,s32)) synthVolume)(...)`. The header probably needs that parameter changed to s32.
- `static inline void releaseSongEvents(struct D_main_bss_80149A00_type *song)` returns both event chains (unkE78[0] and [1]) to the free list noteFree. seqPause and seqStop share it.

## Drafts (4, all under `#if 0 // NON_MATCHING`)
- updateSongTempoTickRate (84), score 10 (my best was score 6, using `rate >>= 8; [2]=rate&0xFFFF; [3]=rate>>16`). The loop matches. The tail has a uniform v0/v1 swap from the last mult onwards. The same tail is inlined in seqHandle, so the draft now uses two static inlines in the file: `applySongTempoEvents()` (while loop with break) and `computeSongTickRate()`. Source store order is probably [2], [3], [4], since seqHandle reloads 0x118. Things I tried that did not fix it: reordering statements, temps, reusing arg0, operand order, splitting the mult, casts.
- stepSongPitchBendLanes (107), score 12. Two versions are close:
  - `done = 1; continue;` at both exits gives correct registers, but the two `li s1,1` blocks are not merged into one.
  - `goto stop` (one `done = 1` before the loop test) gives the right layout, but s1/s2 are swapped (done vs the lane offset giv).
  - No effect: declaration order, block scope, an inline helper, u32/u8/s16 index, a for(;;) loop.
- stepSongModulationLanes (109), score 26. Same template as the pitch-bend function: `s16 time`, `<<24>>24` for the 1-byte delta, commands 0x01/0x21. It has the same merge problem plus a3/t0 swaps.
- seqHandle (224), score 25. The remaining diffs are the computeSongTickRate swap and, in the lane loop, the moving lane pointer and the song base sitting in a1/a3 the other way round.

## Not attempted / unfinished
- handleTrackEvents (219): looked at only. Its fields are read through mixed types (lhu at 0x8 and 0xA, lbu at 0xA and 0xB of SNG_unk00_type), and the SNG header holds offsets rather than pointers, so it needs many casts. In the header, `SNG_unk00_type.unk8` should be u16 (it is compared against 0xFFFE/0xFFFF with lhu).
- handlePatternNotes (279), seqCrossFade (377), seqStartPlay (386): not reached.

## Locals and prototypes added in the file
- Prototypes: synthSetBpm, inpSetMidiCtrl, voiceKillSound, sndFXCheck, handleTrackEvents/handlePatternNotes (both s32), and the step*Lanes functions.
- Externs: curSeqIdByte (u8), synthInfoNumSamples/801440C0, gSeqActivePatternCount/F8, curSeqId/CC.

## Scratchpad note
The shared scratchpad root holds other workers' scripts. Early on I ran `scratchpad/try.sh`, not knowing another worker had overwritten it. Their version runs `rv.py src/main/terrain_grid_raster.c v.c`, so that one run may have re-applied that worker's own v.c to src/main/terrain_grid_raster.c. The owner of terrain_grid_raster should check that file. After that I used only `scratchpad/w94F50/`.

## Depth pass

Assigned: updateSongTempoTickRate, seqHandle, stepSongPitchBendLanes, stepSongModulationLanes,
handleTrackEvents, handlePatternNotes. Five now match; handlePatternNotes is a new draft (see below).

The one lesson behind most of these: the original reuses one scratch variable for several unrelated values.
That makes the variable live in more than one basic block, so gcc 2.7.2's global allocator handles it
instead of local-alloc, and the local tie that our drafts got never happens. Several "regalloc" diffs that
looked hopeless were this. Dumping cc1's `-dl`/`-dg` output (`.lreg`, `.greg`) showed it directly: the
target's register for a value only made sense if that pseudo was not local.

- updateSongTempoTickRate (84): MATCH. In the shared inline `computeSongTickRate`, the product of the
  first two factors goes into a temporary `t`, and `t` is reused for `rate >> 8` before it is stored into
  `tickFrac`. Splitting the mult into a/b/p locals or reusing arg0 did not help. The reuse is what puts
  `rate` in v0 and the low part in v1.
- seqHandle (224): MATCH. It needed three things: the same inline fix; the lane loop written as
  `gCurrentSong->unk568[j]` directly, with no `song` local (that local had put the hoisted global
  load in a3 instead of a1); and `u >>= 16; unkE74 += u + tickStep;` in place of `(u >> 16) + ...`. A
  15-minute permuter run made earlier in the pass (base score 9) found nothing.
- stepSongPitchBendLanes (107): MATCH. The two exits are an if/else, not `continue`/`goto`:
  `if (end marker) { unk0C = NULL; done = 1; } else { ...; if (now >= end) { advance } else { done = 1; } }`.
  The `else { done = 1; }` block falls into the loop test, and cross-jumping then sends the first exit
  into it. With two `done = 1` sets, done has enough refs to get s1 ahead of the lane giv.
- stepSongModulationLanes (109): MATCH. The same if/else structure, plus `end = unk1C + (s16) delta`, where
  `delta` doubles as the time value. The permuter found that variable reuse (score 6 -> 0).
- handleTrackEvents (219): MATCH. Notes:
  - It is a `for` loop over 64 regions with a `while (time + tick >= cur->time)` loop inside. The event
    type is a `switch` on `ev->unk8` with case order 0xFFFF, 0xFFFE, default, which gives the target block
    order. The 0xFFFF exit and the paused-0xFFFE exit use `goto next`, which skips the time advance.
  - The `song` local is reassigned at the bottom of the while body (target t0). The advance block and the
    bank code use `gCurrentSong->` directly. No region or lane pointer locals.
  - One `u32 trk` scratch variable holds the loop index (`trk = *(u16 *)&ev->unkA`), the track pointer, and
    the fraction sum in the advance block, followed by `trk >>= 16`.
  - `u32 *tbl = hdr->unk04 + hdr` is a separate temporary. Without it `track` lands in v1 instead of a1.
    The permuter found `x - (-hdr)`; `tbl` is the natural form of the same thing.
  - Banks: song+0x4 holds two `struct SongBank { u8 *tbl; u8 map[0x80]; }` (size 0x84), declared locally.
    The 8-byte program entries are read as `(u16 << 16) | b2 << 8 | b3` and stored to `((u32 *)&song->unkE78[2])[ch]`
    (0xE80 + ch*4; the ch==9 path folds to 0xEA4). The entry address must be computed in u32
    arithmetic, `(idx * 8) + (u32) tbl`. In the ch != 9 branch, `ent` must be assigned inside the store
    expression so that the store address is computed first. idx and ent are block-scoped in each branch.
  - `unk20 = (SNG_file->unk08 + (u32) SNG_file)[i]` (operand order matters).
- handlePatternNotes (279): NEW DRAFT, score 7 (same size). Everything matches except one `move`. In the program-change path the target computes `a & 0x7F` into a0 and then copies it to v1
  (`move v1,a0`). The ch != 9 branch uses the copy and the ch == 9 branch the original. The draft calls
  a `static inline songProgramChange(u8 ch, u8 prog)` (same body as handleTrackEvents's bank code). These
  did not bring the copy back: param types s32/u32, swapped param order, a `prog` local (u8 or s32) before
  the call or before the if chain, an inner `u8 p = prog` copy, and passing `ev->unk6 & 0x7F` (that one gives
  the copy, and it is the form left in the draft at score 7, but `a` gets re-masked with `andi a3,a0,0xff`;
  passing `a & 0x7F` scores 20). Everything else is solved:
  - `(u32) a >> 7` for the srl.
  - The clamps are written as ternaries, so the result goes through a temporary.
  - `allocSongEvent()` is an inline that tests `ev->unk00` after setting it.
  - The lane time pair is copied with an 8-byte struct copy (`struct SongTimePair`), so both loads come
    before both stores.
  - `(b & 0x7F) == 0x68` is tested first.
  - `voice` is reused for synthStartSound's result.
  One 15-minute permuter run on the score-20 version found nothing better.

Local declarations added: `struct SongBank`, `struct SongTimePair`, prototypes for synthStartSound
(same as the one in musyx_synth.c), seqCrossFade and updateSongTempoTickRate ahead of their first use.
Nothing outside the file needs to change.

## Depth pass, wave 3

Final state: `28 matched in C, 3 still asm, 0 not matching` / `OBJECT MATCH` (gcc 2.7.2 -O2, as pinned). The three
asm functions are seqStartPlay (new draft), handlePatternNotes (draft) and fake_func_8009711C.

### seqStartPlay (386): NEW DRAFT, score 24
Complete, and everything above the new-handle loop matches. What it took:
- Local types `struct SongStartOpts` (5th argument: flags at 0x00; 0x04/0x08 -> trackMute[0..1]; 0x0C -> EC2;
  0x0E/0x10 synthVolume args; 0x12 count and 0x14 `struct SongFaderPair *`; 0x18 count and 0x1C `u8 *`)
  and `struct SongFaderPair { u8 ch, val; }`. The 3rd argument is a 16 x 8-byte channel table read as `u8 *`
  (`chan[i * 8 + 4..8]`; the index form gives the pointer increment at the bottom of the loop, `chan += 8` does not).
- `static inline void initSongBank(u8 *map, u8 *ent)` (u8 counters) called with `bank[k].map, bank[k].tbl`.
  Passing the bank pointer instead puts the map pointer at +4 and loads `tbl` late.
- `song->bpm = tempo = file->unk10; synthSetBpm(tempo, slot);` (one load, stored in the delay slot).
- `ev0 = file->unk0C + file` before the E70/E74/EC5 zero stores, then `E68 = ev0; E6C = ev0;` as two statements.
  The track pointers use the same pattern (a block-local `t`, unk00 then unk04).
- `handle = -1;` before the `progs[i] = -1` count-down loop, using `handle` as the value (it puts `li v1,-1` first).
- The bank re-program loop is `tbl/map = bank[0]...; for (k < 2) { for (i < 0x80) {...} tbl/map = bank[1]...; }`
  with an s32 index, which gives the strength-reduced pointer with the `slt` exit test and the constant
  `s2+0x8C` at the bottom. Entry address in u32 arithmetic: `(u8 *)((idx * 8) + (u32) tbl)`.
- **`songProgramChangeS(song, ch, prog)` reuses `prog` as the map index** (`prog = bank.map[prog]; if (prog != 0xFF)`).
  This alone produced the target's `lbu a0` / `move v1,a0` pair, with the ch==9 arm using a0. See the mechanism below.
- `goto fail` for the `slot == 8` exit, which keeps the `return -1` block at the end.
Remaining: the new-handle loop. The target copies `slot` into a1 before the loop (`move a1,s5`, filled into both
arms of the EC0 `if`) and copies the loaded counter (`move a0,v0`) before computing `(h + 1) & 0x7FFFFFFF` from
the copy. Both look like inline parameter copies (an inline with two modified parameters, called inside the
loop, whose loop-invariant `slot` copy loop.c then hoists?). Tried without success: the plain loop, an outer
`assignNewSongHandle(slot)` inline, a nested `nextFreeSongHandle(counter)` inline with the parameter
modified, a two-parameter `claimSongHandle(counter, slot)` inline that does the store, and a volatile alias
for the counter. Not permuted.

### handlePatternNotes (279): UNCHANGED, score 7
Mechanism of the missing `move` (`a & 0x7F` in a0, copied to v1; the ch!=9 arm uses v1, the ch==9 arm uses a0),
worked out in the RTL dumps and confirmed by seqStartPlay:
- integrate.c copies an inline argument into a fresh pseudo when the parameter is assigned inside the inline
  (not TREE_READONLY), when the argument is not a REG, or when it is a REG but not a user variable while the
  parameter is. An unmodified parameter given a user variable gets no copy at all.
- cse pass 1 follows the `ch == 9` jump (the else label is used once and preceded by a barrier). The ch==9 arm is
  processed on the path that knows `P == X` and gets X; the fall-through ch!=9 arm is processed on its own and
  keeps P.
- cse2 (after loop) recomputes register lifetimes. If P is no longer live past the ch!=9 arm, X becomes the
  class head and P is replaced, and the copy dies. Reusing `prog` as the map index makes P live in both arms after
  the copy, so the copy survives. That is what matched in seqStartPlay.
- Also needed: nothing may sit between X's set and the copy, or cse's "previous insn sets the source" swap
  removes it. In seqStartPlay the `(u8) i` copy for the `ch` argument separates them.
In handlePatternNotes the argument is `a & 0x7F`, which arrives as an SI `and` followed by a QI subreg. With
the prog-reusing inline, the swap or combine still removes X (score 20). In the dumped variant (ch argument read
from memory) cse pass 1 did not follow the ch==9 jump either. Tried without success: the reusing inline with u8/s32 `prog` and
`a & 0x7F`/`ev->unk6 & 0x7F` arguments, `song` or `gCurrentSong` as an explicit song argument,
`song->unk568[i].unk20` as the ch argument (that does put a load between X and P, still score 20), and a `p`
local set before the if-chain (u8 or s32; that adds a saved register). One 15-minute permuter run on the
score-7 draft reached permuter score 115 from 470, by putting `ev->unk6 & 0x7F` in a local before the `if`.
check_func.py scores that candidate 19, so it was not kept.

### seqCrossFade (377): MATCH
- Signature changed to `void seqCrossFade(struct SongCmd *cmd, s32 *out, s32 arg2)`. The two file-local
  prototypes were changed to match, and both callers now cast (sndSeqCrossFade, and the handlePatternNotes
  draft). With s32 parameters and `cmd`/`out` locals the score was 18, because the extra pseudos swap s0 and s1.
- `struct SongCmd` (0x28 bytes: handle, u16 at 4, handle2 at 8, u16 at 0xC, 0x10 s32, 0x14/0x16 u16, 0x18 u8,
  0x1C/0x20 s32, 0x24 u16, 0x26 flags). With flag 4 it is struct-copied into song+0xEC8, through a stride-0xEF8
  `SongCmdView` extern on seqInstanceSyncCrossInfo, and seqInstanceSyncActive got a `SongSlotU8View` extern.
  sndSeqPlay / seqPlaySong take a `struct SongStartOpts *`, the same struct as seqStartPlay's
  5th argument (flags, 04/08 pair, 0C, 0E, 10, and 18 = 0).
- The mutex wrappers (sndSeqVolume, sndSeqContinue, sndSeqMute,
  sndSeqSpeed) are inlined in the target. Their out-of-line copies come later in the file, so the
  function uses `static inline ...Inl` copies of them. Both handle searches use the existing
  `findSongSlotByHandleAlt` inline.
- What it needed: separate variables for the first search (`slot`), the second search (`found`), and each of the
  two play results (`h` in the locked path dies at the next call and stays in a0; `h2` lives across the mutex call
  in s1). It also needed the store order `unk0E, unk10, unk18 = 0` for the options struct.

### Tricks found
- **Inline parameter copies.** A `move` from a freshly computed value into the register that is then conditionally
  overwritten or used in only one arm is the inline-argument copy. Assign the parameter inside the inline (reuse
  it as a later temporary) so that the copy is made and survives cse2.
- `-dt` (cse2) and `-dL` (loop) dumps are what show this; `-dc`/`-dl`/`-dg` alone do not.

## Audit fixes, 2026-11-29

- C4: `songProgramChangeS`, `songProgramChange` and the inlined copy in the event loop assigned `ent` inside the
  left operand of `|` and read `ent[2]`, `ent[3]` in the other operands, with no sequence point between them
  (undefined). Rewritten as a comma expression on the whole right-hand side:
  `dst[ch] = (ent = ..., (*(u16 *) ent << 16) | (ent[2] << 8) | ent[3]);`. The assignment to `ent` now comes
  before every read, and the store address is still computed first, so the file stays `OBJECT MATCH`.

## Depth pass (2026-11-30)

Final state: `OBJECT MATCH`, 30 functions in C, only `fake_func_8009711C` still in assembly.

### Matched
- **handlePatternNotes** (279, was score 7). The program-change inline is now
  `songProgramChange(u8 prog, s32 ch)`, called as `songProgramChange(a & 0x7F, ch)` with `u8 ch`, and it reuses
  `prog` as the map index in both arms (`prog = bank.map[prog]`).
  Why, from the `-drstLc` dumps: inline arguments are expanded in parameter order, then all the parameter copies
  are emitted. `a & 0x7F` gives X (an SI and, then a QI SUBREG copy) and the user-variable copy P = X. cse pass 1
  does the target's work: the followed ch == 9 path gets X and the fall-through arm keeps P. But in cse2 the X set
  and the P = X copy were adjacent, so cse's "previous insn sets the source" swap merged them. With ch as a second,
  s32 parameter, the zero_extend of the u8 `ch` argument (a real insn that cse keeps, the target's `andi a1,a1,0xff`)
  sits between X and the copy, so no swap. Reusing `prog` keeps P live in both arms; without it the copy dies.
  The earlier attempts with `song->unk568[i].unk20` as the ch argument failed because that load is CSEd and
  deleted after cse1.
- **seqStartPlay** (386, was score 24). Two inline changes:
  - the counter goes through `static inline u32 nextSongHandle(void) { h = D_801499F0; D_801499F0 =
    (h + 1) & 0x7FFFFFFF; return h; }`. The inline's return value is the target's `lw v0` / `move a0,v0` pair.
  - assignNewSongHandle ends with `D_80149A00[slot].unk000 = handle; slot = handle; return slot;`. Assigning the
    parameter makes the inline copy it at entry (`move a1,s5`), and that copy is used by the final store. A `u8`
    parameter also gives the copy but adds an andi. A do-while that calls an inline with the store inside the
    loop hoists the slot*0xEF8 offset out of the loop, which the target does not do.

### Tricks found in this pass
- **Inline argument order decides whether a parameter copy survives.** All arguments are evaluated first (loop 1
  in expand_inline_function, which copies modified and SUBREG arguments), then the user-variable copies are made
  (loop 2). cse turns `X = ...; P = X` into one insn when the two are adjacent and P outlives the block. Putting
  another argument that needs a real insn (a zero_extend from a wider parameter type) between them keeps both.
- **Assigning an inline parameter** (or reusing it as a temporary or a return variable) is what makes gcc copy
  a plain user-variable argument at inline entry. An unmodified parameter given a user variable gets no copy.
- **Value returned from an inline** (`x = inl();` with `return h;` inside) gives a load / copy pair that a direct
  assignment does not.

### Needs the orchestrator
- Nothing.

## Data and bss

Range 0x0-0x8FE0 of `asm/data/main/801499F0.bss.o` (Task 8). All bss defined in target order: `seq_next_id`,
`gSeqActivePatternCount`, `curFadeOutState`, `gSeqUsedNoteCount`, `seqInstance[8]`, `seqNote[0x100]`, `gCurrentSong`,
`noteFree`, `curSeqId` (u32), `gSeqKeyOffNoteCount`. `seqInstance` is a union of `struct SeqInstance` and a tail view
(`SongCmd crossInfo` at +0xEC8, `seqIdPtr` +0xEF0, `active` +0xEF4), because `sng.h`'s `SeqInstance` has no fields
for them; the `seqInstance*` view names are fields. `SongCmd` moved to the top.

`curSeqIdByte` (0x801529CB, the low byte of `curSeqId`) stays `extern u8 curSeqIdByte;`: the target loads it with its
own `lui`/`lbu` and no hoisting, and `curSeqId.bytes[3]` hoists an `addiu s3,3` (+2 instructions in loops). It is
resolved by the `provisional.ld` assignment `curSeqIdByte = curSeqId + 3;` and keeps its symbol-file name (Ruling
18); `check_func.py` matches a candidate's undefined name to the piece label of that name. `OBJECT MATCH`.
