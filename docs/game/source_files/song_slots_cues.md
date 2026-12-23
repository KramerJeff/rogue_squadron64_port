# src/mission_overlay/song_slots_cues.c - breadth pass report

Final state: `check_func.py src/mission_overlay/song_slots_cues.c` -> 23 matched in C, 4 still asm (2 drafts, 1 skipped >600, fake_func padding), OBJECT MATCH. Default compiler (gcc 2.8.1 -O2), no override.

## Matched this pass (14)
initSoundCueRequest (32), resetMusicSubsystemState (69), initLevelMusicBank (90), stopAllMusicWithFade (82),
stageSongFromRequestDescriptor (110), applyQueuedLevelSong (119), triggerStageMusicForNamedDatItem (123),
switchStageMusicForNamedDatItem (121), startLevelBackgroundMusic (134), updateMusicSwitches (149),
applyMusicZoneRequest (152), selectAndStageNextSong (63), preloadSceneReferencedSongs (202),
chooseRequestedSong (498).

## Drafts (#if 0 NON_MATCHING)
- claimSongSlotForCurrentHandle, score 31: pure regalloc. gcc copies arg0 out of a0 (move t1,a0) so every register
  in the function shifts by one; target keeps arg0 in a0 the whole time. Tried: pointer loops, index loops, i=0
  hoisted, u8/s32 arg, store orders, inline helper for the fill, key compare operand order. Store order
  unk4, unkC, unk8 fixes scheduling; only the a0 copy remains.
- isMusicConditionMet, score 6: control flow is right; difference is which `return 0` tails gcc merges.
  Target keeps the C2F5-mismatch `return 0` separate (inline jr) and shares one return-0 block between the
  C2F1!=1 fail, n<0 fail and n>=0 fail. Tried ret variable, gotos to shared labels, label inside the n<0 block,
  nested-if forms.

## Not attempted
- switchToPendingSong (620 insns) - over the 600 cap.

## File-level changes / local declarations
- New `struct SongDesc` (0x24 bytes) at the top used for 8010C0E0, 8010C170, 8010C1A0, 8010C1D0, 8010C200, 8010C400
  (and via casts for 8010C110 / 8010C140). The old per-function decls of C170/C400 (`UnkActiveSoundDescriptor`),
  C1A0 (`UnkStagedSong`) and C200 (`UnkSoundCueRequest`) now use SongDesc; `gMusicCurrentSong` changed from
  `s32` to SongDesc (existing uses now `.unk0`). All previously matched functions still match.
- `struct SongSlot` (8 x 0x10 at 8010C270), `struct MusicSongTableEntry` (6-byte song table at 8010B1C0, `pad5` renamed
  `unk5`, which is a sort key used by preloadSceneReferencedSongs), `struct SongRequest` (0x40, used by
  stageSongFromRequestDescriptor / startLevelBackgroundMusic / applyMusicZoneRequest), `struct SongParams` (8010C430),
  `struct MusicBankFull` + `gMusicBank` macro (full view of 8010C230; the old `UnkMusicBankState` is still the
  declared type, forward-declared incomplete before use), `struct StageMusicDatItem`, `struct SceneDat` /
  `struct SceneSongItem` (gLevelDat is used as a POINTER here: `lw` then `lw 0x30`), `struct SongNode`.
- `gMusicTimerElapsed` changed to `f32` (it is a float timer; `= 0` still emits `sw zero`).
- Separate externs for mid-struct symbols the asm references by name: `D_mission_overlay_8010C0E4`, `8010C114`,
  `8010C1A4` (s32 words at +4 of C0E0/C110/C1A0) and `D_mission_overlay_8010C17A` (s16 at C170+0xA).
- Local prototypes: `u8 sndSeqGetValid(u32)`, `u8 sndSeqCrossFadeDone(s32 *)`, `u16 sndSeqGetLoopCnt(u32)`,
  `s32 pushSndGroup(s16)` (audio_listener_snd_load.c defines it with a `u16` param, but this caller passes an `lh` value with
  no zero-extension), `void sndSeqVolume(u8, u16, s32, u8)`, `u16 rand(void)`, `void *rs_malloc(u32, u16)`,
  `void rs_memset(u8 *, u8, u32)`.
- Removed `INCLUDE_RODATA(... D_mission_overlay_800A8960)` (it is now emitted by switchStageMusicForNamedDatItem).
  Its .s carried 3 trailing junk words (0x10600003, 0, 0x0802A263) after the float. Those are reproduced with
  `const u32 D_mission_overlay_800A8964[] = {...}` at the end of the file. That symbol name is new. If the linker
  or symbol tooling dislikes it, rename it (only the bytes matter).

## Reusable tricks found
- A non-static `inline` on an already-defined function gets its out-of-line copy DEFERRED to the end of the file
  in gcc 2.8 ("function order differs"). Use a separate `static inline` copy instead (initSoundCueRequest).
- Chained assignment `A = B = 1;` fixed a constant/hi-part register swap (updateMusicSwitches).
- `while (p->unk6 != -1) { if (key < list[p->unk6].x) break; p = &list[p->unk6]; }`: a while loop that gcc rotates
  gave the target's hoisted invariants. do-while, for(;;) and goto forms did not. Indexing `list[p->unk6]` twice
  instead of a `q` temp gave `addu (off, base)` order.
- Cross-jumped shared blocks across if/else arms: write them with `goto` into the other arm's block
  (applyMusicZoneRequest zero/table cases, processPending clrF1).
- Read the level index into a local first (`level = gCurrentLevel;`) to get the gCurrentLevel `lui` first.
- `B1C0[v - 2].field` three times (no `v -= 2`, no pointer temp), with unk8 stored right after unk6, matched
  in two places.
- Switch cases `idx = item->x; idx -= 2;` instead of `idx = item->x - 2;` fixed register choice.

## Depth pass

File ends at `OBJECT MATCH` (25 matched in C; claimSongSlotForCurrentHandle is still a draft, plus fake_func padding).

### Matched
- **isMusicConditionMet (56)**: written as plain nested ifs, with `return 0` in the C2F5 and the two count
  checks, `return 1` at the end of the `C2F1 == 1` block, and the else-branch `C2F7 == 0` doing `goto ret0`. The
  `ret0:` label goes on the function's final `return 0`, after the if block. With the label on a separate
  `return 0` after the final one, jump2 cross-jumps every `v0=0; return` into the first one (the C2F5 return, as in
  the old draft). With it on the final one, nothing is cross-jumped, and reorg sends the C2F1-fail branch to the n<0
  fail return the way the target does. RTL dumps (`check_func.py --keep --cflags=-da`) showed this.
- **switchToPendingSong (620)**: it is built from four inline helpers, all `static inline` above the function:
  - `findSongSlot` (the existing one, moved up from above applyQueuedLevelSong; the later copy is gone).
  - `freeSongSlot(s)`: `unk0 = -1; unk4 = 0; unk8 = 0; count--`.
  - `freeSongSlotIfAny(p)`: the same with a NULL test. **Needed to match:** the test goes through a local copy
    (`struct SongSlot *q = p; if (q != NULL)`). With `if (p != NULL)` directly, the inliner substitutes the
    caller's `s`, thread_jumps and cse see the same comparison as the caller's `s != NULL &&` test, and fold it
    away. The target keeps the second `beqz s0` on the active-false path.
  - `evictOldestSongSlotIfFull()`: `if (count == 8)`, an argmax over `unk8` (u32 compare), then
    `sndSeqStop(C270[best].unk4); C270[best].unk0 = -1`. It is used 6 times; the tails are cross-jumped.
  Other points that mattered:
  - The C263==0 path is `if (s != NULL && sndSeqGetValid(s->unk4)) {...} else { freeSongSlotIfAny(s); evict; play }`.
  - The flags code must be `if (unkC == 0) { if (unkD != 0) flags = 0x40; else flags = 1; } else flags = 0;`. Other
    shapes lose the `j` barrier, and then the second findSongSlot's `j; move s0,a0` exit block is placed at an
    earlier barrier.
  - `gSongReq.unk0 = s->unk4` (a struct access) instead of `gMusicPendingSong = ...`. This keeps the store
    ordered before the slot frees, because a plain scalar global store is treated as not aliasing `s->unk0`.
  - `unkA` is read with `lh`, through `gSongReqS` (a SongDesc view with an s16 unkA). The count `D_8010C2F0` is s8
    (`lb` compare, sign-extended reuse after `--`), through the `gActiveSongSlotCount` macro.
  - `D_mission_overlay_8010C14C` / `C14D` are separate externs (the asm names them).
  - `sndSeqCrossFade(&args, &gSongReq)`. The second argument is live in a1 at the call. `struct SongPlayArgs`
    is the 0x28-byte block at sp+0x10.

### Draft
- **claimSongSlotForCurrentHandle, score 31 (unchanged)**. Root cause found: the target keeps arg0 in a0 because the
  loop-1 slot load (`lw a1,0(a2)`) is a *global* pseudo. local-alloc then never gives a block-1 temp a0, so the arg
  keeps its a0 preference in global alloc. Ours is block-local, so local-alloc takes a0 for it, the arg's preference
  is pruned, and everything shifts. A function-scope `s32 v` that receives the slot load in both loops reproduces
  loop 1 exactly (score 17). But loop 2's load then shares that register (target: local, v0) and the found tails
  cross-jump, so the draft keeps the original form. Tried:
  - `x - y == 0`, `^`, u32 casts, `!(a != b)`, `+` for `|`
  - loop 1's found block also re-storing the key (it is not deleted)
  - sharing v with loop 2's key (cse renames it)
  - seven earlier permuter runs (best 280)
  Not tried: a construct where combine raises the load's REG_N_DEATHS (another way to make it non-local).

### Local types/macros added
`struct SongPlayArgs`, `struct SongDescS`, the `gSongReq` / `gSongReqS` / `gActiveSongSlotCount` macros, externs
for C14C/C14D/C260/C261/C263/C2F0, and prototypes for sndSeqContinue, sndSeqMute,
sndSeqCrossFade (`void *, void *`), findLoadedSongFile, sndSeqPlay and sndVolume.

### Tricks worth reusing
- Where a `return 0` label sits decides jump2 cross-jumping. Put a goto target on the function's final return.
- A local copy of an inline's pointer parameter (`T *q = p;`) keeps a repeated NULL test from being folded.

## Depth pass 2 (2026-12-03)

File ends at `OBJECT MATCH` (26 matched in C; only fake_func padding left in assembly).

### Matched
- **claimSongSlotForCurrentHandle (44)**, from the RTL dumps (standalone test file, cc1n64 `-dsLtjflgcSR`, read
  `.lreg` / `.greg`). The earlier diagnosis was right: the loop-1 slot load must be a *global* pseudo. global.c's
  `prune_preferences` then keeps it off a0 (arg0, a lower-priority conflicting allocno, prefers a0), so arg0 stays
  in a0. When local-alloc places the load, it takes a0 and arg0 moves to t1.
  - The load goes into `v`, set once in loop 1 (set once keeps sched1's lhu, lhu, lw order).
  - `v` is made to span blocks with an **identical-arms no-op branch** in the found block:
    `if (v > 0 && v != i) { A; B; C; } else { A; B; C; }` (the three slot stores, in source order unk4, unkC,
    unk8). Cross-jumping merges the arms after reload, and the branches leave no code.
  - Why two conditions: with one (`if (v > 0)`), v has 6 refs over 4 insns (priority 2*6/4 = 3.0) and the loop-1
    slot pointer giv has 19 over 20 (4*19/20 = 3.8). The pointer is then allocated first, takes a1, and v gets a2
    (target: v a1, pointer a2). Loop 2's tail then has the same registers as loop 1's and is cross-jumped. A second
    test of v raises it to 8 refs and v wins. A three-arm `if (v > 0) .. else if (v < 0) .. else ..` also fixes v,
    but the third copy of the `lw %lo(C0E0)` store adds refs to the C0E0 `%hi` pseudo and swaps t0/t1.
    `v > 0 && v > i` and `v > 0 || v < i` also match; `v > 0 || v == -3` leaves a stray `li`, and conditions
    against constants (`v < 100`, `v < -1`) get folded into one test.
  - The stores inside the arms (rather than A and B before the `if`) are also what gives the target's store order
    (lw, sb, sw 8, then sw 4 in the delay slot).
  - Owner check: this uses the identical-arms trick (approved, initWorldDevastatorActor) with a second condition
    to add references. It is not the nested `do { } while (0)` loop-depth weighting that is not approved, but it
    is also a lever on global-alloc priority, so flag it if that matters.

## Object declarations (B12/B13), 2026-12-06

Every music object is now declared once with its real type and every part of it is reached through that declaration
(ISSUES.md B12, the decomp repository's `docs/code_audit/phase4/triage.md` P6). GCC `-Warray-bounds` / "region of size" for this file: 85 -> 0.

- `struct SongDesc` (0x24): `gMusicRequestedSong` (the cue descriptor, `gCueDesc`) and `8010C140` (the song
  request, `gSongReq`) are now `extern struct SongDesc` instead of `s32` viewed through casts. `gSongReq` and
  `gCueDesc` stay as plain `#define` aliases of the symbols. `unkA` is now `s16` (the code reads it with `lh`); the
  `SongDescS` view and the `*(s16 *)&...unkA` pun in applyMusicZoneRequest are gone. The `s32` uses of 8010C140 are
  `.unk0` (`sndSeqCrossFadeDone(&gMusicPendingSong.unk0)`).
- `struct SongDescKey` (0x24, `s32 unk0; s32 key; pad`): the same descriptor with unk4/unk6 read as one word (the song
  key the code compares with `lw`), used through `SONG_DESC_KEY(d)`, an in-object view cast (worker brief's struct view
  form). It replaces `*(s32 *)&p->unk4` in updateMusicSwitches and the interior symbols `8010C0E4`, `8010C114`,
  `8010C1A4`.
- `struct MusicBankFull` (0x30, `8010C230..8010C260`) is the declared type of `gMusicZoneParams`
  (`gMusicBank`); the 0x28 `UnkMusicBankState` is deleted. initLevelMusicBank writes `unk0`/`unk4` as `0.0f` (still
  `sw zero`).
- Interior splat symbols no longer referenced from C: `8010C0E4` (C0E0+4 key), `8010C0E8` (C0E0.unk8,
  getCurrentMusicVolume), `8010C114` (C110+4 key), `8010C14C`/`8010C14D` (C140.unkC/unkD), `8010C17A`
  (C170.unkA), `8010C1A4` (C1A0+4 key), `8010C250`/`8010C252` (gMusicBank.unk20/unk22). They are still labels in
  `asm/data/mission_overlay/song_slots_cues.bss.s`; no other file or asm uses them, so no `reloc_addrs.txt` lines.
- Sites kept: none. Every function is instruction- and register-identical; switchToPendingSong,
  selectAndStageNextSong, chooseRequestedSong, updateMusicSwitches, applyMusicZoneRequest and
  getCurrentMusicVolume differ from `build/ref` only in relocation names (`D_mission_overlay_8010C14C` ->
  `gMusicPendingSong+0xC`, same address). Needs a full build + hash and a re-snapshot.
- Left alone (same-size pun, not B12): `gActiveSongSlotCount` = `*(s8 *)&gMusicSongSlotCount` (declared `u8`).

## Original game bug in applyQueuedLevelSong (2026-12-07)

The zone stack loop assigns where it should compare (`sh` then `beqz` at `0x800EDE28`): every one of the 8
entries takes the new level song, not only those holding the old one. The C keeps it with an
`// original game bug, kept to match` comment; listed in `docs/ISSUES.md` section 4.

## Data and bss in C (2026-12-12)

The file defines its data and bss; `check_func.py` ends in `OBJECT MATCH`.

- `.data` (0x160): `musicSongTable` (50 `MusicSongTableEntry`, volume and loadOrder split from the third halfword),
  `levelMusicSongIds` (24 bytes), `musicCueSongIds` (8 `u16`), then the non-zero pad words `D_mission_overlay_8010B314`.
- `.bss` (0x390): every `gMusic*` object in address order. The structs and the extern lines for these symbols moved
  to the top of the file (`MusicSongTableEntry`, `MusicZoneStackEntry`, `SongParams` are defined before the data).
- The song descriptors are 0x24 bytes but sit 0x30 apart, so each is followed by a filler global
  `D_mission_overlay_<addr+0x28>` (`u8[8]`); modern-asn64 puts that 8-byte filler on 8, which covers the 4 bytes at
  +0x24. Other fillers keep later offsets: `8010C314` + `C318`, `8010C428`, `8010C458[8]`. These are new names for
  unused bytes (no references). modern-asn64 aligns objects over 4 bytes on 8, 3 or 4 bytes on 4 and 2 bytes on 2,
  so fillers that only aligned the next object are gone (2026-12-12): `8010C311[3]`, `8010C425[3]`, `8010C2FE[2]`,
  the `u32` at +0x24 after each song descriptor, `8010C31C` and `8010C42C`.
- `gMusicLevelCondSong` is `gMusicLevelParams.condSongIndex` (+0x22; `SongParams` is 0x28 bytes); its one use now
  reads the field.
- No `INCLUDE_RODATA` lines (no strings).

## Aliases

- `gMusicLevelCondSong` = `gMusicLevelParams.condSongIndex`
- `D_mission_overlay_8010C0E4`, `D_mission_overlay_8010C0E8` = inside `gMusicCurrentSong`
- `D_mission_overlay_8010C114` = inside `gMusicRequestedSong`
- `D_mission_overlay_8010C14C`, `D_mission_overlay_8010C14D` = `gMusicPendingSong.stopOld` / `.muteOld`
- `D_mission_overlay_8010C17A` = `gMusicZoneSong.songIndex`
- `D_mission_overlay_8010C1A4` = inside `gMusicLevelSong`
- `D_mission_overlay_8010C250`, `D_mission_overlay_8010C252` = `gMusicZoneParams.afterSongIndex` / `.condSongIndex`
