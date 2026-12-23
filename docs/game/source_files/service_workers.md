# src/main/service_workers.c report

## Port from build-check

Compiler: Makefile default. Final: OBJECT MATCH.

- sendServiceMessageAwaitReply (69): MATCH. Uses our `struct ServiceMessage` (unk02 id, unk04 flags, unk08 reply
  queue). The send retry needs the `goto loop_send` form; a plain `while` duplicates the code.
- registerServiceWorker (93): draft, score 1. Added `#include "main/main_heap.h"`. The size computation needs the
  two-step `t` block and the `e` temporary. The single difference is at rom 0x7950: the target `.s` has a raw
  `sw $s5, 0x28D0($v1)` (splat did not pair the %lo with the %hi at 0x793C), while the C emits a LO16 relocation to
  gServiceWorkerList (.bss+0), which should link to the same bytes. Fix for the orchestrator: add to reloc_addrs.txt
  `rom:0x7950 reloc:MIPS_LO16 symbol:gServiceWorkerList`, re-split, then enable the draft (or enable it and confirm with
  the full build and ROM hash). Not verified by a link here.
- File-level `.word 0` in their version is end padding; neither function depends on it.
