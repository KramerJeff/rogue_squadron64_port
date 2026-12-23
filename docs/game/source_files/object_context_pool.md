# object_context_pool

## Port from build-check

`createAndInitObject` (63) matches with no changes beyond translating to local structs (`UnkPooledObject`,
`UnkObjectSpawnData`; the pooled object has its payload at +0x1AC). It returns `s32` (0/1); `struct D_80130BB8_type`
fields used are `unk10` (+0x10) and `unk16` (+0x16).

Callers declare it locally as `void createAndInitObject(...)` (`main/world_devastator.c`, `mission_overlay/npc_probe_droid.c`, `npc_tank_droid.c`,
`npc_wingman.c`); the header `mission_overlay/object_context_pool.h` does not declare it. No header change is required.
The file's other two unmatched functions are tier B and were not attempted.

## Pool allocator (tier B, now matched)

`allocObjectPoolNode` (158) and `unlinkAndFreeChildNpcNode` (84) match; the file is `OBJECT MATCH` with only the
`fake_func_800EC6EC` padding left in asm.

The pool is a list of 0x6C0-byte blocks: `free` count at +0, four per-slot free flags at +1..+4, `prev`/`next` at
+8/+0xC, then four 0x1AC-byte slots from +0x10. Each slot starts with `{block, count, index}`; the pooled object IS
the slot. `gObjectPoolOpenBlocks` holds blocks with free slots, `gObjectPoolFullBlocks` full blocks. The
globals are now typed `struct PoolBlock *` (same symbols).

Tricks / notes:
- `n = (size + 0x1AB) / 0x1AC` gives the `srl 2` + `0x4C8F8D29` multiply (gcc strips the two low zero bits of the divisor).
- The free-slot search is the original's off-by-one `for (i = 0; i < 4 - n; i++)` (the last window start is never tried).
- The first block's init loop reuses `n` as its counter (matching trick, same saved register).
- The new-block init loop uses a separate counter `k` and a pointer `p = (u8 *)blk + 3` with `p[1] = one`; `one = 1;`
  is a named constant that moves the `li 1` before the counter setup (matching trick).
- `wasFull` is a `u8` (found with the permuter); `s32` leaves the `sltiu` in the branch delay slot.

## Data and bss

Defined in C: bss `gObjectPoolOpenBlocks`, `gObjectPoolFullBlocks` (struct PoolBlock pointers). No aliases.
`OBJECT MATCH`.
