# mission_overlay/objective_tracking

## Second pass

`dealDamagetoDatItem` (93): left as a `NON_MATCHING` draft, score 35. The logic is complete and correct, the diff is
register allocation only:

- Target: `item` (the `getLevelDatItemByName` result) in s0, `result` (the s32 accumulator, set to 0 before the call)
  in s1, `damage` in s2. Mine puts `result` in s0 and `item` in s1.
- In the target the damage-the-record branch (`else` of `item->unk6 != 0xFFFF`) addresses the record through a3
  (`move a3,s0` right after loading `gMissionDifficulty`), and its last argument load is `lw a3,0x74(a3)`. So
  the original had a separate pseudo for the record pointer in that branch. A plain `rec = item;` copy, a
  `static inline` helper taking the record, and a cast through another type were all copy-propagated away by gcc.
- Tried: declaration order of `item`/`result`, `result = 0` before/after the call (after the call makes result a
  caller-saved temp and is worse, score 37), `rec = item`, inline helper, `<= 0xFFFF` vs `> 0xFFFF` for the damage clamp
  (the `<=` form matches the branch layout). Permuter, 10 minutes, best 700 vs base 770 (not useful).
- The 16-bit damage field is chosen with `slt`, so `damage` is compared as `s32`. The header (and the callers
  `lv_0.c`, `lv_3.c`) use `u32`; the draft keeps `u32` and casts for the compare.
- The draft uses a local `struct DatItemDamage` (u16 0xFFFF, u16 0xFFFF, u16 7, s16 clamped damage, s32 0 at 0x18..0x20
  of the frame) for `slotDispatcherIter(slot 5, ...)` and the same `{u16 0xFFFF; s16 -1; s32}` query shape as
  `getDatItemHealth` in `dat_item_helpers.c` for slot 0xB.
- Includes `main/npc_slots.h`, `main/dat_file_loading.h`, `main/dat_npc_setup.h`, `mission_overlay/npc_actor_helpers.h` were added at the top for the
  draft; they do not change the object.

## Depth pass

`dealDamagetoDatItem` (93): MATCHED (was draft, score 35), from the RTL dumps in about 20 minutes. Steps:

- Fork shape (`~/rs64_work/build-check-fork`): no early `return`s in the query branch (`if/else` setting `result`,
  then the common `return result`), and `*p -= damage; result = *p;` in the record branch (35 -> 13). The early
  returns made the query results land in v0 instead of `result`'s s1. The fork kept the record copy with
  `__asm__("" : "+r"(item))`, which is not allowed.
- The missing `move a3,s0`: `.cse` / `.cse2` showed cse replacing `rec` with `item` and deleting the copy. cse keeps
  the copy only when `rec` is live outside the cse block (`make_regs_eqv`). A no-op if/else with the copy in both
  arms does that: jump1 hoists an arm of one single set, so each arm needs two sets. The arms are
  `idx = gMissionDifficulty; rec = item;` under `if (damage > 0)`; jump2 cross-jumps them after reload.
- With the subtraction inside the arms the copy was there but item/result were swapped (score 20): `.greg` showed
  result (9 refs over 29 insns, priority 3*9/29) beating item (3*9/48). Moving the subtraction and store after the
  join cut result to 7 refs (2*7/29 < 3*9/48), so item gets s0 (13 -> 2).
- Last pair (`move a3,s0` before the `lui` instead of after the `lw`): write `idx = ...` before `rec = item` in the
  arms (2 -> MATCH).
- `result = *p - damage; *p = result;` combines the `subu` straight into s1; the target's `subu v0` + `move s1,v0`
  needs `*p -= damage; result = *p;`.
