# menu_overlay/menu_init_and_unlocks report

## Breadth pass (worker b12ca40)

Compiler: default (gcc 2.8.1 -O2). `check_func.py` ends in `OBJECT MATCH`.

### runDebugOptionChooser (212 insns): MATCHED
- Real `switch` (cases 1..5), the jump table and the strings are emitted by the compiler; the nine `INCLUDE_RODATA`
  lines (strMenuALPHA ... D_menu_overlay_800A7644) were deleted. The two pointer tables are local initialised arrays
  (`char *names[8] = {"ALPHA","BETA","GAMMA","DELTA"}`, `char *names2[3] = {"INTRO","EXTRO","SPECIAL"}`).
- Stack order is declaration order, ascending: `texts[0x20]`, `line[0x80]`, `names`, `names2`, `note[0x80]`.
- `sel = last = 0;` (one statement) gives the `move s3,s2` the target has.
- Takes a second argument (`char *title`, unused in the body) because `menuOverlayInit` passes one.

### menuOverlayInit (330 insns): DRAFT, score 65
Draft sits under the `INCLUDE_ASM`. The control flow (all 11 states, shared `state = 11` tail via `goto set11`, shared
`crawl` tail) and almost all registers match. What is left:
1. Register numbering inside the `menuScreenBootConfigs` entry block (target: table base in t0, index v0, entry
   pointer v1, `x = t->u14` kept in a0; ours: a0/v1). Tried: `&tbl[idx]`, `tbl + idx`, `t = tbl; t += idx`, a local idx.
2. Relocation difference: the target has 15 stores `sh reg,-0xB0($s1)` where splat did not pair the `%lo` with
   `gMenuOverlayScreen`. These need reloc_addrs lines (all `MIPS_LO16`, symbol `gMenuOverlayScreen`,
   addend +0x0):
   rom:0x12CC88 12CC94 12CCC0 12CCDC 12CCFC 12CD48 12CD8C 12CDA8 12CDB8 12CE00 12CE1C 12CE34 12CE44 12CE74 12CE88
   (format `rom:0xXXXXX reloc:MIPS_LO16 symbol:gMenuOverlayScreen addend:+0x0`).

Tricks that mattered: the last parameter is NOT narrowed in the target (`andi a1,s4,0xff` only at the call), so it is
`s32 arg2`, not `u8` as in the header; the draft wraps the header include in `#define menuOverlayInit menuOverlayInit_hdr`
/ `#undef` to avoid the conflicting declaration. State 11 stored in three explicit places (not a goto) so the constant
11 is hoisted into s8 like the target; the crawl-id test is `if (id != 0xFF) state = 6; else state = 11;`.
Calls whose results are `andi 0xFF`'d in the target need `(u8)` casts on `runLevelSelectScreen` (header says s32).

### Header fixes wanted
- `menuOverlayInit(struct GameSettings*, u8, s32)` (last param).
- `runLevelSelectScreen` returns `u8` (callers mask with 0xFF).
- Add `s32 runDebugOptionChooser(u8, char *);` and declarations for the draft's externs
  (`gMenuOverlayScreen` u16, `gSavedBootConfig` u8[0x50], `menuScreenBootConfigs` table of 0x1A-byte entries).

## Depth pass

### menuOverlayInit (319 insns): MATCHED (was draft score 50)
Started from the permuter lead (best candidate scored 10 on its scale), tried its edits one at a time:
- `e = t->uE;` right after the `u18` store, used in the `u24` store: moves the `lhu 14(t)` ahead of the
  0x400/0x200 stores and puts `x = t->u14` in a0, which brings back the target's `bnel` with the duplicated
  `addiu a0,s0,16` (318 -> 319 insns). Score 50 -> 46. Required (dropping it later gave 29).
- `base = menuScreenBootConfigs;` hoisted before the loop (before `zmemcpy`): fixes the whole entry block's
  registers (base t0, idx v0, entry v1). Score -> 1; only `addu v1,t0,v1` vs target `addu v1,v1,t0` was left.
  Without the hoist (table symbol inline in the expression) it is 6.
- Operand order of that `addu`: `&base[i]`, `i + base`, a local `idx` with `base + idx` / `t = base; t += idx`,
  `(u8 *)base` byte arithmetic, and moving the `base` declaration all stayed at 1. What matched: integer
  arithmetic, `t = (struct MenuModeEntry *)(gMenuOverlayScreen * sizeof(struct MenuModeEntry) + (u32)base);`.
  Pointer `+` gets canonicalised with the pointer first; an integer `+` keeps the source operand order.
Nothing needed outside the file. The header-fix wishes listed above still stand.

## Data and bss

Data: menuScreenBootConfigs, dLevelByDemoId, debugChooserCameraSetup (local struct), debugChooserCameraMatrix (explicit zero init so it stays in .data), D_menu_overlay_800CD468. bss: gMenuOverlayScreen, filler D_menu_overlay_800CFF58 u8[8], gSavedBootConfig. No aliases. OBJECT MATCH.
