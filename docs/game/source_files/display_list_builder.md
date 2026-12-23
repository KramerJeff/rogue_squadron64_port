# src/main/display_list_builder.c - breadth pass report

Compiler: as built (gcc 2.7.2 -O3, from the Makefile). Final: `51 matched in C, 27 still asm, 0 not matching`, `OBJECT MATCH`.

## Matched (15)
resetFaceBuckets (33), enqueueMeshForDeferredRelease (45), patchFrameBufferCommands (45),
bufferArbiterProducerScanWait (71), recordDeferredDrawRefD (72), recordDeferredDrawRefC (75),
reserveColLoadSlots (80), transformLightByType (95), frameStartReset (100), traverseSceneGraphRecursive (112),
processMeshdef1ForLod (117), initVideoBootWrapper (122), drainMeshReleaseQueue (125), releaseFrameDLChunks (178),
advanceVideoFrame (183).

recordDeferredDrawRefC/D used to sit in an old `#if 0 / #else INCLUDE_ASM / #endif` block; that block is gone now that they match.

## Drafts (`#if 0 // NON_MATCHING`, below the INCLUDE_ASM line)
- applyMeshDLPatches, score 25: only regalloc is off. dlB gets a0 where the target uses a1, and p gets a1 where the target uses a0. Changing declaration order, adding a flags temp, using an inline helper for the "walk to last" loops (worse) and dropping the `m` local did not fix it. The MEM_IN_STRUCT trick (see below) was not tried here yet.
- bindFaceVerticesToCache, score 42: regalloc in the first loop (i, missing count, slots pointer). In the fill loop the D_801142C0 stamp load is hoisted above the vtx store. The target reloads it, so this is probably the in-struct alias heuristic again. The slot table is two overlay arrays: gVtxCacheSlots for vtx and gVtxCacheSlotStamps for stamp, both with stride 4.
- appendRdpStateDl, score 67: the first DL write's pointer post-increment is scheduled differently, and t0-t3 are allocated differently. The RDP_W macro (`Gfx *_g = pkt++` form) fixed most of the other writes.
- drawTextGlyphRect, score 80: the target keeps the s16 args unextended in registers and re-extends them at every use (`sll 16; srl 31` sign tests). s32 params with (s16) casts made it worse. Probably needs the exact original param typing.
- timeSnapshotFiller, score 63: rodata layout is right; it needs a single CYCLES_TO_SEC computation before the EAF/EAE branch. Two problems remain. The address `osClockRate+4` is CSE'd into s1 across calls, where the target re-materialises it with lui after the calls. `acc->b` is addressed as sym+4 where the target goes through the base register. gFrameRenderStateFrameCounter and gTimeSnapshotPrevTime are declared as `struct { u32 v; }` so their reloads match. The osClockRate low word is read through `extern u32 osClockRateWords[2] __asm__("osClockRate")`.

## Not attempted (all still INCLUDE_ASM)
201-400: emitTexturedFaceGeometry (203), sortSpriteFaces (206), emitFaceDLCommands (229; m2c shows it inlines a bindFaceVerticesToCache-like loop), renderUnlitMeshFaces (272), sortLitMeshFaces (287, float), processSceneNode (373, float), initRenderSubsystem (388, owns the "mat_default" string and floats).
401-600: submitGfxFrame (413), emitMaterialTexturedDL (447), emitMaterialTexturedDLAlt (449).
Over 600 (skip per brief): renderLitTexturedMeshFaces, emitTexturedFaceDl, emitScreenOverlayFill, buildOrientedFaceGeometry, renderFlatMeshFaceGroup, beginFrameDLChunk, emitFrameClearDl, setupCameraMatrices, submitSceneNodeRender, drawGlyphGrid, renderLitMeshFaceGroup.

## Reusable tricks found in this file (gcc 2.7.2 -O3)
1. **MEM_IN_STRUCT aliasing heuristic.** gcc 2.7 assumes a struct/array store (in_struct) cannot alias a scalar global at a fixed address. Three things follow:
   - If the target reloads a scalar global after a struct or array store, make the load in_struct. Read it through a struct-typed alias: `extern struct { u8 v; } X_s __asm__("X");` (releaseFrameDLChunks, timeSnapshotFiller).
   - If the target does *not* hoist a global load above a pointer store, make the store non-struct: `u32 *g = (u32 *)gfx; g[0] = ...; g[1] = ...;` (reserveColLoadSlots).
   - A second alias of the same symbol (another struct type with a different asm alias) gives a separate SYMBOL_REF that CSE will not merge with the first. releaseFrameDLChunks's final reload needed this.
2. **Separate auto symbols for struct fields.** splat made symbols for some fields, e.g. D_80112B34/44/48 inside the D_80112B30 entry array, and D_80113242 inside D_80113240. check_func compares the reloc symbol name plus addend, so declare per-field overlay arrays with the same stride (drainMeshReleaseQueue, bindFaceVerticesToCache).
3. **`volatile u8 *flag = &G;`** keeps the address in an s-register and stops the store from being moved into a jal delay slot (bufferArbiterProducerScanWait).
4. **Copy for inlining.** bufferArbiterProducerScanWait is inlined into advanceVideoFrame, but the inlined copy reads D_80128EAD directly while the out-of-line copy goes through an s3 pointer. I could not get both from one source, so advanceVideoFrame calls a `static inline` copy without the count pointer. A follow-up worker could look for a single source that gives both.
5. Smaller fixes:
   - `x ? 0x2000000 : 0x3000000` gave the target's `sltiu/negu/and/or` sequence (patchFrameBufferCommands).
   - An early `if (!x) return 0; ... return 1;` gave beqzl. Writing the success path inside `if (x) { ...; return 1; } return 0;` matched (initVideoBootWrapper).
   - A u8 param that is used raw in an add but masked in compares should stay a `u8` param; do not copy it to a local (reserveColLoadSlots).

## Local declarations added (in this file only)
- Header workaround: `#define enqueueMeshForDeferredRelease enqueueMeshForDeferredRelease_hdr` around `#include "main/display_list_builder.h"`. The header declares it `void`, but it returns s32 (0/1); callers in mesh_objects.c and intro_crawl.c ignore the result. **Header fix suggested:** `s32 enqueueMeshForDeferredRelease(struct meshdef1*);`.
- gMaterialBucketsStamps was `void *` here; it is now `u8 *` (resetFaceBuckets indexes it).
- New local structs:
  - MeshReleaseEntry and its overlays (0x1C each)
  - MeshdefDL: overlay of meshdef1 with DL buffer pointers at 0x3C..0x58, flags at 0x0C, word at 0x2C
  - SceneLight (light: type at 0x08, view-space pos/dir at 0x38/0x44, range 0x30, cone angle 0x34, cos 0x54)
  - SceneGraphNode, SceneMeshNode
  - SceneRenderCtx (lights at 0x04, mtx at 0x2C)
  - MeshFace and VtxCacheSlotVtx/Stamp
  - GspTaskYield: overlay of gspTask; OSTask is not visible in this TU
  - FrameTimeAccum
- Local prototypes for video_scheduler/192E0/math_vec_trig/vi_mode_timing functions (processSceneNode returns u8, initRenderSubsystem returns u8), plus `initVideoSubsystem(s16, s16, u16, u16, s16, s32 x9, u8, s32)`. initVideoSubsystem is not declared in any header.
- Asm-label aliases (same symbol, different C type):
  - `D_main_bss_801163BC_s` (scalar u8 view of the D_801163BC array) for recordDeferredDrawRefC/D
  - `D_main_bss_8011A899_s` / `_t` (struct views) for releaseFrameDLChunks
  - `osClockRateWords` (draft only)

## Yaml/Makefile
None needed.

## Depth pass

All six assigned functions match; `check_func.py src/main/display_list_builder.c` ends `57 matched in C, 21 still asm, 0 not matching` / `OBJECT MATCH`. Nothing outside the file needs changing.

### applyMeshDLPatches (78) - MATCHED (was draft, score 25)
- Splitting the first use of `w` into its own `flags` local fixed the a1/v1 regalloc in the loop (25 -> 16).
- Permuter run 1 (900 s) found nothing usable: its best candidate read `m` uninitialised. A side candidate reused `sel` as a temp in the switch cases (16 -> 13). Run 2 was stopped once the hand match landed.
- What matched: `dlA = m->b[sel ? 0 : 1]` in place of `*(sel ? &m->b[0] : &m->b[1])` (13 -> 7). Then the parameter declared as `struct MeshdefDL *m` in place of a `meshdef1 *arg0` with a cast local (7 -> 0); the cast copy had pushed `m` out of a0. Once it matched, the `sel` temp reuse was no longer needed and is gone. No header declares this function, so the param type is local to this file.

### bindFaceVerticesToCache (139) - MATCHED (was draft, score 42)
- `gVtxCacheSlotStamps[base++].stamp = ...` (post-increment inside the stamp store) made the target's re-derived index and the late stamp load (42 -> 23).
- The first loop is a `static inline u8 lookupCachedFaceVerts(u16 *idx, u8 n, u8 *sl)` that returns the miss count. The u8 return value gives the `andi`+`move` for `ret`, the `bnel`, and the i/v/s registers (23 -> 2).
- `for (i = 0, bit = 1; ...)` in place of `bit = 1;` before the loop fixed the last scheduling pair. Moving `bit = 1` above `*mask = 0` made it worse.

### emitTexturedFaceGeometry (203) - MATCHED (new)
- Local structs TexFace (flags, offs word, matIdx), FaceVtx (8 bytes; the struct copy gives lwl/lwr), FaceMeshCtx (flags 0x0C, verts 0x24) and MaterialParams (copied from texture_loader.c). Added a prototype for `transformAndEmitFaceVertices(u32 *, u16 *, u32 *, void *, u32 flags, MaterialParams *, s32, ctx *)`; it is in 192E0 asm and no header declares it.
- Loop increments: `for (i = 0; i < n; i++, bit <<= 1)` puts the reduced idx giv increment before `bit <<= 1`.
- In the float loop, `vtx[j].x/y/z` with its own counter `j++` avoided a `vtx+4` giv (2 extra insns) that `vtx->x ...; vtx++` produces. The copy loop is `*vtx++ = srcVtx[i]`.
- Reading `face->flags` after computing idx/col fixed the prologue scheduling. The 256.0f literal lands in rodata in the right place.

### sortSpriteFaces (206) - MATCHED (new)
- Local structs SortFace, SortFaceList (head at 0x20) and FaceBucketNode {next, face}; the node pool is `(FaceBucketNode *)gVideoThreadStack`. Externs: gBucketClearsPerFrame, `gDepthBucketHeads[0x200]`, and gMaterialBuckets as `void *`.
- The `(flags & 3)` tests are written `if (x) B else A` to get the target branch sense. The clamp is `if (d >= 0) { b = 0x1FF; if (d < 0x200) b = d; } else b = 0; d = b;`.
- One variable `d` serves as both the depth bucket and the material bucket. The material index is read as `d = f->matIdx; if (gMaterialSlots[d].material_type & 1) d = (...[d].D_80128F08_index + 1) * 2; else d = 0;`. A `mat` pointer local always left the final addu operands swapped.
- In the material branch, gMaterialBucketsStamps is read through a struct alias (`D_main_bss_8010E8AC_s`, MEM_IN_STRUCT trick) so that it is reloaded after the node stores.

### emitFaceDLCommands (229) - MATCHED (new)
- Here the stamp is addressed as `gVtxCacheSlots + 2`, not gVtxCacheSlotStamps. VtxCacheSlotVtx now has a real `stamp` field, and the vertex-cache declarations moved up above this function.
- The lookup loop is a second inline helper, `lookupCachedFaceVertsA`, which uses that stamp view.
- gVtxLoad (vertex buffer) and D_main_bss_8011A450 (count) were one struct in the original: the asm reaches the buffer at -4 from a register holding &count. That is reproduced in this file:
  - `extern struct { u8 v; } D_main_bss_8011A450_s` (count, in_struct, so it is reloaded after every array store);
  - `((Gfx **)&D_main_bss_8011A450_s)[-1]` for the buffer inside the count loops;
  - `extern struct { Gfx *p; } D_main_bss_8011A44C_s` for the other buffer reads, so the load stays after the Gfx store.

  A real struct is not possible while the symbols stay split, because check_func compares relocations by name.
- `D_main_bss_8011A450` changed from `s8` to `u8` (lbu; openVtxLoad only stores to it and still matches).
- The G_VTX header word is written out by hand: `0x04000000 | (((n << 10) | (((n * 8 + 0xF) & 0xFFF0) - 1)) & 0xFFFF)`.

### renderUnlitMeshFaces (272) - MATCHED (new)
- Signature `s32 (s32, s32, struct UnlitMesh *)` (a0/a1 unused). Local structs UnlitMesh (flags 0x0C, mats 0x20, unk30, dl 0x54) and UnlitMat (0x30 bytes, overlapping word/byte reads done through casts). New extern `s32 D_main_bss_8011A894`.
- Loop shapes:
  - The slot loop is `for (si = 0; si < 0x40; si++) base[si]` with a `u32 si` and `base = (Gfx **)chunk->displayList`. Loop strength reduction then gives the target's `slot < base + 0x100` test with no guard.
  - Pointer loops and do-while both kept a guard.
- Per-branch block locals: `g`, `t` and `sh` are declared inside each branch. The common `g[9]` store tail is cross-jumped after register allocation, so one shared `g` cost about 30 points.
- Expression details:
  - The second branch's header word must start with the constant: `0x05000000 | ((t & 0xFF) << 16) | ...`.
  - `((t - 1) >> sh) + 1` is written inline twice inside the g[4] expression, not as a separate statement.
- The material lookup uses the same no-pointer form as sortSpriteFaces: `gMaterialSlots[m->matIdx].field` twice.

### Reusable findings
- A `mat = &table[idx]` pointer local in gcc 2.7 -O3 left the addu operands swapped every time. Indexing the table twice and letting CSE merge it matched (twice in this file).
- Shared tails: if the target stores from the same register in two branches and merges the tail, declare the destination pointer separately in each branch.
- A loop over a fixed-size array whose target test is `ptr < base + N` with no entry guard: write an index loop and let loop strength reduction make the pointer.

## Depth pass, wave 3

Final state: `OBJECT MATCH`, 60 functions in C (was 57), 18 still in assembly. Three functions matched
(appendRdpStateDl, drawTextGlyphRect, processSceneNode), one draft improved (timeSnapshotFiller), two new drafts
(sortLitMeshFaces, initRenderSubsystem). Nothing outside the file needs to change.

The RTL dumps did most of the work. Run cpp on the file, then `cc1n64.exe` (under wibo, with the check_func flags)
plus `-dsLtjflgcSR`. That writes `.cse`, `.loop`, `.cse2`, `.flow`, `.lreg`, `.greg`, `.combine`, `.sched` and
`.sched2` next to the input. `.sched` / `.sched2` print each insn's priority and the ready list at every cycle, which
shows why two stores come out in a given order.

### appendRdpStateDl (147) - MATCHED (was draft, score 67)
- The local `RDP_W` macro was the problem: its `do { } while (0)` changed the scheduling of the first write and the
  t0-t3 allocation. Replaced with the real gbi macros, which use a plain `{ }` block (67 -> 2): `gDPPipeSync`,
  `gDPSetDepthSource(p++, G_ZS_PRIM / G_ZS_PIXEL)`, `gDPSetPrimDepth(p++, (u32)gPrimDepth, 0)`,
  `gSPSetGeometryMode`, `gSPClearGeometryMode`. `RDP_W` is deleted. The 0xBE / 0xFFF7CF0F pair stays as raw word
  stores.
- In the else branch, `setGeom |= 1` goes after `gDPSetDepthSource` (2 -> 0).
- The switch tests zero first, outside the switch:
  `sel = flags & 0x30000000; if (sel != 0) { switch (sel) { case 0x30000000: ... case 0x20000000: ... case
  0x10000000: ... } } else { gAntialiasMode = gVideoFlags[0]; }`.
  With `case 0` inside the switch, the case tree splits at 0x10000000. Writing the case labels in 0x30, 0x20, 0x10
  order gives the target's branch senses.

### drawTextGlyphRect (171) - MATCHED (was draft, score 80)
- The prototype's `s16` params were right; the "re-extended at each use" difference came from CSE. With
  `t = 0; if (y0 < 0) {...}`, the skip-blocks path carries `(s16)x0` and `D_8011A83C * 4` across the if. Writing both
  as `if (y0 < 0) { t = ...; y0 = 0; } else { t = 0; }` stops that (80 -> 32).
- Operand order `if (y1 > gScreenHeight * 4)` (32 -> 24).
- The command is `gDPTextureRectangle(p, x0, y0, x1, y1, G_TX_RENDERTILE, s << 5, t << 5, dsdx, dtdy)` with
  `p = gDisplayListHead` (24 -> 1). `u16 s, t` give the `& 0xFFE0` mask (1 -> 0).
- A K&R definition compiles to the same code as the prototype one.

### processSceneNode (362) - MATCHED (new)
- New fields in `struct SceneMeshNode`: lod 0x08, flags 0x0C, lodDist 0x1C, flags2 0x2C, frame 0x30, dlA 0x34,
  dlB 0x38. traverseSceneGraphRecursive only uses `next`.
- New declarations:
  - per-field views of the two draw-ref tables: gOrderedDrawDl/404/408 (stride 0xC) and
    gDepthDrawEntryDl/C10/C14/C18 (stride 0x14);
  - gMeshCommitQueue as an array of node pointers;
  - prototypes for the asm functions renderLitTexturedMeshFaces, renderFlatMeshFaceGroup and renderLitMeshFaceGroup,
    all `(f32 (*)[3], f32 (*)[3], struct SceneMeshNode *)`;
  - submitSceneNodeRender now returns s32 (processMeshdef1ForLod still matches).
- The in-file prototype of processSceneNode changed from `u8` to `s32`. The draw path returns `ok` with no `andi`,
  while every other return masks, so the function returns s32 with explicit `(u8)` casts. traverseSceneGraphRecursive
  still matches.
- The draw block sits inside the first frame test, `if (D_main_bss_8011A894 == lod->frame) { draw: ... return ok; }`,
  and the four other paths reach it by goto. That is where the target lays it out.
- `if (flags & 8) { if (flags & 0x10) ... }` is nested on purpose: with `&&`, fold merges the two tests into
  `(flags & 0x18) == 0x18`.
- The depth-bucket clamp is in the sortSpriteFaces form. The last dispatch is `r = (u8)...` in
  if / else if / else, then `return r`.
- The `D_main_bss_8011A894_s` struct view for the last frame test keeps its loads after the flags2 store (52 -> 19).
- The 80117C08 entry fields are written in reverse order (C0C, C10, C14) (19 -> 0).
- Both renderUnlitMeshFaces calls pass the node itself (a2 = s1), even on the LOD path. The asm does the same.

### timeSnapshotFiller (216) - draft, score 63 -> 2
What moved the score:
- `gTimeSnapshotSums.a += (arg0->unk0C = ...)`, and the same for `.b`. expand_assignment computes the left-hand
  address first, so &gTimeSnapshotSums is in v1 before the conversion branches and the b accesses stay `4(v1)`.
  With separate statements, cse2 folds `v1+4` to the constant `gTimeSnapshotSums+4`.
- A second alias, `osClockRateWords2`, for the reads after the getViModePeriod call. Its SYMBOL_REF is separate, so
  CSE no longer keeps `osClockRate+4` in s1 across the calls.
- A `t` temporary on the 80128ED8 path gives the f20/f0 pair and the `mov.s`.
- The frame count gTimeSnapshotCount goes through a volatile alias with a temporary:
  `n = v + 1.0f; v = n; unk14 = a / n; unk18 = b / v;`. This gives the reload of the count.
- The `D_main_bss_8011A8C9_s` struct view keeps its lbu after the unk1C store.
- unk10 is stored through a plain `f32 *p`. That store is non-struct, so the count load stays after it.

What is left: sched2 swaps the b store and the count store. In `.sched2` the b store has priority 30, because the b
load into f0 anti-depends on the `+ 1.0f` add, against 28 for the count store. With the target's registers, the two
stores keep their order only if they conflict: either the count store is in_struct with a constant address, or the b
store is non-struct at `4(v1)`.

Tried, no better: struct and volatile-struct views of the count (the address goes into a register), all of
gTimeSnapshotSums volatile, a `f32 *` for the b store (the address folds to a constant and CSE forwards the stored
value), and several statement orders. Permuter, 900 s: nothing better than base.

### sortLitMeshFaces (284) - NEW DRAFT, score 3
- It mirrors sortSpriteFaces: the same ring-buffer clear, the same depth clamp and the same bucket insert.
- New local structs FaceGroup, LitFace and LitMesh. SceneLight gained its `next` field. The SortFace /
  FaceBucketNode block moved above this function. New extern D_main_bss_8011437C: the zero loop runs down from it.
- What mattered:
  - the material path as `d = face->matIdx; if ((tbl[d].material_type & 1) && (face->flags & 4)) d = ...; else d = 0;`,
    with gMaterialBucketsStamps through the `_s` view (90 -> 11);
  - a separate `iz` for the integer depth before scaling (11 -> 8);
  - index-first integer addresses `(face->offset & 0xFC) + (u32)face` and `idx * 12 + (u32)mesh->verts` (8 -> 3).
- What is left: the counter of the 32-word zero loop is in v1 where the target has a0. The pointer is in v0 in both.
  In `.greg` the counter conflicts only with the five argument pseudos and the pointer, so something in the original
  keeps v1 away from it.
- Tried, no better: pointer, index, do-while, count-up, s8 or s16 counter, an inline helper, a second induction
  variable. Permuter, 900 s: nothing better than base.

### initRenderSubsystem (385) - NEW DRAFT, score 33
- The prototype now has real types:
  `(s16 x5, s32, s32, struct DisplayListBuffer *pool, u32 poolSize, Gfx **dlBufs, u8 *, s32, s32 outBuf,
  s32 outSize, u32 flags, u8, u16 nMats, u16 lutSize)`.
  advanceVideoFrame and initVideoBootWrapper still match.
- GspTaskYield gained output_buff (0x28) and output_buff_size (0x2C). It moved above the function, together with the
  rs_malloc / rs_memset prototypes and the new externs.
- What mattered:
  - `strcpy(mat.material_name, "mat_default")`: the builtin expands to the three lw/sw pairs;
  - struct views D_main_bss_8011A8B8_s (address held in s0 across the rs_malloc call) and D_main_bss_8011A8B4_s
    (reloaded in the clear loop);
  - `rm = gVideoFlags; cur = rm + 1;` and `rm[0] = *cur = *cur;`;
  - the two clear loops of resetFaceBuckets written out, with the first loop's limit read through a
    volatile alias. The inlined call keeps a `cnt` pointer; the target does not, and its first limit load stays
    after the 89E flag accesses;
  - D_main_bss_8011A89D / 8011A89E through volatile aliases: `D_main_bss_8011A89B = D_main_bss_8011A89D_v = 0;`
    re-reads the flag, as the target does;
  - `outBuf + (outSize - 0x10)`;
  - `gFrameMtxBuffer1 = *(nv = &dlBufs[1]);` (from the permuter) fixed the s3/s4 order of dlBufs and lutSize.
- What is left: the order of about 25 independent global stores between the rs_malloc calls and the clear loops,
  plus the a2/a3 loop counter that follows from it. The sched1 dump shows that function-unit hazards and register
  weights decide this order, not source order. In the target the registers chain the stores: the 89D value is in a0,
  which the 8B8 limit load reuses, and the 871 value is in v1, which the 89E load reuses. That pins 89B and 871 in
  place in sched2. Mine allocates those values one register later.
- Permuter: run 1 (900 s, from score 67) found the `nv` trick. Run 2 (from score 33, stopped after about 1300
  iterations) found only edits that change behaviour, such as dropping `& 1`. A sweep that moved each of seven statements up to 8 places found only
  the 871 move (41 -> 35).

## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215 (their match used gcc 2.7.2 -O2; ours
stays -O3). Final state: `62 matched in C, 16 still asm, 0 not matching`, `OBJECT MATCH`. Nothing outside the file
changed.

### emitMaterialTexturedDL (447), emitMaterialTexturedDLAlt (449) - MATCHED
- Their `DL_ENSURE` macro hand-expands the chunk allocation. Under our -O3 it is just
  `gSPLine3D(p, 0, 0, 0); p = allocateDisplayListBuffer();`, which is auto-inlined (with reclaimDisplayListChunk and
  heapFreeListInsert). Both matched on the first or second try.
- gbi macros replace their raw words. The one exception is `gDPSetCombine(p, 0xFFFFFF, 0xFFFE7638)`.
- Local prototypes: findOrCreateMaterial (texture_loader.c), emitMaterialRenderModeDL / Alt (render_mode_profiler.c, still asm; typed
  `Gfx *(Gfx *, s32, s32)`). New externs: gAlphaCompareOn, D_main_bss_8011A898.

### buildOrientedFaceGeometry (754) - draft, score 13
- Local struct OrientedFace. Their stand-in symbol aliases are replaced by this file's existing declarations. The
  vertex-load flush is a `static inline` (that gives the target's a3 copy of `gfx`), and its buffer load must go
  through `D_main_bss_8011A44C_s.p`. The depth command stores w0 before z is computed, so it is written by hand.
- The only difference left: the target sets a0/a1 for vec2Cross2D before `sqrt.s` and leaves the jal delay slot as a
  nop. A volatile asm is a scheduling barrier, so those moves cannot cross it.
- With `__asm__` in place of `__asm__ volatile` in the helper (otherwise identical), check_func.py printed `MATCH`
  for the function and `OBJECT MATCH` for the file. That form is outside the port quality bar, so it was not kept.
  `-ffast-math` with `sqrtf` is not an option: other functions in the file stop matching.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass, wave 4

Final state: `65 matched in C, 13 still asm, 0 not matching`, `OBJECT MATCH` (was 62 / 16). Matched
timeSnapshotFiller, submitGfxFrame and emitScreenOverlayFill; new drafts for emitTexturedFaceDl (41) and
renderLitTexturedMeshFaces (31). Nothing outside the file needs to change.

### timeSnapshotFiller (216) - MATCHED (was draft, score 2)
- The count store goes through a new struct view `D_main_bss_8011A8F4_s` (reads stay on the volatile alias). The
  in_struct store now conflicts with the `gTimeSnapshotSums.b` store, so sched2 keeps the target order.

### submitGfxFrame (413) - MATCHED (new)
- `struct GspTaskYield` moved up above this function and now overlays the whole OSTask_t.
- The `if (pending) {osRecvMesg; yieldFromGfxFrame}` + osDpGetCounters + three `(f32)c[i] * 0.77034` conversions
  are a `static inline readDpCounters(u8)` used in both branches (the target repeats the block and its 18
  doubles). The 14 `INCLUDE_RODATA` lines D_main_800005A0..80000608 are deleted; the C now emits them.
- patchFrameBufferCommands and computeFrameDeltaTime are auto-inlined (call them).
- 89E / 89D are read through two separate `volatile u8 *` locals (address in a register, else-branch store kept out
  of the beqz delay slot). One local reused for both gave the 89E load a dependency on the 914 store.
- The slot byte at gVtxCacheStamp+2 (the asm uses 801142C0+2, not the 801142C2 symbol) is accessed through
  three asm aliases `D_main_bss_801142C0_a/_b/_c` (one per access) so CSE does not put the address in a register.
  The wrap test is `if ((u8)(s + 1) == 0x20)`.
- `(*(u32 *)&gFrameRenderStateFrameCounter)++` (non-struct) keeps the counter store before the 899 store; the struct view
  `.v++` put it later.

### emitScreenOverlayFill (702) - MATCHED (new)
- `DL_ENSURE_ROOM()` macro (gSPLine3D + allocateDisplayListBuffer, auto-inlined) before each command; gbi macros
  for pipe sync, render mode (G_RM_OPA_SURF/2), cycle type and fill colour (`>= 0x18` branch first).
- First rectangle uses gDPFillRectangle; the other three use `FILL_RECT_W`: non-struct u32 stores, with
  `gDisplayListHead = (Gfx *)_w + 1` between the w0 and w1 stores (score 107 -> 0).
- D_main_bss_8011A880/882/884 declarations changed from s16 to u16 (lhu); setScreenColorOverlay still matches.

### emitTexturedFaceDl (642) - NEW DRAFT, score 41
- It is a textured face emitter (misnamed). Inlines recordDeferredDrawRefA, allocateDisplayListBuffer (x3) and
  reserveColLoadSlots. FaceMeshCtx gained `unk2C` (0x2C); the TexFace/FaceVtx/FaceMeshCtx/MaterialParams block
  moved above it.
- What mattered: the reserveColLoadSlots count passed as the ternary expression (no variable) (118 -> 77);
  `u32 offs` instead of `u8 offs[4]` (frame size and stack slots, 77 -> 41); the uv/st pointers set after `w0 |= 2`.
- Left: the inline's arg0 stays in a0 (target copies to a3), D_8011A440 `+=` scheduled later, `n = 3` placement,
  one delay slot in the texcoord tail. A static inline copy with a separate result local did not help. Permuter
  900 s: only behaviour-changing candidates.

### renderLitTexturedMeshFaces (636) - NEW DRAFT, score 31
- Takes a fourth parameter (a3, passed to emitTexturedFaceGeometry) but processSceneNode calls it with three, so
  the draft is a K&R definition and the in-file prototype is now `s32 renderLitTexturedMeshFaces();`
  (processSceneNode still matches). Local struct LitTexMesh (vtx[2] 0x44, col[2] 0x4C, faces 0x54).
- What mattered: `if (*fp != -1) {...} else {...}` orientation, and the whole body inside `if (chunk != NULL)` with
  one return at the end (325 -> 31).
- Left: fp and vpos swap s0/s1; the flags2 srl/xor at the top use v0/v1 the other way. Declaration order,
  index access and an f2 temp did not help. Permuter 900 s: nothing usable.

### sortLitMeshFaces - UNCHANGED, score 3
- Reusing the counter as the light-clear loop's `k` moves it to a1 (target a0); reusing it as idx breaks the frame.
  Permuter 900 s on the k-reuse variant: nothing better.

### initRenderSubsystem - UNCHANGED, score 33
- Moving the 8C4 store next to the gspTask stores made it worse (64). No further time spent.

### Reusable findings
- One asm alias per access of a `sym+N` field stops CSE from holding the address in a register (direct `%lo(sym+N)`).
- A store's in_struct flag decides which neighbouring stores/loads sched may cross: struct view to force an order
  against another struct store; plain `u32 *` stores to keep later scalar loads after them.
- A `u8 x[4]` local that the target reads as a word was a `u32` (8-byte array alignment changed the frame).

### Alias cleanup (after wave 4)
New `__asm__` symbol aliases are not allowed, so the four added in wave 4 are gone:
- timeSnapshotFiller still MATCHES: the count store is now `((struct { f32 v; } *)&gTimeSnapshotCount)->v = n;`
  (same in_struct effect, no alias).
- submitGfxFrame is back to INCLUDE_ASM with its draft, score 6. The draft uses the plain `gVtxCacheClearIndex`
  and its instructions are identical to the target; only the six relocations differ, because the target .s names
  the byte `gVtxCacheStamp + 0x2`. Fix outside the file: add to reloc_addrs.txt, then re-split:
  ```
  rom:0xD27C reloc:MIPS_HI16 symbol:gVtxCacheClearIndex
  rom:0xD280 reloc:MIPS_LO16 symbol:gVtxCacheClearIndex
  rom:0xD2A0 reloc:MIPS_HI16 symbol:gVtxCacheClearIndex
  rom:0xD2A4 reloc:MIPS_LO16 symbol:gVtxCacheClearIndex
  rom:0xD2C4 reloc:MIPS_HI16 symbol:gVtxCacheClearIndex
  rom:0xD2C8 reloc:MIPS_LO16 symbol:gVtxCacheClearIndex
  ```
  Once that lands, enable the draft and delete the 14 INCLUDE_RODATA lines D_main_800005A0..80000608 (the C emits
  those doubles).
- Final: `64 matched in C, 14 still asm, 0 not matching`, `OBJECT MATCH`.

## Drain pass 2 (2026-11-29)

The six `gVtxCacheClearIndex` reloc lines are in `reloc_addrs.txt`. `submitGfxFrame` matches with the plain
`gVtxCacheClearIndex` (the `SLOT2C2_*` macros are gone) and the 14 `INCLUDE_RODATA` lines
`D_main_800005A0..80000608` are deleted (the C emits those doubles). File: 65 matched in C, 13 still asm,
`OBJECT MATCH`.

## Phase 1f: issue B6 (2026-11-29)

- `gVtxLoad` / `D_main_bss_8011A450` are now one `struct FaceVtxLoad { Gfx *buf; u8 count; }` at
  `gVtxLoad`. 58 `reloc_addrs.txt` lines name every asm reference to `8011A450` as `8011A44C+0x4`. The
  `__asm__` aliases `D_main_bss_8011A450_s` / `D_main_bss_8011A44C_s` and the `FACE_VTXBUF` `[-1]` macro are gone.
- `openVtxLoad` still matches.
- `emitFaceDLCommands` went back to `INCLUDE_ASM` with the struct version as a draft (score 17). The target loads
  the count once for the `0x20 - count < missing` test through a register holding `&count` (as a struct access
  does), then again through its own `lui`/`lbu` of the symbol for the vertex-load command. gcc only keeps a
  second plain-symbol load when the two reads have different symbols, which is what the alias did. Tried: a
  volatile read in the command (reloads through the register, two `lbu`, score 3 apart from names), a volatile read
  in the test (22), a `u8 *` to the count (19), `((u8 *)&buf)[4]` (19).

## Phase 1f: the B8 structs (2026-11-30)

- `FbArbiter`, `SpSchedFlags`, `PostSwapFlags` and `ViModeCopy` moved from `main/video_scheduler.c` to
  `include/main/bss_801128E0.h`; display_list_builder now uses them in place of the separate `u8` symbols `8011A89B..89F`,
  `8011A8C8/C9` and `80128EAA..EAF`. The `D_main_bss_8011A8C9_s`, `D_main_bss_8011A89D_v` and
  `D_main_bss_8011A89E_v` `__asm__` aliases are gone. 12 more `reloc_addrs.txt` lines name the
  `initRenderSubsystem` asm references as `8011A89B+n`.
- Every match kept. `timeSnapshotFiller` needed one change: as a struct field, gcc 2.7.2 keeps `&minRetraces` in s1
  across `getViModePeriod`, where the target reloads it by its own address. The first read goes through
  `((volatile FbArbiter *)&gFbArbiter)->minRetraces` (same type, volatile-qualified), which fixes it.
  Volatile casts of the field alone (`*(volatile u8 *)&...minRetraces`), `> 1`, and indexing `state[]` did not.
- The `initRenderSubsystem` draft went from 33 to 41: gcc now keeps `&dpDone` in a register for its store.

## Depth pass (2026-11-30)

Final state: `66 matched in C, 12 still asm, 0 not matching`, `OBJECT MATCH` (was 64 / 14). Matched
renderLitTexturedMeshFaces and renderFlatMeshFaceGroup (new). emitTexturedFaceDl 41 -> 8. buildOrientedFaceGeometry
back to 13 (it had silently become 93 after B6). sortLitMeshFaces matches, but only through a pre-existing
`__asm__` alias, so it stays a draft. initRenderSubsystem is unchanged. No permuter runs.

### renderLitTexturedMeshFaces (636) - MATCHED (was draft, score 31)
- The fp/vpos s0/s1 swap: the face pointer is `fp[i]` with `fp = (struct TexFace **)chunk->displayList` set before
  each inner loop. The old form `*fp` with `fp++` made the pointer a user pseudo with a lower priority than vpos.
  As an index into a fixed base, loop strength reduction makes the giv, and it gets s0 (31 -> 4 at that point).
- The top srl/xor order: `f2 = mesh->flags2; sel = f2 >> 31; chunk = mesh->faces; f2 ^= 0x80000000;
  mesh->flags2 = f2;`. Because the xor writes the same pseudo the srl reads, sched1 must put the srl first.
  With `mesh->flags2 ^= ...`, the srl is a "birthing" insn (set once, live out). sched1 gives such insns top
  priority and so puts them last. Making `sel` and another variable one pseudo also fixed it, but only through an
  integer/pointer mix, so that form was not used.
- Prototype in the file is still `s32 renderLitTexturedMeshFaces();` (K&R definition, four parameters).

### renderFlatMeshFaceGroup (772) - MATCHED (new), first try
- It is renderUnlitMeshFaces' material emission written straight into `gDisplayListHead` (10 words per
  material, `+= 5`). Around it are the node DL setup, `allocateDisplayListBuffer` / `appendRdpStateDl` /
  `emitMaterialTexturedDL`, and the inlined `recordDeferredDrawRefA` (per material) and `recordDeferredDrawRefB`
  (at the end). It ends with releaseFrameDLChunks's list-pointer restore.
- New local struct `FlatMesh` (flags 0x0C, mats 0x20, flags2 0x2C, frame 0x30, dlA/dlB 0x34/0x38, the DL list
  heads 0x3C..0x58). `struct UnlitMat` and the `DrawRefWord12` / `gOrderedDrawDl/404/408` declarations moved
  up above it.
- The in-file prototype is now `s32 renderFlatMeshFaceGroup();`. The definition takes `struct FlatMesh *` and
  SceneMeshNode is declared later. processSceneNode still matches.
- `(m->u18 | m->u1A | m->u1C | m->u1E) == 0` here, where renderUnlitMeshFaces reads two words.

### emitTexturedFaceDl (640) - draft, score 41 -> 8
- The inlined reserveColLoadSlots is a `static inline` copy, `reserveAlignedDLSpaceI`, kept inside the `#if 0`
  block. It does the count update before the `*arg3` store: `v = D_8011A440; D_8011A440 += arg2;
  *arg3 = 43C + v;`. This fixed the a3 copy of arg0, the 440 `+=` placement and the move to s0 (41 -> 17).
- emitFaceDLCommands' fourth argument is passed as the ternary itself, `(flags & 8) ? 4 : 3`, not through an
  `n` variable. This fixed the `li a3,3` delay-slot fill on the three branches into the PrimColor join (16 -> 8).
- What is left:
  1. `ctx->flags & 1` is loaded before the `D_8011A440` store; the target keeps it after. The struct-varying load
     only depends on that store if the store is in_struct. An experiment with `8011A438/43C/440` as one struct
     `{Gfx *cmd; Gfx *buf; u8 count;}` (like FaceVtxLoad at 448/44C/450) gave exactly the target order. That
     needs reloc renames like B6. Even then, the out-of-line reserveColLoadSlots loses its count reload (78 vs
     80 insns), so it would need rework. A `u32 *` view of ctx->flags conflicts with the `dst` stack store too
     (36). `*cnt` for the store keeps the address in s7/s8 (37).
  2. The join after the w0 if/else schedules the `a*5` sll before the w1 reload. Loading w1 into a local first
     gives the order but swaps v0/v1. `p->w1 = p->w1 | ...`, the operand order and a u32 `a` change nothing.

### buildOrientedFaceGeometry (754) - draft, score 13 (it had become 93)
- After B6 the draft's count accesses (`gVtxLoad.count`) kept `&count` in a register (`addiu a0,..,4`
  plus `lbu 0(a0)`), because memory_address forces constant struct-field addresses into a pseudo and CSE merges
  them. The target accesses it directly each time. Inside an inlined function, integrate substitutes the
  constant, so the vertex push is now a `static inline u8 appendOrientedFaceVert(struct FaceVtx *)`. This is
  back to 13.
- The same trick may help emitFaceDLCommands (count reloaded "by its own address"). That function was skipped in
  this wave.
- What is left is the volatile `sqrtfAsm` barrier. The owner has not approved a non-volatile sqrt.

### sortLitMeshFaces (284) - draft, matches only with an alias
- The counter fix: the 32-word zero loop uses `d` (the depth/material bucket) as its counter, so the counter
  shares d's pseudo and gets a0 (3 -> 0). In `.greg`, a0 was never excluded: v1 was simply free first.
- But the draft reads `gMaterialBucketsStamps` through the pre-existing `D_main_bss_8010E8AC_s` `__asm__` struct
  view, which new matches may not use. So it went back to `INCLUDE_ASM` with the score-0 draft below it.
  Do not let try_enable_drafts.py switch it on.
- Legal alternatives tried: plain `gMaterialBucketsStamps[d]` scores 52. A volatile cast scores 23 (the address is
  hoisted into t2). A `&node->next` pointer for the NULL store scores 22 (it also forces a reload of 8011A454).
- An experiment with `extern struct { struct FaceBucketNode **heads; u8 *stamps; }` in place of 8010E8A8/8010E8AC
  gave instructions identical to the target, with only the relocation names different. So 8010E8A8/8010E8AC
  (probably with the 8010E8B0[0x200] array) are one struct. Turning that into real C needs reloc renames
  (8010E8AC -> 8010E8A8+4), as for B6. sortSpriteFaces uses the same alias and would lose it too.

### initRenderSubsystem - UNCHANGED, score 41 (uses three pre-existing aliases)
- Without the aliases it scores 115. With `*(volatile u16 *)&D_main_bss_8011A8B4` as the clear-loop limit and a
  `u32 *` pointer for the `n * 2` store and the rs_malloc reload, it scores 64. In that version the pointer takes
  s1 (target s0) and is CSE'd into the later clear loop.
- The target keeps `&8011A8B8` in s0 across rs_malloc and reads it directly elsewhere. That looks like
  8011A8B4/8B8 being fields of a struct (like SpSchedFlags), which would also need reloc renames. The draft was
  left as it was.

### Reusable findings
- **Constant struct-field addresses.** memory_address forces every constant address into a pseudo, and CSE
  merges equal ones. So a global struct field used several times in a block ends up `la reg` + `0(reg)`. A scalar
  global, or an access inside an inlined function, stays a direct `lui/lw sym+N`. When the target shows direct
  accesses of a struct field, look for an inline helper in the original.
- **Birthing insns in sched1.** An insn that sets a pseudo that is set exactly once and live out of the block
  gets maximum priority and goes last in the block. Writing the value through a local that is set twice (load,
  then modify) removes that priority.
- A loop over `ptr[i]` with a fixed base, rather than `*p++`, gives a loop-created giv with different allocation
  priority. That fixed an s0/s1 pointer/counter swap.
- An unused pseudo slot can change register choice: making a short loop counter share a later variable's pseudo
  inherited that variable's register (sortLitMeshFaces).

Orchestrator cleanup before commit (2026-11-30): the two per-function views of the mesh node (`LitTexMesh`,
`FlatMesh`) and the short `SceneMeshNode` are now one `struct SceneMeshNode` (lights 0x10, lodDist 0x1C, mats 0x20,
the chunk lists 0x3C-0x58; the flat function's `b/c/d` are the lit function's `vtx/col/faces`).
`renderFlatMeshFaceGroup` has its prototype back. `*(u32 *)&m->u18 == 0 && *(u32 *)&m->u1C == 0` is now four
field compares (fold_truthop merges adjacent field compares into the target's word loads), and
`((u8 *)&m->u20)[1]` is `(u8)m->u20`; both still match. `renderLitTexturedMeshFaces` stays K&R: it reads a fourth
argument (a3) that processSceneNode never passes, as the original does.

`gMaterialBuckets`/`8010E8AC` are now one `struct FaceBuckets { heads; stamps; }` (26 reloc lines name `8010E8AC`
as `8010E8A8+0x4`). The `D_main_bss_8010E8AC_s` alias is gone, and `sortLitMeshFaces` matches. Every other
function in the file kept its match.

## Depth pass, giants (2026-11-30): emitFrameClearDl

### emitFrameClearDl (906) - MATCHED (new)
No lead in the build-check fork (it is `INCLUDE_ASM` there too). Written from the `.s` in one go; the first draft
compiled at 906 instructions, score 144.
- What it does: render mode `G_RM_OPA_SURF`/`G_RM_OPA_SURF2`, `G_CYC_FILL`, the depth image when
  `gDepthBuffer` is set, then for each rectangle of `gClearRectList` (a `struct ClearRectList`; NULL
  means one full-viewport rectangle built on the stack from `8011A90A..910`) clamped to the viewport: optionally a
  depth clear (colour image = depth buffer, fill `0xFFFCFFFC`, fill rect), then pipe sync, the colour-image command
  whose address `patchFrameBufferCommands` patches later (its pointer goes to `gColorImageCmds[8010DFD6++]`),
  a 32-bit or 16-bit fill colour from `8011A86C/D/E` depending on `gFramebufferBpp >= 0x18`, and the fill rect.
  The two `u8` params are (clearColor, clearDepth); setupCameraMatrices passes `8011A872`, `8011A871`.
- gbi macros throughout, with `DL_ENSURE_ROOM()` before every command in the loop (allocateDisplayListBuffer,
  reclaimDisplayListChunk and heapFreeListInsert are auto-inlined). The macro definition moved up above this
  function; emitScreenOverlayFill still uses it.
- What moved the score:
  - `rect[i].x0` with `rect = list->rects` loaded once, instead of `rect++` (a second `rect+6` giv cost a register
    and spilled the 16-bit colour; frame 112 -> 104) (144 -> 80).
  - The depth-buffer, `8011A848` and clear-colour reads go through in_struct views (`frameStateU8/S16/S32`, static
    inlines so each access keeps a direct `lui/lw`; written in the body, the struct-field address is CSE'd into a
    register). In gcc 2.7 an in_struct read may alias the in_struct Gfx word stores, so the `8011A84C` reads come
    after the stores before them (the target reloads it after every w0 store) and the `8011A848` read stays after
    the `8010E010` store (80 -> 62).
  - `if (gClearRectList != NULL) list = gClearRectList; else {...}` gives the separate load pseudo and the
    `move s7,v0` in the delay slot (62 -> 46).
  - The last 46 were the entry block. sched1 boosted the three colour loads (birthing insns: set once, live out)
    to the end of the block, which pulled the `gDisplayListHead` stores above the depth-buffer test. A hack
    that set r/g/b a second time matched the block, confirming the boost. Reading the colours in_struct as well
    gives them an anti-dependence on the Gfx stores, so they cannot move below them: exact match (46 -> 0).
- Tried, no better: `do { } while (0)` around the colour loads (32: the loop notes are a barrier in sched2 too),
  identical if/else arms loading the colours (30), volatile reads (40-65: volatile addresses are materialised
  with `addiu`).
- Together, this is strong evidence that `8011A838..8011A86E` (width, height, depth bits, depth buffer, clear
  colour) were one struct in the original; a B6/B8-style struct with reloc renames would make the views
  unnecessary. Not needed for the match.

File: `68 matched in C, 10 still asm, 0 not matching`, `OBJECT MATCH`. Nothing outside the file needs changing.

## Depth pass, giants (2026-12-02): beginFrameDLChunk and the drafts

### beginFrameDLChunk (877) - MATCHED (new), first compile
- Read from the build-check fork's C (its `CFR_ENSURE` macro is this file's `DL_ENSURE_ROOM()`; its open-coded
  first allocation is just `gDisplayListHead = allocateDisplayListBuffer();`, auto-inlined).
- What it does: opens the frame's first DL chunk and links it from the previous frame's `0x07` command at
  `gFrameDLChunkLink` (w1 = the chunk header, `DC58 - 1`), or on the first frame records it in
  `gFrameDLStart` and calls `gFrameInitDisplayList`. Then for each of the `gRenderPassCount` render passes it
  emits the pass's draw-ref DLs (`gOrderedDrawDl/404`, with a `gSPMatrix` when the matrix word is set), two
  extra DL ranges from `gTextDLs`, and the 64 + 32 bucket lists of `gRenderPassBuckets[k]`. Every DL
  pointer is stored biased by 8, hence the `- 8`. It ends by reserving the next frame's `0x07` slot in `DC50`.
- New declarations: `struct DlRangeWord` (stride 0xC) with one view per field symbol
  `gPassOrderedDrawStart/472/474/476/478/47A` (start, end, late range lo/hi, early range lo/hi),
  `gTextDLs[]`, `gFrameInitDisplayList[]`, and an early `extern u64 *gFrameDLStart`.
  `struct DrawRefWord12` and the `80116400/404` views moved up above this function.

### emitTexturedFaceDl (640) - MATCHED (was draft, score 8)
- The w1 `|= (a * 5) << 24` update is written in each arm of the `flags & 8` if/else; jump2 cross-jumps the
  copies into the target's join, whose `lw` now precedes the `sll` (8 -> 4).
- The count update in the inline `reserveAlignedDLSpaceI` is an in_struct store through a cast,
  `((struct { u8 v; } *)&gColLoadCount)->v += arg2;` (no `__asm__` alias). The caller's `ctx->flags` load
  then stays after it (4 -> 0). Writing it as `= v + arg2` through the same view broke the a3 copy (24).

### emitFaceDLCommands (229) - MATCHED (was draft, score 17)
- The G_VTX command write (w0 from the count, w1 = buffer) moved into `static inline closeFaceVtxLoad(void)`.
  Inside an inline the count field is read at its own constant address (`lui/lbu gVtxLoad+4`), as the
  target does, while the compare above keeps reading through the `&count` register: exact match. This is the
  "constant struct-field addresses" finding from the 2026-11-30 pass, applied as suggested there.

### buildOrientedFaceGeometry (754) - UNCHANGED, score 13
- Still only the volatile `sqrtfAsm`. The target's jal delay slot is a nop with `sqrt.s` just before it, which a
  builtin sqrt insn would have filled: the original was very likely a non-volatile asm. Not tried further; this
  needs an owner decision on a non-volatile sqrt helper.

### initRenderSubsystem (385) - draft, score 41 -> 33, now with no `__asm__` aliases
- The three aliases (`D_main_bss_8011A8B8_v`, `_s`, `D_main_bss_8011A8B4_s`) are gone. The 8B8 store and the
  rs_malloc argument go through `((struct { u32 v; } *)&D_main_bss_8011A8B8)->v` and the 8B4 limit through a
  u16 view. Those casts alone score 64, because CSE then reuses the `&8B8` register in the stamp-clear loop.
- The stamp-clear loop in a `static inline clearFaceBucketStampsI()` reading plain `D_main_bss_8011A8B8`
  (inside an inline the address stays a constant): 64 -> 33. Calling `resetFaceBuckets()` instead
  scores 54 (its `cnt` pointer still CSEs with s0, and its `8011A454 = 1` store lands too late).
- What is left is the old store-order problem: 871 and 142C4 are stored late, and `&dpDone` is held in a
  register (`addiu v0,%lo(8011A89B)` + `sb 0(v0)`). The SpSchedFlags stores written in static inlines, or as
  `dpNotify = 0; dpDone = dpNotify;`, change nothing. A scripted sweep moving each of the 25 statements from
  `8011A899 = 0` to `yieldState = 0` into every other position (600 compiles) found nothing below 33.

File: `71 matched in C, 7 still asm, 0 not matching`, `OBJECT MATCH`. Nothing outside the file needs changing.

### Reusable findings
- **An in_struct store through a cast** `((struct { u8 v; } *)&G)->v += x;` has the same effect as the old
  struct-typed `__asm__` alias for ordering a struct-field load after a scalar global store (gcc 2.7
  MEM_IN_STRUCT). Inside an inline helper the address stays constant, so it is still a direct `lui/sb`.
- **A read-modify-write the target splits at a join** (`w1 |= ...` after an if/else, where the target loads
  w1 before computing the operand): write the update in both arms and let jump2 cross-jump them.
- **Struct-field reads at their own address vs through a register** within one function: the body access
  goes through a register (memory_address + CSE); move the accesses the target makes directly into a
  `static inline` helper. This fixed emitFaceDLCommands and half of initRenderSubsystem.

## Depth pass (2026-12-03, giant: submitSceneNodeRender)

### submitSceneNodeRender (1056) - NEW DRAFT, score 5
- Full C draft below the `INCLUDE_ASM`: 1054/1054 instructions, correct 0x60 frame and register map
  (s4 mesh, fp flags, s7 arg4 then 0xB5000000, s5 last, s6 0x200, s1 node, s3 prev, s2 i, s0 mat/j/clamp).
- Changes outside the function that stay in place (the file is `OBJECT MATCH` with them): the in-file prototype now
  takes `struct meshdef1 *` and a `u8` last parameter; its callers pass `(struct meshdef1 *)` casts. The
  DrawRefWord20/DrawRefByte20 views of 80117C0C/C10/C14/C18 and the 80116408 extern moved above the function.
- What moved the score (75 -> 5):
  - Four scalar `u8` locals for opaque/depth/r0/r1 (an array makes the reads in_struct and costs a point).
  - `closeFaceColLoad()` static inline with an in_struct read of 8011A43C (end blocks).
  - In_struct store of 801143A0 (`n + 1`) placed before the bucket link stores.
  - `&r1, &r0` to emitMaterialTexturedDL; `(i & ~1) ? 0 : 8` for its flag.
  - Sharing one `s32 j` for the depth clamp and the loop-2 counter, and `u32 i` as loop-2's material;
    loop-1's material stays a separate `u16`.
  - `do { } while (0)` around the clamp if/else raises j above prev in global-alloc priority, so `world`
    is spilled to sp24 as in the target (45 -> 18).
  - Taking the parameter as `struct meshdef1 *arg2` and copying it to a `SceneMeshNode *mesh` fixed the
    entry frame-store order (6 -> 5).
- Left: (a) at entry the target spills ctx (`sw a3,0x2C(sp)`) before the frame store and has `move t0,a1`
  in the beqz delay slot; ours is reversed. combine merges arg2's param copy into the `mesh` copy and leaves
  a NOTE_INSN_DELETED that ends sched1's leading run of hard-register param copies, so the ctx copy is
  scheduled as a birthing insn. (b) at 0x898 the 256.0f constant load lands between `lw t1,0x24(sp)` and
  `lwc1 f0,0x2C(t1)` (sched2). Swapping the multiply operands, a volatile frame read, `do{}while(0)` around the
  frame store and an inline for the if-block all scored worse.
- One permuter run (~570 iterations): only a hoisted 0xB5000000 constant, nowhere near the two diffs. Its
  base score (53005) is far from check_func's 5, so the permuter's compile does not reproduce this function
  well (12 compile errors per batch).
- setupCameraMatrices (947) not started beyond an m2c draft (in the WSL scratch dir).

## Depth pass (2026-12-03, giant: setupCameraMatrices)

### setupCameraMatrices (915) - MATCHED (new)
No fork lead (it is `INCLUDE_ASM` in the build-check fork too). Written from the `.s` in one go; the first compile
was 919 instructions, score 335.
- What it does: builds the projection (`guPerspective` into the `gMtxBufferHead` matrix slot, then
  `guScale(1, 1, -1)` and `guMtxCatL`), records near/far (`8011A8CC`/`8011A4C8`), the screen rectangle
  `8011A90A..910` and the projected depth terms `8011A7D4`/`801163C0` (the Mtx's (2,2) and (3,2) entries as 16.16),
  opens a fresh DL chunk (inlined `allocateDisplayListBuffer`) and registers it in `80116400/404/408`, then
  emits pipe/load/tile sync, `gSPMatrix` projection, `gSPPerspNormalize`, a viewport written inline into the DL
  after a `0x03800000` header, two `gMoveWd` fog words (0x08 and 0x0A) from `8011A878`/`8011A87C`, the fog colour
  (`8011A873..875`), a full-screen scissor, either `emitFrameClearDl(872, 871)` or depth/colour image commands,
  the optional `emitScreenOverlayFill`, a pipe sync, the clamped viewport scissor and `gSPEndDisplayList`. Then it
  walks the scene graph, draws the two subtitle lists (0x0C into the 478/47A range, 0x08 into 474/476) and
  advances `80117C00` and the `8011A894` frame counter.
- New local declarations: `struct CameraSetup` (the 0x5C camera block; game_settings_save calls it `IdleCameraArgs`),
  `struct SubtitleNode`, `struct MtxHalves`, prototypes for `guPerspective`/`guScale`/`guMtxCatL` and
  `drawGlyphGrid(node, cam)`, and `frameStateU32/U16/F32` next to the existing `frameStateU8/S16/S32`.
- What moved the score:
  - Statement order in the header block (335 -> 184). In gcc 2.7 CSE, every memory store invalidates every load
    whose address varies, so each `cam->field` read after a store is a fresh load; the target's four separate
    width/height/centre load pairs say 90A, 90C, 90E, 910 are four consecutive statements, before the `8011A470`
    store and the viewport stores (both in_struct, so they really block the loads). The Mtx-half reads go before
    them too.
  - `gOrderedDrawNode[gOrderedDrawCount++]` as in the matched siblings (184 -> 176).
  - In_struct reads (static-inline struct views) of 878, the fog colour, 864, 838 and the depth/colour-image
    globals, the 870 byte and word, and 90E/910/838/83C in the second scissor: each lands after the Gfx stores
    before it, as in the target (176 -> 34 -> 27).
  - The first scissor's `8011A83C` as a plain read (27 -> 14): gcc 2.7 `preexpand_calls` evaluates inline calls in
    an expression first, which loaded 83C before the 838 conversion branch.
  - `gMtxBufferHead += 8;` straight after the `gSPMatrix` that uses it (14 -> 0, found by a scripted sweep of
    its position).
  - Smaller structure: each subtitle list loaded once into `n` with an `if` and a `do`/`while` (the target tests it
    once); the 894 counter through a struct cast so its address is CSE'd into a register (`addiu a0`); the
    16 missing frame bytes are an unused `s32 pad[4]` in the scene-graph block (a function-level array lands
    before the address-taken `perspNorm` and moves it).

File: `72 matched in C, 6 still asm, 0 not matching`, `OBJECT MATCH`. Nothing outside the file needs changing.

### Reusable findings
- **gcc 2.7 CSE forgets every varying-address load at any memory store** (`invalidate_memory` with
  `cse_rtx_addr_varies_p`), even a store to an unrelated scalar global. Repeated loads of one `p->field` in the
  target therefore count the statements (stores) between its uses, which pins down statement order; sched1 can
  still hoist the loads above scalar stores, so they do not show where the stores are.
- **gcc 2.7 pre-expands inline calls in an expression** before the rest of it, so an in_struct view through a
  `static inline` reads earlier than a plain global in the same expression. Use the view only where the target's
  load has to stay after a store, and a plain read where it is late only because of expression order.

## Depth pass (2026-12-03, giant: drawGlyphGrid)

### drawGlyphGrid (1188) - MATCHED (new)
No fork lead (it is `INCLUDE_ASM` in the build-check fork too). Written from the `.s` in one go; the first compile
was 1192 instructions, score 287. No permuter result used (its base score was 32140 against check_func's 6).
- What it does: bumps the face-bucket stamp `8011A454` and clears the stamp rings (as in sortLitMeshFaces), then
  buckets every non-blank glyph of the node's `rows x cols` grid by texture (`D_80128F08_index + 1`, 0 for an
  untextured material) into the face-sort pool `801143B0` and `8010E8A8` buckets, tracking the min/max bucket. It
  opens a DL chunk (inlined `allocateDisplayListBuffer`), builds the render-mode word (0x210000/0x230000, 0x40000,
  0x8000, the 0x1C00000/0xE000000 fields, and a prim depth into `8011D088` when flags & 0xC), calls
  `appendRdpStateDl`, sets the prim colour (node rgba or white), and computes the base x/y (camera centre + node
  x/y, x4) and the `1024/scale` texture steps. Then for each live bucket from min to max: pipe sync,
  `emitMaterialTexturedDL(Alt)`, and one `drawTextGlyphRect` per glyph (grid cell size from the texture LUT, or
  per-glyph offsets from `node->pos` when flags & 0x10). flags & 1 picks the Alt path and queues the chunk in the
  32-bucket depth list (`gRenderPassTextBuckets[80117C00]`, nodes `8011A5D0/5D4` counted by `8011A4A8`) instead of
  the extra-DL range `8011A4D0[8011A460++]`. Ends with `gSPEndDisplayList`.
- New declarations (above the function, with `struct CameraSetup` moved up from setupCameraMatrices):
  `struct SubtitleNode` (cols 0x08, rows 0x0A, glyphs 0x0C, pos 0x10, flags 0x14, x/y/depth/scaleX/scaleY
  0x18-0x28, rgba 0x2C), `struct GlyphPos`, `struct GlyphBucketNode {next; u16 col, row}`, the
  `TextDlRef`/`TextDlRefDl`/`TextDepthBuckets` views of `8011A5D0`, `8011A5D4`, `8011D598` (= `8011D498 + 0x100`,
  the `unk100` half), and `static inline glyphPixels`.
- What moved the score:
  - `s16 x, y` for the rectangle origin (287 -> 192). With `s32`, loop.c hoisted `zero_extend(baseX/baseY)` out of
    the glyph loops into new pseudos; the target reloads the `u16` spills (`lhu t2,0x46(sp)`) at each use.
  - Declaring `dsdx, dtdy` before `hi` (192 -> 169): spill slots follow pseudo creation order.
  - The texture size conversion `size * scale * 4.0f` through a `static inline` returning `u32` (169 -> 44): the
    result lands in a temporary and is copied into w/h (`mfc1 v1` + `move s8,v1`), which also gave the target's
    saved-register map (mode s7, w fp, h s6).
  - `mode = 0x210000; if (!(flags & 4)) mode = 0x230000;` (jump.c turns it into the negu/and/or with 0x210000
    in s7); `n++, col++` in the inner loop increment (cols loaded before `col++`); the depth clamp as
    `n = (n > 0x1F) ? 0x1F : n;` (the `<` form becomes `beqzl`); a fresh `node->flags` read for the `& 1` / `& 0xC`
    tests instead of the earlier `flags` variable (44 -> 6).
  - The bucket index as a ternary, `d = (D[g].material_type & 1) ? D[g].D_80128F08_index + 1 : 0;`, rather than
    `d = 0; if (...) d = ...;` (6 -> 0). Every `d = 0; if` form left the glyph in v1 and the table base in v0, and
    a pointer local `m = base; m += g` fixed the registers but put the base first in the `addu`.
- Original-game quirk (not a bug the asm shows by itself): `pos` and w/h are only set on one side of the
  `flags & 0x10` test before the loops and are re-tested per glyph; kept as is.

File: `73 matched in C, 5 still asm, 0 not matching`, `OBJECT MATCH`. Nothing outside the file needs changing.

### Reusable findings
- **A `s16` destination for an `int` sum of a `u16` spill** keeps loop.c from hoisting the zero-extension: with an
  `s32` local the extend of a loop-invariant `u16` is a movable insn (savings 2 per use), and the target's
  per-use `lhu` from the spill slot says it was not moved.
- **An unsigned float conversion copied into a saved register** (`mfc1 v1` / `or v1,v1,v0` then `move sN,v1` in
  both arms) is a `static inline` returning the converted value: the inline's return value is its own pseudo.
- **`d = c ? a : 0;` versus `d = 0; if (c) d = a;`** changes local-alloc's v0/v1 choice in the block before it;
  try both when only two temporaries are swapped next to such a pair.

## Depth pass (2026-12-03, giant: renderLitMeshFaceGroup)

`renderLitMeshFaceGroup` (1924 instructions, no earlier draft) is now a `NON_MATCHING` draft at **score 4**, below
its `INCLUDE_ASM` line. The function draws a node's sprite faces: an opaque pass over the `8011A8B8` buckets and a
depth-sorted pass over `8010F8B0`/`8010E8B0`. Each pass emits camera-facing quads as a 3-command `0xBD` packet and
hands oriented faces (`flags & 3`) to `buildOrientedFaceGeometry`. The only difference left is the depth clamp temp
(target `a0`, draft `s5`), and that comes from a trick that is only there to steer global alloc (see below).

- Local declarations (inside the `#if 0`): `struct SpriteFace` (vtx 0x08, flags 0x10, matIdx 0x12, width 0x20,
  height 0x24, rgba 0x2C), `struct SpriteFaceNode {next; face}`, `struct FogRgb` over `8011A873`,
  `pushSpriteFaceVert` (push a vertex, slot through `u16 *`) and `pushSpriteFaceVert2` (no slot), and the
  `SPRITE_PACKET` / `SPRITE_MODE` / `FOG_VIA_8B8` macros. No relocation or symbol fixes are needed.

### Score history

| Score | Change |
|---|---|
| 279 | first compile |
| 221 | push inline with a `u16 *slot` out-param (the slot lives at `0x2A(sp)`) |
| 217 | the opaque loop count through a struct view `((struct {u32 v;} *)&8011A8B8)->v`, which puts &8B8 in a register; CSE then derives the fog base as `addiu s4,a0,-0x45` (use_related_value) |
| 166, 147 | separate packet pointer; `u32 i` reused as the depth material index (keeps the `andi 0xffff` at the call) |
| 77 | `last = i` after the material call; the packet pointers split per section (`g`/`gd`) |
| 60 / 50 | **mode temp:** `lo` given a reference after every `mode` use. See "make_regs_eqv" below. Used as the height conversion temp in `SPRITE_PACKET` |
| 44 / 35 | depth push without the slot pointer, then `tex = A444[last]; slot = count; count = slot + 1;`. This let the tex chain move above the slot store and freed `v1` for `lo` |
| 26, 16 | knob sweep: a separate depth fog pointer (`fogd`), the opaque `lut` and depth `tex` merged into one variable, `last` shared by both depth loops |
| 46 → 4 | the tex read placed after `count = slot + 1` (exact target scheduling, score 46 with only s5/s6 swaps). Then extra refs on `lut` to lift its global-alloc priority above `last` |

### What is left

- **Register order in the depth pass.** Global alloc must order `j`(s4) > `lut/tex`(s5) > `last`(s6) >
  `node` > opaque fog(s4) > `fogd`(s7). With the natural code, `lut` (21 weighted refs over 380 insns, 0.221) loses
  to `last` (17 over 303, 0.224) by 1.5%, so every s5/s6 in the function swaps (score 46).
  - The draft reuses `lut` as the clamp result to add refs. The clamp then sits in `s5` (score 4).
  - `lut = i >> 1; lut -= 1;` gives the same order, but it puts `srl s5` before the material call (score 7).
  - Neutral (copies are deleted before flow counts refs): `lut = i; lut = ...`, `lut = last; ...[lut]`,
    `c = lut` copies, and moving `last = -1` before the call (sched1 moves it back, and sched recomputes live
    lengths).
  - Worse: a split `lastA`/`lastB`, the depth fog as a direct `FOG_RGB` view (not hoisted, frame shrinks), and the
    opaque fog as a direct view.
- **The `lo` reuse in the height conversion** is not plausible original code either. It is needed so that `lo`
  stays the CSE canonical copy at both mode sites (see below). An `lo` reference only in the tail or in the else
  colour also works, but the register lands in a0/a1.

### Reusable findings (gcc 2.7.2 -O3)

- **`move sN,vX` in a delay slot then `ori sN,vX,2`** (target) versus an in-place `ori sN,sN,2` (yours). jump.c turns
  `if (c) m = lo | 2; else m = lo;` into `m = lo; if (c) m = lo | 2;`. CSE's make_regs_eqv then makes the **new**
  register (`m`) canonical when it lives past the block and its last use is later than `lo`'s, and rewrites
  `lo | 2` as `m | 2`. To keep `lo`, give `lo` a reference after `m`'s last use (any later statement, even another
  role).
- **Weighted refs decide global-alloc order.** The priority is `floor_log2(refs) * refs / live_length`, with refs
  weighted by loop depth and lengths taken after sched1. The `x.c.lreg` dump prints both ("Register N used R times
  across L insns"), so compute the target order by hand before guessing. Merging two variables that never overlap,
  such as the opaque `lut` and the depth `tex`, adds their refs.
- **A struct copy (movstr) followed by a counter update.** `tex = table[last]; slot = count; count = slot + 1;` put
  the tex chain at the target's place. With `slot = count++` first, or the slot store inside the inline, the chain
  is scheduled after the slot store or before the count load.

## Depth pass (2026-12-03, initRenderSubsystem; stopped early by the coordinator)

### initRenderSubsystem (385) - draft, score 33 -> 25
- Ported the build-check fork's statement order: `t9 = dlBufs[1]` early and stored to 8C4 after the gspTask stores;
  `k71` computed in three steps; `dpNotify = 0; r89 = dpNotify;` then 142C4, 454..875, 871, 858, `dpDone = r89`,
  `gfxSent = 0`, 86C..85C, gspTask, 8C4, `rspBusy = gfxSent`, `yieldState = 0`; `pc = &D_main_bss_8011A8B8` for
  the store and the rs_malloc argument; one `u32 u` shared by both clear loops (`u = 0; if (8B8) do ... while`).
- The fork's array aliases become `static inline` in_struct store helpers (`setU8S`/`setS32S`/`setF32S`, cast
  views inside an inline so each store keeps its own `lui`/`%lo`). Store order among constant addresses is then set
  by sched priority and source order, as in the target.
- What is left: **a volatile store at offset 0 of a symbol cannot be a direct `sb %lo(sym)`** in gcc 2.7.2. Any
  volatile MEM whose address is a bare symbol (struct field 0, `*(volatile u8 *)&g`, volatile struct view, inside
  an inline) gets `lui/addiu reg` + `sb 0(reg)`; only a variable declared `volatile` gets the direct form; nonzero
  offsets (`&S + 3`) are direct. The target's `dpDone` (8011A89B+0) store is volatile and direct.
- Verified in a scratch copy (no aliases): with `SpSchedFlags` as a field of a struct at **8011A898**
  (`{u8 a898, a899, a89A; SpSchedFlags f;}`, so dpDone is `sym+3`) and 871 stored through `setU8S` (non-volatile
  in_struct), the function is instruction-identical to the target; only relocation names differ. The same copy with
  the old stamp loop as a `static inline` (local `u32 j`) also gave the right frame without the `pad[2]` local, and
  calling the (auto-inlined) `resetFaceBuckets()` instead of the two loops matched everything except its
  `*cnt` loads, which CSE then takes from s0 (`pc`). The pre-existing in_struct `D_main_bss_8011A899_s` view also
  hints that 898..8A0 are one struct.
- For the orchestrator, if wanted: rebase `SpSchedFlags` (or a wrapper struct) at 0x8011A898 with 898/899/89A as
  leading u8 fields, rename every `8011A89B+n` reloc to `8011A898+(n+3)` (and 898/899/89A to `8011A898+0..2`),
  update video_scheduler/main_heap/render_mode_profiler/display_list_builder users, then enable this draft with `setU8S((u8 *)...)`-free `D.f.dpDone = r89;`
  and 871 through `setU8S`. Without that, 25 is the floor found (volatile 871 file-wide made setupCameraMatrices
  differ unless its read is cast to non-volatile; that variant scored 26).
- buildOrientedFaceGeometry, renderLitMeshFaceGroup, submitSceneNodeRender: not reached.

## Orchestrator follow-up (2026-12-03): SpSchedFlags rebased, initRenderSubsystem matched
- `include/main/bss_801128E0.h` now declares `SpSchedState` at **0x8011A89A** (`{ u8 unk0; SpSchedFlags sched; }`) in
  place of `SpSchedFlags D_main_bss_8011A89B`. Users in main_heap, display_list_builder and video_scheduler were renamed
  (`D_main_bss_8011A89A.unk0`, `D_main_bss_8011A89A.sched.<field>`). The `8011A89B+n` relocs became `8011A89A+(n+1)`,
  plus a pair for the bare `8011A89B` store at rom 0x18B14/0x18B18.
- The proposal's struct at 0x8011A898 also works for this function, but it makes `8011A899` (the buffer index) a
  field at a nonzero offset, and then `submitGfxFrame`'s `bufIndex ^= 1` keeps the address in a register (`lui/addiu`
  plus `lbu/sb 0(reg)`) where the target loads and stores through `%lo` twice; releaseFrameDLChunks also lost its reload. A
  struct starting at 0x8011A89A puts dpDone at +1, which is all initRenderSubsystem needs, and leaves
  898/899 as plain bytes.
- The draft then matched with `setU8S(&D_main_bss_8011A871, k71)` in place of the volatile `setU8V`.

## Depth pass, wave 16 (2026-12-03): renderLitMeshFaceGroup, submitSceneNodeRender

### renderLitMeshFaceGroup (1924) - MATCHED (was draft, score 4)
- The clamp no longer reuses `lut`: it has its own `s32 bucket` (lands in `a0` as in the target).
- `lut` gets the extra global-alloc weight it needs (21 vs `last`'s 17 refs, 1.5% short) from a single
  `do { } while (0);` around the opaque pass's LUT-word computation (`lut = (i >> 1) - 1; lut = (f8(lut) << 21) | ...`),
  commented. One level, as a block, not stacked. Without it: score 46 (every s5/s6 swapped).
- The old `(lo = (u32)(f->height * 256.0f))` reuse is gone. The mode temp (renamed `t`) gets its required reference
  after `mode`'s last use from `t = (u32)(f->width * 256.0f); w1 = (t << 16) | (height & 0xFFFF);`, a temp shared by
  two roles. Writing the height into `t` instead scores 33; no second use at all scores 42. A `static inline`
  returning the mode scores 84.
- Unused `tex` local removed.

### submitSceneNodeRender (1056) - draft, score 5 -> 2
- **Entry fixed.** The leading run of parameter copies that sched1 leaves in place needs all four (a0..a3) copies,
  so the parameter is typed `struct SceneMeshNode *mesh` again (the in-file prototype and the two
  calls in `processMeshdef1ForLod` cast `arg0` to it; the processSceneNode callers drop their casts). That
  alone put the frame store after the flags load (score 6: sched1 hoisted the `lw 0xC` into the load-latency gap
  before the store). The target's order comes from **one scratch variable for both values**:
  `t = D_main_bss_8011A894; mesh->frame = t; t = mesh->flags; if (t & 8)`. The second set of `t` is anti-dependent
  on the store, so sched1 keeps store-then-load and local-alloc gives both `v0`.
  - Rejected on the way: store through the `meshdef1 *` parameter and the flags test through a `mesh` copy (the two
    bases alias in sched1, right order, score 3) - the store base is then the local-allocated parameter in `a2`.
- **Left (0x898):** sched2 puts the 256.0f constant between the `world` reload (`lw t1,0x24(sp)`) and
  `lwc1 f0,0x2C(t1)`. In the sched2 DAG the world load has priority 3 (reload latency) and the constant 1, so it is
  always the delay filler; the target must have had something ordering the constant after the world load.
  Tried: operand order, f32 temps, a pointer copy, non-loop inlines (all 2); `do { } while (0)` around the bucket
  computation in the caller (40); a `static inline` whose body is `do { return z * 256.0f / 512.0f; } while (0);`
  gives exactly the target order (the loop note makes the constant load a sched barrier) but local-alloc then gives
  the constant `f0` (its refs are doubled by the loop weight; score 7, only f0/f2 swapped). Not kept: an inline
  with a do/while body is not plausible original code.
- The pre-existing `do { } while (0)` around the clamp stays (it orders `j` over `prev`).
- No permuter run (the permuter cannot compile this giant reliably, see above).

### Reusable findings
- **sched1's protected leading run of parameter copies** ends at the first NOTE: a parameter copy that combine merged
  into a cast local (`T *p = (T *)param;`) leaves a NOTE and every later parameter copy gets scheduled. Typing the
  parameter directly keeps the run whole.
- **A store followed by an independent load that the target keeps in source order** (sched1 would hoist the load
  into a latency gap): one scratch variable set by the load before the store and reset by the second load
  (`t = G; p->a = t; t = p->b;`) makes the second load anti-dependent on the store, and local-alloc reuses one
  register (`v0`) for both, as the target does.
- **A loop note in an inline body is a sched2 barrier too**, not only a sched1 one; but the loop weight doubles the
  refs of what is inside it, which can flip local-alloc FP choices.

File: `75 matched in C, 3 still asm, 0 not matching`, `OBJECT MATCH`.

## Depth pass 17 (2026-12-03): submitSceneNodeRender

### submitSceneNodeRender (1056) - MATCHED (was draft, score 2)
- The last diff (sched2 at 0x898: the 256.0f load placed between the `world` reload `lw t1,0x24(sp)` and
  `lwc1 f0,0x2C(t1)`) is fixed by loading `world[3][2]` into a local `z` and putting an **empty** `do { } while (0);`
  between that load and `j = (s32)(z * 256.0f / 512.0f);`. Commented in the source as a compiled-out debug macro.
- Why: in the `.sched2` DAG the reload has latency, so `lwc1` has priority 3 and the constant 1; the constant is
  always the reload's delay filler. The loop notes of the empty loop attach to the next insn (the constant load)
  and make it a full barrier in sched1 and sched2, so it stays after the world load. Nothing inside the loop, so no
  ref is weighted and local-alloc keeps `z` in f0 (tied to the product) and the constant in f2.
- What did not work, for the record:
  - `z` outside, conversion inside the clamp's existing `do { } while (0)`: right order, but the constant's refs
    are doubled by the loop weight, local-alloc gives it f0 (score 7, f0/f2 swapped; same as wave 16's inline).
  - `do { z = world[3][2]; } while (0);` (barrier = LOOP_END): doubles `world`'s ref, global-alloc then gives
    `world` s7 instead of spilling it (score 34). A `f32 *w = world[3];` copy outside does not help (combine folds it).
  - A dead clamp `if (z < 0.0f) c = 0;` (label barrier; in this 2.7.2 build jump2 runs after sched2, checked with
    `-dJR`): right order, but `z` becomes a global pseudo, the compare's 0.0 constant takes f0 in local-alloc and the
    product ties to the constant (z in f2; score 2). An integer dead test (`if (gDepthDrawEntryCount < 0) c = 0;`) is
    removed before flow, so no barrier (score 2).
- The pre-existing `do { } while (0)` around the clamp is still needed (score 60 without it); it now has a comment.

### Reusable finding
- **An empty `do { } while (0);` is a scheduling barrier that weights nothing.** Its loop notes go on the next insn
  and make it a full sched1/sched2 barrier, but no ref sits inside the loop, so neither flow's loop-depth weights nor
  local/global allocation change. Use it when a constant load (or any independent insn) must stay after a preceding
  load that sched2 would otherwise fill its latency slot with; load the earlier value into a local first so its insn
  is above the barrier. This is a different case from a non-empty do/while, which weights its contents.
- In this SN gcc 2.7.2 build, jump2 runs **after** sched2 (the `.jump2` dump has the post-sched2 order), so a dead
  branch is a sched2 barrier here too, not only in 2.8.1. But it makes the values around it span blocks (global
  pseudos), which changes the FP register ties.

File: `76 matched in C, 2 still asm, 0 not matching`, `OBJECT MATCH`.

## Owner decisions (2026-12-04)

**buildOrientedFaceGeometry: MATCH (754)** with the approved non-volatile `sqrtfAsmMovable` in place of the
volatile `sqrtfAsm` (was score 13). The later prototype used by renderLitMeshFaceGroup now names
`struct OrientedFace *` instead of `void *`, because the definition is now compiled.

## Phase 4 trick cleanup, 2026-12-06

All seven `__asm__` symbol aliases are gone; the only `__asm__` left is the approved `sqrtfAsmMovable`.

- `gFaceRefCount` (deferred-draw count) is now one plain `u8`. recordDeferredDrawRefC/D use it directly (the
  target's `lui`/`%lo` at each access); A and B bump it through a local `u8 *count = &gFaceRefCount;`, which
  keeps its address in a register for the load and the store as the target does. The old `u8[]` declaration was the
  view A/B needed; the scalar alias was the one C/D needed.
- releaseFrameDLChunks: the six frame-list pointer assignments are now a `static inline selectFrameDLLists()`, also used by the
  three emitters that ended with the same six lines (all still match). Its frame-index read and releaseFrameDLChunks's five
  reads after the list stores are struct-view casts at the use (`((struct { u8 v; } *)&D_main_bss_8011A899)->v`);
  the inline gives the last read its own address, which the second alias used to do.
- osClockRate: the real `u64` from `PR/os_system.h`, low word read as `((u32 *)&osClockRate)[1]`
  (`OS_CLOCK_RATE_LO`). `(u32)osClockRate` loads both words (score 33). The second alias became
  `static inline f32 cyclesToSec(u32 c)`, used for the three tick conversions; the swapA/swapB conversions must stay
  inline expressions (score 19 through the helper, they share one address register in the target).
- The volatile `D_main_bss_8011A8F4_v` alias was not needed at all: a plain read matches. The in-struct cast store
  next to it is still needed (score 22 without). A struct `{ f32 count; f32 a; f32 b; }` at `8011A8F4` replacing
  `FrameTimeAccum` at `8011A8F8` gives identical instructions with only the relocation names changed
  (`gTimeSnapshotCount+0x4` for `gTimeSnapshotSums`, check_func score 2); left as a proposal.
- processSceneNode: the `8011A894` struct alias is a cast at the use, like the two in the frame-counter update.
- The empty `do { } while (0);` in submitSceneNodeRender stays, marked "Matching trick, no legitimate form found
  yet". Tried: the j line inside the clamp's do/while (7, also as `256.0f * z`), the z load inside it as well (40),
  z loaded before `if (arg4)` (14), the clamp as a static inline taking `world[3][2]` (102) or `j` (60). The
  permuter cannot run on it (no target `.s` for a matched function; base score about 52000 in an older run).
- Comments added to the justify rows (the volatile arbiter cast, the volatile flag locals, the two in-struct casts).

### Reusable finding
- gcc 2.7.2 address forms: a plain scalar global keeps its `DECL_RTL` `(mem (symbol_ref))`, so each access is
  `lui`/`%lo`. An array element, a struct field or a dereferenced pointer goes through `memory_address`, which puts
  the constant address in a pseudo that CSE shares (`lui; addiu; lbu 0(r); sb 0(r)`). So when one function wants the
  register form of a scalar's read-modify-write, a local `T *p = &g; (*p)++` gives it with no type pun. A local
  pointer does not help when the point is MEM_IN_STRUCT (CSE folds it back to the symbol); use the struct-view cast.
- A repeated block of statements that matches only with a "separate symbol" alias can often be a `static inline`
  helper: in an inlined body the symbol address is not CSE'd with the caller's.

File: `77 matched in C, 1 still asm, 0 not matching`, `OBJECT MATCH`.

## Trick investigation, 2026-12-06

Target: the empty `do { } while (0);` in submitSceneNodeRender (before `j = (s32)(z * 256.0f / 512.0f);`).
Outcome: **kept**; the file is unchanged apart from one comment line.

- **Mechanism.** In the `.sched2` dump the block starts right after the `if (arg4)` branch and holds: the `world`
  reload `lw t1,0x24(sp)` (A), `lwc1 f0,0x2C(t1)` (B), the 256.0f `movsf` (C), `mul.s` (D). gcc 2.7's
  `priority()` gives B `prio(A) + cost(A) - 1 = 3` (load latency) and C 1; C has no possible dependence (it is
  a `const_double` move, and nothing before it in the block touches f2). Scheduling backward from D picks B first,
  then fills A's latency slot with C. No statement order, temporary, named constant local or operand order can change
  that: only a barrier between B and C (loop notes, or a label of a branch that dies after sched2; jump2 runs after
  sched2 in this build) or moving the block boundary. The sibling renderLitMeshFaceGroup has the same one-line
  `j = (s32)(world[3][2] * 256.0f / 512.0f)` with a `world` reload and gets exactly the trick-free order (constant in
  the slot, and there the constant takes f0), so the target really had something there.
- **Tried this session** (all without the empty loop): `{ f32 scale = 256.0f; z = world[3][2]; j = (s32)(z * scale
  / 512.0f); }` (2), the sibling's one-liner without `z` (2), z set in one `if (arg4)` and the rest in a second
  `if (arg4)` (2; jump threading merges them, no label left), a real float clamp `if (z < 0.0f) z = 0.0f;` (15, extra
  code). Earlier attempts are listed in the phase 4 notes and the depth pass 17 section above.
- **Permuter.** `permute_func.py` cannot run on a matched function, and decomp-permuter's C printer replaces every
  other function body with a prototype, so -O3 stops inlining them (that is where the old ~52000 base score came
  from). Hand-built run in `~/rs64_work/invScene/perm/`: base.c is the preprocessed trick-free file cut after
  submitSceneNodeRender, with `PERM_RANDOMIZE` around the `dlB` allocation and the `if (arg4)` block. Its compile.sh
  splices the candidate's text after `closeFaceColLoad` (the target function plus any helpers the permuter adds)
  onto the full reprinted prefix, so every earlier function is still inlined; target.o is the current matching C
  compiled the same way. Base score 215 (just the one-instruction move). The only score-0 candidate it found was
  inserting `do { } while (0);` between `z = world[3][2];` and the `j` line, which is the trick itself.
- Best trick-free score: 2. `check_func.py`: `OBJECT MATCH`.

### Reusable finding
- To permute a matched function in a file where earlier functions get inlined (-O3), splice the candidate's target
  function into the full file in compile.sh. Otherwise the permuter's printer turns those functions into prototypes
  and the base score is meaningless.

## Object declarations (B12/B13), 2026-12-06

ISSUES.md B13 / the decomp repository's `docs/code_audit/phase4/triage.md` P7. gcc `-Warray-bounds` / "region of size": 6 before, 0 after.

### Declared
- `gLightCacheValidMask` is used as `u32[0x20]` in `sortLitMeshFaces` too (the zero loop wrote
  `(&D_main_bss_8011437C)[d - 0x1F]`); the declaration moved above that function and `D_main_bss_8011437C` is gone.
- `struct FrameRenderState gFrameRenderState` (0x4C bytes, 0x8011A870..0x8011A8BB), declared at the top of the
  file with `struct FogRgb {u8 r, g, b;}`: `unk00..unk02` (870..872; 871/872 are emitFrameClearDl's clearDepth /
  clearColor, `unk00` is also read as a word with them), `fog` (873, FogRgb), `fogNear`/`fogFar` (878/87C), the
  colour overlay `overlayX0/Y0/X1/Y1` (880..886), `overlayR/G/B` (888..88A), `overlayOn/Mode/Frames` (88C..88E),
  `frameCounter` (890), `renderFrame` (894), `unk28` (898), `frameIndex` (899), `sched` (89A, SpSchedState),
  `siCallbacks[4]` (8A4), `nMats` (8B4), `bucketCount` (8B8). Pads at 876, 88B, 88F, 8A1, 8B6.
- Every use of 870..88E, 890, 894, 898, 899 and 8B8 in this file goes through the struct; the separate externs,
  the struct views on them (`((struct { s32 v; } *)&D_main_bss_8011A894)->v` etc.), `FOG_RGB`, `FOG_VIA_8B8` and
  the `extern struct { u32 v; } gFrameRenderStateFrameCounter` are gone. The fog colour in renderLitMeshFaceGroup is now
  `&gFrameRenderState.fog`; cse derives it from the `&bucketCount` register of the loop test (use_related_value),
  which is what the target's `8B8 - 0x45` was.
- `gBucketClearsPerFrame` (buckets cleared per frame) is outside the object range and stays its own `u32` extern.
  As a member at 0x4C it does not match: the loop test's constant-offset address goes into a pseudo that loop.c
  hoists and from which cse derives &bucketCount.

### What it took to keep the match
- All 27 changed functions differ from build/ref only by relocations (`D_main_bss_8011A8B8` ->
  `gFrameRenderState+0x48` etc.); no instruction or register changed.
- A constant-offset field read inside a loop gets its address in a register that loop.c hoists (and cse shares
  with neighbouring fields), where the target re-materialises `lui/lw` each time. Two inline helpers, in the
  style of the existing `frameState*` views (an inline's constant argument is substituted straight into the mem):
  - `isBucketCount(n, &gFrameRenderState.bucketCount)` for the bucket wrap test in sortLitMeshFaces,
    sortSpriteFaces and drawGlyphGrid. `frameStateU32` there matched except that the pre-expanded inline
    loaded the count before the bucket index (v0/v1 swapped); passing the index as the first argument keeps the
    target order.
  - `frameStatePlainU32` (non-in_struct read) for the two `bucketCount` reads after the stores in
    initRenderSubsystem; written as fields, cse reused the `pc` register and s0/s1 swapped.
  - `frameStateU32/U16/F32` moved up next to `frameStateU8` (they are now used before setupCameraMatrices).

### Left as they were
- `D_main_bss_8011A89A` (sched), `D_main_bss_8011A8A4` (siCallbacks) and `D_main_bss_8011A8B4` (nMats) are declared
  in `include/main/bss_801128E0.h`, so this file keeps using those names (the struct lists them as members for
  the layout). Converting them here matched everywhere except initRenderSubsystem, where `nMats` as a
  field put its address in s1 (and 89A's stores moved); not pursued, since the header names stay anyway.

### Outside this file
- `include/main/bss_801128E0.h`: `D_main_bss_8011A89A`, `D_main_bss_8011A8A4`, `D_main_bss_8011A8B4` are fields of
  this object. One declaration would mean moving `struct FrameRenderState` into that header and changing
  `main_heap.c` (89A), `video_scheduler.c` (89A, 8A4, 890) and `texture_loader.c` (8B4, 899) to use it.
- Local externs in other files: `video_scheduler.c:15` (`u32 gFrameRenderStateFrameCounter`), `render_mode_profiler.c:169`
  (`u8 D_main_bss_8011A898`), `texture_loader.c:1229` (`u8 D_main_bss_8011A899`). The labels still exist in the
  bss asm, so they link; they are the same object's fields.

## Data and bss

Defined in `.data` (from `38240.data.s` and `38250.data.s`, no gap between them): `gDefaultMaterialParams` (struct `MaterialParams`, moved to the top of the file),
`gScreenOverlayFillPending`, `gFrameInitDisplayList` (`u32[65]`), `gMaterialRenderPresetModeTable`, `gRenderPresetModeTable`,
`gMaterialSecondaryPresetModeTable`, `gSecondaryPresetModeTable`, `gIdentityFixedMtx` (`u32[16]`).
Fillers: `D_main_80037651` (u8), `D_main_80037652` (u16), `D_main_80037654` (u32), the 7 zero bytes after `gScreenOverlayFillPending`.
A `u8[7]` filler is 4-aligned by gcc and shifts everything after it; the three natural-size fillers do not.
No aliases. No INCLUDE_RODATA removed. `gspTask` is defined in video_scheduler.c; `gGfxUcodeText` / `gGfxUcodeData` stay extern here.

## Data and bss (2026-12-12, Task 8)

Range 0x200-0x16390 of the old `asm/data/main/801128E0.bss.o` (188 labels), now linked from this file. gcc orders
`.comm` symbols by first declaration, and `include/main/display_list_builder.h` declared this range out of address
order while also holding the types the definitions need (`gPostSwapFlags`, typedef `PostSwapFlags`, cannot be declared
ahead of its slot). The types moved to the types-only header `include/main/video_types.h` (with video_scheduler's);
both headers include it. `OBJECT MATCH` (all 77 C functions still match).

- All 140 definitions sit above the declaring includes, in address order, after `PR/sptask.h` and
  `main/video_types.h`. The local types they need (`MeshReleaseEntry`, `VtxCacheSlotVtx`, `FaceVtxLoad`,
  `PassDlRange`, `OrderedDrawRef`, `TextDlRef`, `FrameTimeAccum`) moved up with them.
- Fillers (no label and no alignment explains the gap): `D_main_bss_80112AE8[8]`, `D_main_bss_80112B28[8]`,
  `D_main_bss_80113234` (u32) + `D_main_bss_80113238[8]`, `D_main_bss_801142C8[8]`, `D_main_bss_801163D0`,
  `D_main_bss_8011A834`, `D_main_bss_8011A91C`, `D_main_bss_8011D08C`, `D_main_bss_8011D098[0x400]`,
  `D_main_bss_8011DC48`, `D_main_bss_8011DC60`, `D_main_bss_8011DC68[0xB000]` (the unlabelled 0xB000 after
  `gDpDoneMesgBuf`).
- Array sizes taken from the code: `gVtxCacheSlotOfVertex[0x1000]` (cleared with 0x1000), `gFrame*Chunks[2]`,
  `gTextDLs[0x40]`, `gTextDlRefs[0x40]`, `gOrderedDrawDl[0x200]`, `gPassOrderedDrawStart[4]`, `gVideoFlags[12]`
  (video_scheduler indexes it up to [8]; 9 bytes would put `gClearColorR` at 0x7D89), `gFrameMtxBuffers[2]`.
  `gDLPatchCount` stays `u8[1]` (only [0] is used, and an 8-aligned array cannot start at 0x8011D094).
- `struct FaceVtxLoad` is now `{ cmd; buf; count; }` defined as `gVtxLoadCmd`: an 8-byte `{buf, count}` cannot sit
  at 0x8011A44C (objects over 4 bytes are 8-aligned). `cmd` becomes a struct field, so the store through it may
  alias it (in_struct). `closeFaceVtxLoad` and `flushOrientedFaceVerts` therefore read `cmd` into a local first,
  which gives the target's single load. The `{cmd, buf, count}` layout is inferred from the access pattern and
  the alignment limit, not known from the original source.
- Field views became field accesses: `gMeshReleaseQueue[i].b/.c/.d/.e`, `gVtxCacheSlots[i].stamp`,
  `gOrderedDrawDl[i].dl/.mtx/.node`, `gDepthDrawEntries[n].dl/.mtx/.node/.depthOnly`,
  `gPassOrderedDrawStart[k].orderedStart .. earlyEnd`, `gTextDlRefs[k].dl`, `gVideoFlags[1..8]`,
  `gFrameMtxBuffers[1]`, `gFrameGfxTaskMsg.type/.task`. The text buckets go through
  `gRenderPassBuckets[k].textBuckets` with casts, because that header field is typed `struct DepthDrawEntry *`.
  It is read that way in `beginFrameDLChunk`, so its type was left alone.

## Aliases

- `gFrameGfxTaskMsgTask` = `gFrameGfxTaskMsg.task`
- `gMeshReleaseQueueVtxCol` = `gMeshReleaseQueue[].b` (+4), `gMeshReleaseQueueFaces` = `[].d` (+0x14),
  `gMeshReleaseQueuePatches` = `[].e` (+0x18)
- `gVtxCacheSlotStamps` = `gVtxCacheSlots[].stamp`
- `D_main_bss_8011406C` = `gVtxCacheSlotOfVertex[0xDAC]`; `D_main_bss_8011437C` = `gLightCacheValidMask[0x1F]`
- `D_main_bss_801163DC` .. `D_main_bss_801163F8` = `gVideoBufferAddresses[1..8]`
- `gOrderedDrawMtx` = `gOrderedDrawDl[].mtx`, `gOrderedDrawNode` = `[].node`, `D_main_bss_80116C40` = `gOrderedDrawDl[0xB0].dl`
- `gDepthDrawEntryDl/Mtx/Node/DepthOnly` = `gDepthDrawEntries[].dl/.mtx/.node/.depthOnly`
- `gPassOrderedDrawEnd`, `gPassLateTextStart`, `gPassLateTextEnd`, `gPassEarlyTextStart`, `gPassEarlyTextEnd` =
  `gPassOrderedDrawStart[].orderedEnd/.lateStart/.lateEnd/.earlyStart/.earlyEnd`
- `gVtxLoad` = `gVtxLoadCmd.buf`; `D_main_bss_8011A450` = `gVtxLoadCmd.count` (the `reloc_addrs.txt` entries that
  named `gVtxLoad+4` now name `gVtxLoadCmd+8`; those naming `D_main_bss_8011A89A+n` now name `gFrameRenderState+0x2A+n`)
- `gTextDlRefDls` = `gTextDlRefs[].dl`
- `gAntialiasMode`, `gViAntialiasFlag`, `gViInterlaceFlag`, `gFieldRenderFlag`, `gViFieldModesFlag`,
  `gViDitherFilterFlag`, `gViDivotFlag`, `gViGammaFlag` = `gVideoFlags[1..8]` (render_mode_profiler.c now reads
  `gVideoFlags[1]`)
- `D_main_bss_8011A871` .. `D_main_bss_8011A8B8` and `gFrameRenderStateFrameCounter` = `gFrameRenderState` fields
- `gFrameMtxBuffer1` = `gFrameMtxBuffers[1]`; `D_main_bss_8011A8C9` = `gPostSwapFlags.ackPending`
- `gRenderPassTextBuckets` = `gRenderPassBuckets[].textBuckets`
