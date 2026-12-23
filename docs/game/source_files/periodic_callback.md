
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `installPeriodicCallback` (64): matched at the first try. `q = (u8 *)&D_main_bss_80112910`; the thread is at
  q+0x20, the message buffer at q+0x18 and the OSTimer at q-0x20. `periodicCallbackWorker` was left as it was.

## Legitimacy fixes

- `installPeriodicCallback`, `periodicCallbackWorker`: the pointer arithmetic from `&D_main_bss_80112910` (including
  `q - 0x20` for the timer) is gone. The file now declares `struct PeriodicCallbackState` (0x200 bytes: callback,
  stack, period, `OSTimer`, queue, 2 messages, `OSThread`) at `gPeriodicCallbackState`, covering 0x801128E0-0x80112AE0.
  The splat symbols `..E4`, `..E8` and `..10` are fields of it. The target computing the timer as queue - 0x20 shows
  that the compiler knew both as parts of one object.
- Naming every access through `gPeriodicCallbackState.field` gives the target instructions exactly. A local base pointer
  (`state = &gPeriodicCallbackState`) does not (66 instructions instead of 64).
- Only relocation names differ, so `check_func.py` shows `DIFF` (6 and 2) until `reloc_addrs.txt` has these lines:
  ```
  rom:0x7F98 reloc:MIPS_HI16 symbol:gPeriodicCallbackState addend:+0x30
  rom:0x7F9C reloc:MIPS_LO16 symbol:gPeriodicCallbackState addend:+0x30
  rom:0x7FDC reloc:MIPS_HI16 symbol:gPeriodicCallbackState addend:+0x4
  rom:0x7FE0 reloc:MIPS_LO16 symbol:gPeriodicCallbackState addend:+0x4
  rom:0x8044 reloc:MIPS_HI16 symbol:gPeriodicCallbackState addend:+0x8
  rom:0x8048 reloc:MIPS_LO16 symbol:gPeriodicCallbackState addend:+0x8
  rom:0x8088 reloc:MIPS_HI16 symbol:gPeriodicCallbackState addend:+0x30
  rom:0x808C reloc:MIPS_LO16 symbol:gPeriodicCallbackState addend:+0x30
  ```

## Data and bss (2026-12-12)

The file defines its bss range of `asm/data/main/801128E0.bss.o` (0x0-0x200): `struct PeriodicCallbackState
gPeriodicCallbackState` (0x200 bytes), a global in place of the old `extern`. No data, no rodata changes, no fillers.

## Aliases

- `D_main_bss_801128E4` = `gPeriodicCallbackState.stack`
- `D_main_bss_801128E8` = `gPeriodicCallbackState.period`
- `D_main_bss_80112910` = `gPeriodicCallbackState.queue`
