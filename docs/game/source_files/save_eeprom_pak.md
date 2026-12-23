# src/main/save_eeprom_pak.c (Controller Pak / EEPROM save code)

Worker b06560. Compiler: default as built (gcc 2.8.1 -O2). Final check: `OBJECT MATCH`.

Despite the names, only some of these functions touch the EEPROM: `initMemoryPack`, `writePakSaveRecord`,
`readPakSaveRecord` and `readPakSaveHeaders` work on the Controller Pak (osPfs*), the rest on the EEPROM.

## Matched (in C)

- `initMemoryPack(s32 slot)` (155): MATCH. A real `switch` on `osPfsInitPak` (12-entry jump table, emitted by the compiler,
  no rodata problem). The loop is `restart:` + `goto restart`, not `for(;;)`: a real loop makes gcc hoist the
  `lui`s of the globals out of it. The bit-test block is the `if` part and the not-present block (`return 0xB`) is the
  `else` part, with a single `return result;` after the `if`. The inner `switch (cbRet)` with cases 1/0/2 reproduces
  the compare tree; the outer `case 0` (placed after `case 10`) and inner `case 0` share one label (`zero:`).
  The final test is written as two ifs (`cbRet < 0`, `cbRet >= 3`, both `goto done`) so it is not folded into one `sltiu`.
- `readSaveRecordHeaders(mode, slot, dest)` (88): MATCH. Index the destination as `dest + i * 0x10` (no
  `dest += 0x10`) and compute the EEPROM address into a `u8 off` first.

## Left as INCLUDE_ASM with a draft

| function | insns | draft score | why |
|---|---|---|---|
| `writePakSaveRecord` | 223 | 24 | undefined `result` (see below); tail layout |
| `readPakSaveRecord` | 160 | 10 | undefined `result` (see below); s3/s4 swap, one early-return `move v0,s4` |
| `readPakSaveHeaders` | 104 | 12 | structure matches, loop counter / `dest + i*16` pointer swap s2/s3 |
| `initSaveData` | 267 | 32 | not undefined, just layout (below) |
| `writeSaveRecord` | 103 | 30 | undefined `result`; **matches exactly if `result` is left uninitialised** |
| `readSaveRecord` | 90 | 19 | undefined `result`; **matches exactly if `result` is left uninitialised** |

### Undefined-behaviour decision (needs the owner's call)

Four functions return a variable that the original never sets on some paths (it is a callee-saved register
containing the caller's value):

- `writeSaveRecord` and `readSaveRecord`: the `default` of the mode switch (mode other than 1 or 2).
  Callers only ever pass 1 or 2 (`gDefaultSaveDevice` is set to 1 or 2 by `initSaveData`), so it is unreachable in practice.
- `readPakSaveRecord`: `default` of the `osPfsFindFile` switch (return code >= 6).
- `writePakSaveRecord`: `osPfsAllocateFile` code 6 and codes >= 10 (e.g. PFS_ERR_ID_FATAL) leave `s0` unset
  and the function then switches on it. This one is a real (harmless-looking) game bug.

Following the "no undefined behaviour" rule these are left as `INCLUDE_ASM` with drafts that initialise `result = 0`
(so they do not match and `try_enable_drafts.py` will not switch them on). The exact-matching form is the same
text with `s32 result;` (no `= 0`) and nothing else changed:

- `writeSaveRecord`: `s32 result; ... case 1: ... result = 0; osEepromLongWrite(...); break; case 2: ... result = writePakSaveRecord(...)`
  (inside the draft, the `s32 result = 0;` declaration is the only line to change).
- `readSaveRecord`: same, declaration `s32 result;`.
- Without `= 0` the other two reach scores 14 (`readPakSaveRecord`) and 20-23 (`writePakSaveRecord`).

If the owner accepts an uninitialised read here, two functions (103 + 90 insns) match immediately. There is no
legal initialiser that keeps the code identical: any `result = 0` adds one instruction in the prologue or a filled
delay slot on the `default` path (tried).

### Notes per draft

- `writePakSaveRecord(slot, rec, hdr, body, size)`: the second switch (`switch (result)`) is a jump table over
  1..9 in the target, so the draft lists cases 2-5 and 8 explicitly; the write-failure path jumps into the `case 7`
  retry code (`retry:` label). Remaining difference: gcc places the shared `return result` tails differently
  (case 1/9 return, case 6/default return) and the early return after `initMemoryPack` has no `move v0,s6`.
- `readPakSaveRecord(slot, rec, dest, size)`: early return after `initMemoryPack` is `bnez s4; move v0,s4` in
  the target (value copy not CSE'd), and `initResult`/`fileSize` take s4/s3 instead of s3/s4. The callback pair is a
  ternary into a variable: `cbRet = cb != NULL ? cb(result) : 0;`.
- `readPakSaveHeaders(slot, dest)`: matches the target structure exactly (shared `memset` tail via `continue`, `dest + i * 0x10`
  indexing which gives the loop-invariant `move a0,a1` prologue, three pointer increments). Only s2/s3 (counter
  vs strength-reduced pointer) are swapped. Tried: declaration order, `out` temp, ternary for `ext[0]`, hoisting `pfs`.
- `initSaveData(asset, callback)`: loops are `goto`s (`readHeader`, `writeHeader`), the fill loop is
  `i = 0; if (count != 0) do {...} while (++i < count)`, and the record offset needs `off = i * (size + 0x18) + 0x20;
  rec = tmp + off;` to keep `addiu 0x20` before the add. Remaining: the first write-failure callback sequence is
  cross-jumped differently, tmp/asset-pointer registers s2/s3 swapped, and gcc keeps the `lui` of
  `gSaveErrorCallback` in s1 for the later `cb(2)` call (the target reloads it).

## Local declarations added (no header edits needed)

- Externs for `gSaveSiMesgQueue` (`OSMesgQueue *`), `gSaveControllerBits` (`u8 *`), `gSaveControllerStatuses`
  (`OSContStatus *`), `gEepromPresent/ED` (`u8`), `D_main_bss_8011272C` (`u8`), `gEepromHeaderReadBuf[]`,
  `gControllerPakFs[]` (`OSPfs`, stride 0x68), `gGamesaveAssetSaveFileSize/C8` (`s32`: record size and body
  checksum length), `gSaveDataBodySize`, `gSIEventMesgQueue`, `gControllerBits`, `gControllerStatuses`.
- `gSaveErrorCallback` is now `s32 (*)(s32)` (the save-status callback; status codes 2, 5, 7-0xD are passed to it).
  `setSaveDataCallback` casts its `void *` argument.
- `struct SaveCopyHeader { u32 bodyChecksum; u32 headerChecksum; }` (the first 8 bytes of each saved copy; body at +0x18,
  16-byte header block at +8).
- The EEPROM callback result codes seen: 1 = retry, 2 = (for the save-file-mismatch callback) recreate.

## Header declarations that are wrong / suggested fixes

- `include/main/save_eeprom_pak.h` only declares `initMemoryPack`; it could also declare (prototypes as used here):
  `s32 writePakSaveRecord(u32 slot, s32 rec, void *hdr, void *body, s32 size);`
  `s32 readPakSaveRecord(u32 slot, s32 rec, void *dest, s32 size);`
  `void readPakSaveHeaders(u32 slot, u8 *dest);` `u8 initSaveData(void *asset, s32 (*cb)(s32));`
  `s32 writeSaveRecord(s32 mode, u32 slot, s32 rec, void *hdr, void *body, s32 size);`
  `s32 readSaveRecord(s32 mode, u32 slot, s32 rec, void *dest, s32 size);`
  `void readSaveRecordHeaders(s32 mode, u32 slot, u8 *dest);`
  (`src/main/game_settings_save.c` declares some of these locally with narrower types: `u8 readSaveRecord(u8, u8, u8, ...)`.)
- `gSaveDataBodySize` and `gGamesaveAssetSaveFileSize` / `C8` are bss symbols that overlap `gGamesaveAsset` fields
  (`+4`, `+8`): the asm refers to them by their own names, so both must stay as separate externs.

## Reusable tricks from this file

- Functions whose asm reloads `lui` of the same global after a backward branch use `goto` loops (no loop notes), not `for`.
- `if (x) {A} else {B}` ordering decides which block sits at the end of the function: the target's early-failure
  blocks (return 0xB / 0xC) are the `else` parts and a single `return result;` follows.
- A jump table over 1..N needs `case` labels for the unused values (listed explicitly) or gcc uses a compare tree.
- For an EEPROM address `(rec * size + 0x20) >> 3` passed to an `u8` parameter, write `((u32)(...) >> 3) & 0xFF`.

## Permuter pass (2026-11-29)

- `readPakSaveHeaders`: MATCH. Wrapping the `memcpy(dest + i * 0x10, hdr, 0x10)` in `do { } while (0)` puts the loop
  counter and `dest + i*16` back in the target's s2/s3.
- `readPakSaveRecord` (permuter 490 -> 75), `writePakSaveRecord` (870 -> 440) and `initSaveData`
  (725 -> 665) improved; the first went into the seeded pass.

## Depth pass (2026-11-30)

`initSaveData` now matches. The two write functions match exactly only with `result` left uninitialised like the
original, so they stay `INCLUDE_ASM` with drafts whose sole difference is the `result = 0` initialiser.
`check_func.py` ends in `OBJECT MATCH`.

- `readPakSaveRecord`: score 10 (unchanged number, but now the only difference is the `result = 0`
  initialiser). The early `if (initResult != 0)` must be `goto end;` with `end: return initResult;` as the last
  statement: a direct `return initResult` lets cse drop the `move v0,s4` (v0 still holds the call result), while a
  jump to the shared final block keeps it as a delay-slot copy. This also fixed the s3/s4 swap. With `s32 result;`
  left unset like the original (osPfsFindFile codes >= 6 or < 0 skip every `result =`) the function is an exact
  MATCH (verified). `osPfsFindFile` returns whatever `__osCheckId` / `__osContRamRead` return (and in libultra J+ `__osPfsGetStatus`, which can pass on `__osSiRawStartDma`'s -1), so the unset
  path is not provably unreachable; this needs the owner's call (same situation as `writeSaveRecord` /
  `readSaveRecord`, which are committed in the uninitialised form).
- `writePakSaveRecord`: score 24 -> 13, again only the `result = 0` initialiser left; with `s32 result;` it is an
  exact MATCH (verified). Fixes: early return as `goto end`; the delete-success path is `goto allocate` (the old
  draft had `goto restart`, a behaviour difference); the shape is `if (result != 0) { cb; switch (result) {...} }
  else { write ...; if (osPfsReadWriteFile(...) == 0) goto end; result = 5; cbRet = ...; retry: if (cbRet) goto
  restart; } return result; end: return initResult;` with `case 7: goto retry;` and every other case `break`. The
  unset read here is reachable (osPfsAllocateFile codes 6, >= 10), so it is a real game bug and should stay a draft
  unless the owner accepts it.
- `initSaveData`: MATCH (was score 32). The first write-failure callback is a ternary (`cbRet = cb != NULL ? cb(9) : 0;`)
  while the second keeps `cbRet = 0; if (cb) cbRet = cb(9);`: cross-jumping then merges only the `jalr` tail, as in
  the target. Making the cb(8) call after the header compare a ternary as well stops gcc from keeping the
  `lui %hi(gSaveErrorCallback)` in s1 for the later cb(2). The fill loop can be a plain `for`. The last piece (tmp vs the loop copy of
  `&gGamesaveAsset` in s3/s2 instead of s2/s3) came from a permuter run: each write-failure path gets its own
  `if (cbRet == 1) goto writeHeader; D_EC = 0; D_720 = 2; rs_free(tmp); return 0;` tail. jump2 cross-jumps the two
  tails back into one, but at register allocation time `tmp` has the extra `rs_free` reference and wins s2. (The
  permuter found it as a no-op `if (gEepromHeaderReadBuf) {tail} else {tail}`; writing the tail per path is the
  natural form of the same thing.) Tried without effect before that: `u32 off`, `off + tmp`,
  `&tmp[off]`, an assignment inside the add, declaration order of tmp/i; turning the `writeHeader` goto loop into
  a `do {} while` hoists four `lui`s into s-registers (worse, 38).

Orchestrator follow-up (2026-11-30): `struct SaveCopyHeader` now has `header[0x10]` at 0x08 and `body[0]` at 0x18, so
the `(u8 *)buf + 8 / + 0x18` offsets and the `((u32 *)rec)[0/1]` stores in initSaveData are field accesses. Every
match kept.

Owner decision (2026-11-30): `writePakSaveRecord` and `readPakSaveRecord` are enabled with `s32 result;`
left uninitialised, as the original does (unhandled osPfsAllocateFile / osPfsFindFile codes leave it unset). Both
match; each has a comment saying we believe this is how the original code worked. This is a deliberate, owner-approved
exception to the no-UB rule for these two functions only.

## Data and bss

Defined all 15 labels of 0x801126C0-0x80112900 in address order. `gGamesaveAsset` is the full `struct gamesave_asset` (0x20); fillers `D_main_bss_801126F4` (u32) and `D_main_bss_801126F8` (u8[8]) before the 8-aligned `gEepromHeaderReadBuf`. `gControllerPakFs` is `OSPfs[4]`. Dropped the "Interim BSS externs" comment.

## Aliases
- `gGamesaveAssetSaveFileSize` = `gGamesaveAsset.save_file_size`
- `gGamesaveAssetSaveDataSize` = `gGamesaveAsset.save_data_size`
(accesses rewritten as fields; other files do not use them.)

`check_func.py`: OBJECT MATCH.
