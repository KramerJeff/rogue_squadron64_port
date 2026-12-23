# main/main_heap

## Port from build-check

All 5 tier A functions matched (gcc 2.7.2 -O2, as built); the file has no INCLUDE_ASM left. The old
`initMainHeap` draft is gone.

- `ensureFramebufferHeap`, `rs_free`: matched from their C. Both need an artifact, each confirmed by removing it:
  the `u32 *end` pointer to `D_main_bss_801163E4`, and the `u8 ok = !(p->state & 4)` bool in the free helper.
- `buildHeapFreeList`: their three copies of the body (one standalone, one per caller) are not needed. One
  non-static `inline` definition matches itself and is inlined into `initMainHeap` and `rebuildMainHeap`.
  The message queue setup is a `static inline initHeapLock()` (without it the standalone copy keeps
  `&gHeapLockQueue` in a saved register). The leftover size is written as `(u32)(avail - size)` in both places,
  with no variable: a separate `diff` variable matched only `initMainHeap`, and reusing the block-end variable
  matched only the other two.
- `initMainHeap`, `rebuildMainHeap`: each needs an unused `u32 pad[2]` (frame is 8 bytes short without it).
  Their fork had the same space as unused arrays inside per-caller helpers.
- `rebuildMainHeap`: the loop condition reads `*(u16 *)b`. With `b->state` the first load is scheduled
  above the four global stores (score 6).

Local externs added: `D_main_bss_8011A89A`, `gBootConfigPtr`, `D_main_bss_801163E4`; included `main/video_scheduler.h`
(`acquireFreeBufferSlot` is declared `s32` there; cast at the call).
