# main/npc_slots

## Port from build-check

All 7 tier A functions matched when ported (the three spawn variants were later moved back to asm, see
"Legitimacy fixes"; fork `MikeSemicolonD/rogue_squadron64`, `build-check`, b470215). The file ends in
`OBJECT MATCH` with gcc 2.8.1 -O2.

| Function | Insns | What it took |
|---|---|---|
| `revalidateNpcSlotIterator` | 58 | Mapped their iterator struct onto `struct findActiveNpcInSlotChain_arg1` |
| `findNextNpcFrameInSlotChain` | 59 | Same |
| `freeNpcDataBlock` | 89 | Shared block struct; removed a dead `else if` + `goto` |
| `allocNpcDataBlock` | 113 | Block struct needs `s8 cnt` / `s8 idx[]` (with `u8`, the decrement is `addiu 255`, score 2) |
| `spawnInheritedNpcVariantA/B/C` | 103/101/121 | Their hand-expanded spawn body replaced by a `static inline` copy of `spawnNpcOfType` |

Local additions: `struct NpcDataBlock` (header of the 0x204C-byte pool block: `s8 cnt`, `s8 idx[0x40]`, `prev` at 0x44,
`next` at 0x48, entries from 0x4C), `struct InheritedSpawnMsg`, `static inline spawnNpcOfTypeInline`, and a local
prototype for `computeNamedAttachPointTransform` (same as the one in `main/debris_npcs.c`).

Artifacts in `freeNpcDataBlock` (defined behaviour, commented in the code):
- `base = (u8 *)arg0->unk04 - 0x4C;` is repeated in both branches. Hoisting it scored 11; folding it into one
  expression per branch scored 13.
- `u8 t` holds the new count and is indexed as `idx[(s8)t]`. Without the cast, score 5.

The spawn message is only partly initialised in each variant, as in the target. `spawnChildNpcWithTransform` (still
asm) was not checked for which fields it reads per `type`.

`spawnNpcOfTypeInline` duplicates `spawnNpcOfType`, which is defined later in the file.

Not attempted: `linkNpcIntoChain` (tier C, their version uses asm barriers; our older `#if 0 ... #else` draft
was left alone) and `spawnChildNpcWithTransform` (tier C).

Header suggestions (optional, nothing is blocked): declare `revalidateNpcSlotIterator`,
`findNextNpcFrameInSlotChain` and `spawnInheritedNpcVariantA/B/C` in `include/main/npc_slots.h`.
`main/world_devastator.c` declares `u16 spawnInheritedNpcVariantB(u16, void *)`; the definition is `(s16, s32)`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`spawnInheritedNpcVariantA` and `B` are back to asm with drafts (scores 3 and 4). Original bug: `spawnChildNpcWithTransform`, on message 1, always reads `msg+0xC` (0x8003F28C) and the halfword at `msg+0x12` (0x8003F298), which A and B never set. The drafts set them (B also `unk08`, which type 0 does not read). `VariantC` sets both; its `unk08` is only read when it set it. Not changed: `VariantC` ignores the result of `computeNamedAttachPointTransform`, which leaves `attach` and `mtx` unset if the attach point name is not found. Object match.

## Original bug: `spawnInheritedNpcVariantC` ignores a failed attach point lookup

This replaces the "Not changed" note about `VariantC` above. It is now back to asm, with a corrected draft (score 17).

**What the original does.** It calls `computeNamedAttachPointTransform(parent->unk0C, name, 0, &attach, mtx, 0, 0)`
and does not test the result: `$v0` is overwritten at 0x8003FA78. When the name is not in the parent's model, that
function (in `main/mesh_objects.c`) returns 0 without writing `attach` or `mtx`. Both are unset stack data, and the spawn goes
ahead.

**What happens to the unset data** (`spawnChildNpcWithTransform`, still asm):
- Message 1: the pointer at `msg+0x4` is `mtx`, so 0x30 unset bytes are copied to the start of the new NPC's data
  block (0x8003F240-0x8003F24C).
- Message 1: the low half of `attach` (`msg+0x12`, 0x8003F298) is stored at `data+0x74`.
- Message 3 (sent straight after the spawn), type 1: `data+0x74` is sign-extended (0x8003F588) and passed back to
  `computeNamedAttachPointTransform` with a NULL name. That path steps over that many attach point records with no
  bounds check, so a large positive value would read far past the list. This follows from the code; it has not been
  seen in the running game.

**Can it happen?** Not established. The callers are `npcPowerGeneratorUpdate` (`cb1` to `cb8`) and `npcAtAtUpdate`
(`sb` and `sh`). Whether every model they are used
with has those attach points depends on the game's assets, which were not checked.

**The draft** returns 0xFFFF without spawning when the lookup fails. 0xFFFF is the value the spawn functions use for
"no NPC". That is our choice of behaviour; the original has none to copy. The ROM keeps the original code.

**Why it cannot match.** The target has no test of the result, so valid C that handles the failure adds instructions.
The local `spawnNpcOfTypeInline` and `struct InheritedSpawnMsg` are now used only by the three disabled drafts and are
kept so that they still compile.

## Second pass (b3f160)

`linkNpcIntoChain` (83): back to `INCLUDE_ASM` with a draft, score 11 (the old `#if 0 ... #else` draft was 12, size 81).
The draft is the old one reshaped; it has the target's size and layout except two things:
- The target tests `a1` twice: `beqz a1` at the top jumps straight past both tests with `move t2,zero` in its delay slot,
  and the "count < 16" path tests `a1` again before `lbu t2,25(a1)`. In the draft the first `beqz` targets the second test
  with a `nop` delay slot. Written as `if (arg1 && arg1->unk1B >= 0x10) return 0xFFFF; t2 = arg1 ? arg1->unk19 : 0;`.
  Nesting the second test inside the first `if` (plain or through a `static inline` helper) lets gcc drop the redundant
  test (81 insns, score 12); a helper after the `if` gives a different layout (score 13).
- `gNpcSlotListTail`'s `lui` and the 0xFFFF constant use a2/a3 swapped. Declaration order, a `while` loop, reading the
  global directly for the 0xFFFF compare (score 24) and ternary direction did not change it.
`spawnChildNpcWithTransform` (326): not attempted (out of time). The three `spawnInheritedNpcVariant*` were left alone.

## Depth pass 2 (2026-11-29)

`linkNpcIntoChain` (83): MATCHED (was a score 11 draft). Three things were needed, each commented in the code:
- The priority value comes from a `static inline u8 npcPriorityOf(p)` written as `if (p == NULL) return 0; return p->unk19;`.
  Its int-typed `return 0` becomes a `(set (subreg:SI t2) 0)`, so the first jump pass can no longer fold the if/else into
  `t2 = 0; if (p) t2 = ...` (the destinations differ in mode). With the ternary, an `if/else` or the inline in the other
  order, that fold happens and the first `beqz a1` keeps a nop delay slot.
- `ctx = arg1;` placed after the first null test, and the inline called on `ctx`. Without the copy, the first test is
  threaded early, cse sees the second null test as redundant and drops it (81 insns). With the copy the second test
  survives cse and is threaded later, which gives the target's `beqz a1, <join>; move t2,zero`.
- `s32 ffff = 0xFFFF;` right after reading the tail, used for the `prev_idx = 0xFFFF` store: gives a3 to the constant
  and a2 to the tail's `%hi` (found by the permuter's earlier run as `new_var5`; the other edits in its best
  candidate, including the duplicated if/else, were not needed).
Ruled out on the way: `var_t2 = 0` hoisted above the first test (both tests merged), `if (arg1 == NULL) ... else`,
an s32-returning inline (fold happens again), a copy of `arg1` taken before the first test (85 insns).

## Original-bug reproduction (2026-12-01)

`spawnInheritedNpcVariantA`, `B` and `C`: **MATCH**, reproducing the original. A and B leave `msg.unk0C` and `msg.unk10` unset (B also `msg.unk08`; the target stores only type, parent slot, `unk04` and `unk14`). C ignores the result of `computeNamedAttachPointTransform`, so `mtx` and `attach` stay unset when it fails. B first scored 2 and 102 instructions against 101 until `unk08` was left unset too.

## Depth pass (2026-12-03): spawnChildNpcWithTransform

**MATCH** (325 insns), from the build-check fork's version with its two `__asm__` barriers and its register-asm
variables replaced by legal C. First compile of the fork shape (barrier-free, `extern u16 gNpcCategoryHeadChildNpcs;`)
scored 60. What each step took:

- **Types.** Local `struct ChildNpcData` (the per-NPC block at `self->unk04`: `Mat4x3 mtx`, `Mat4x3 localMtx` at
  0x30, `Vec3f offset` at 0x60, slot halfwords at 0x6C/0x6E, attach model/index at 0x70/0x74, `s16 type` at 0x76,
  `u16 flags` at 0x78) and `struct ChildSpawnMsgView`, a halfword view of `struct InheritedSpawnMsg` (the handler
  reads `lhu 0x12`, the low half of `unk10`). Callee prototypes come from `main/192E0.h`, `main/math_vec_trig.h`,
  `main/matrix_frame_math.h` (now included); `computeNamedAttachPointTransform` keeps the file's local prototype.
- **`gNpcCategoryHeadChildNpcs` declared as an array** (`extern u16 gNpcCategoryHeadChildNpcs[];`, read as `[0]`): gcc 2.8.1's
  alias rule lets sched1 move a scalar global load above stores through struct pointers, and the target keeps the
  `lhu` after `self->unk08`/`unk0C` stores. The array access is in_struct, so it stays (this is what the fork's
  `__asm__` array alias was for). Score with the copy fixed: 9 -> 2.
- **Case 3's next-slot lookup is an inline copy of `getNextNpcIndexInChain`** (`nextSlotNpcTypeIdInline`). Written
  out (both with the fork's integer address and with `gNpcSlotList[h].next_idx`) local-alloc tied the entry address
  to the `sll` result (v0); through the inline it lands in v1 as in the target (the fork forced this with register
  asm). 2 -> 0.
- **The message pointer copy `a = arg2`** (s0, with arg2 kept in s5 for the type-2 `lw 8(s5)`): cse makes arg2 the
  canonical register (its last use is later) and deletes the copy (score 54, frame 8 bytes short). The fork used
  `__asm__("" : "+r"(a))`. Legal form: the copy in both arms of a no-op if/else. With a `>` test (any register) the
  extra arg2 reference raised its global-alloc priority above the constant 2's (arg2 4 refs over 114 insns vs the
  constant's 3 over 80), giving s4/s5 swapped, score 8. An `==` 2 test adds a reference to the constant-2 pseudo
  (cse reuses it for the compare) and matches: `if ((s32)self == 2) { a = arg2; } else { a = arg2; }` (also
  matched with `buf`, `arg2`, `self->unk14` as the tested value). Tried and failed: `a = arg2` at function level,
  a dead `a = NULL;` after the slot block (makes `a` canonical and drops arg2's copy, score 33).
- `PARENT_MTX` stays a macro: as a `static inline` returning the pointer, the result goes to a1 and is copied to s1
  (score 39).

Original-game behaviour: on message 1 the handler copies `model` (0xC) and `attach` (0x12) for every type; the
callers that leave them unset are already documented above and in ISSUES.md. Nothing new to add.

Nothing needed outside the file. `check_func.py src/main/npc_slots.c`: 28 matched in C, OBJECT MATCH.

## Owner decision (2026-12-03)

The owner rejected the `(s32)self == 2` no-op branch. The function is back in `INCLUDE_ASM` with the trick-free draft beneath it
(score 54); the section above records what the trick did. A match needs a form that reads like real code.

## Depth wave 16 (2026-12-03): spawnChildNpcWithTransform

**MATCH** (325 insns) with the same identical-arms branch, now on a test that means something in this function: the
spawn type of the message (type 2 is the case that reads the offset through `arg2` again):

```c
if (((struct ChildSpawnMsgView *)arg2)->type == 2) { a = arg2; } else { a = arg2; }
```

Commented in the code as an owner-approved dead-code trick (`TODO(revisit)`). If the owner rejects identical arms on a
real-looking test here too, the function goes back to the score 54 draft; nothing else in the file depends on it.

**Why a plain copy cannot survive (read from the `.cse`/`.cse2` dumps).** `a = arg2` is the first insn of case 1 and
the first use (`lw a1,4(s0)`) is the next one. cse's `make_regs_eqv` keeps `arg2` canonical (its last use, the type-2
read, is later than any use of `a`), so every use of `a` reachable on a followed path is rewritten to `arg2` and the copy
dies. To keep both registers, something must end cse's extended block between the copy and the first use, in **both**
cse passes:
- `do { a = arg2; } while (0);` ends the block in cse1 (a `NOTE_INSN_LOOP_END` stops `cse_end_of_basic_block`), and
  `a` survives cse1 with 10 refs, but cse2 runs with `after_loop` set, ignores the note and merges them (score 54).
- An if-then between them does nothing: `-fcse-skip-blocks` follows the branch around a body with no labels
  (`if (buf == NULL) zero = 0.0f;` etc., score 54); its dead set is also removed by `delete_trivially_dead_insns` when
  the variable has no other use.
- An unused label, a `goto` to the next statement, a `switch` with only `default`, `register`, `const` on the parameter
  or on `a`, a declaration initialiser, the copy at function level, a cast through `u32`, `+ 0`: all 54.
- Only an if/else join stops both passes (the else label follows a barrier, the join label ends every path). The arms
  are merged by jump2. Which test: `== 2` reuses the outer switch's constant-2 pseudo; any other test (`arg2 != NULL`,
  `->mtx != NULL`, `->flags & 1`, `->type == 0`, `== 1`, `<= 1`, `->parentSlot == 0xFFFF`) gives score 8 (the second
  copy raises arg2's global-alloc priority above the constant's: s4/s5 swapped). `->type == 2`, `!= 2`, with or
  without braces, match.

**The other route, also two tricks (not used).** A dead `a = NULL;` after `buf->linkSlot = slot;` makes `a` the
canonical register (its last use is now past the block end and after arg2's), so every case-1 use stays `a` and the copy
survives; but the type-2 read of `arg2` is then rewritten to `a` too (score 32, 321 insns: type 2 cross-jumps with type
1). It matches only when the type-2 read is also cut off from the copy's path, e.g. by two identical-arms branches before
`PARENT_MTX` in type 2 (one is not enough). `PARENT_MTX` as an inline with an early return, as an if/else or as a
ternary in type 2 does not cut it (jump1 turns them all into the same set-then-branch), score 32.

Permuter: one run (`-j 2`, 25 min) on the trick-free draft. Its only score-0 candidate replaces the final `goto tail;` of
case 3 with `if (a->attach) goto tail; else goto tail;`. That reads `a`, which is never set on the message-3 path
(an unset variable steering allocation: not allowed), so it was not used. It works by the same mechanism as the dead
`a = NULL`: a late reference to `a` makes it cse's canonical register. Everything else it found was brace noise.

## Owner decision (2026-12-04): spawnChildNpcWithTransform

**MATCH (325)** with the identical-arms branch on the spawn message's `type == 2`, which the owner approved as a
`// TODO(revisit):` trick. This is not the rejected `(s32)self == 2`: it tests a real field. The comment in the
code explains why the branch matters (it keeps `a` and `arg2` in separate registers through cse).
