# object_collision

## Port from build-check

Source: fork MikeSemicolonD/rogue_squadron64, branch build-check (b470215). File ends in OBJECT MATCH.

- Matched: findSegmentObjectSphereHit (141), getSegmentSphereEntryT (65), both on the first try with
  `sqrtfAsm` (volatile form).
- Local type: `struct SegmentSphereHit` (0x28). Local prototypes for `intersectSegmentWithObjectSphere`,
  `collideSegmentAgainstObjectNodes`, `normalize_vector`.
- Removed the `INCLUDE_RODATA` for `D_main_8003C8F8` (-1.0f, now a literal); the trailing padding word 0x46327180 is
  now `const u32 D_main_8003C8FC`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass (2026-11-30): giant collideSegmentAgainstObjectNodes

**collideSegmentAgainstObjectNodes (917 insns) MATCHED.** The file is now fully C (only the `fake_func_8006ACA4`
padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`. Its nine floats (1.0, +-10000, -1, -1, +-1000, pi, pi) come
from the compiler as literals; there was no `INCLUDE_RODATA` line to remove. No permuter result was used (one run was
started at check score 5 and killed when the hand fix matched).

Score history (check_func): first compiling draft 416 (919 insns) -> 150 (variable reuse) -> 107 (parent walk) -> 75
-> 55 (control flow of the returns) -> 36 -> 5 -> MATCH.

Timings (wall clock, approximate): briefs, reports, `.s`, m2c and the HOB docs 30 minutes; whole function typed in
one go 25 minutes (compiled first time); 416 -> 36 about 60 minutes; 36 -> 5 about 25 minutes (a small `cc1n64`
harness for the address and operand-order questions, `-dS` to read sched1); 5 -> MATCH 15 minutes.

### What the function does
For each collision shape of the object (`object_entry->header_end_offset` points at 0x1C-byte entries, ended by
node 0xFF) it builds the world matrix of the shape's node (only when the node changes), then:
- type 0, box: transforms both corners, slab test along the three matrix columns (normalised), keeps the entry face
  (0-2 positive, 3-5 negative side). Hit: position, face normal (or -d if the start is inside), t, distance, and
  `volume` = box volume (`(max - min) * column length` per axis, written through `a[]`).
- type 1, vertical cylinder: base centre `min`, height `max[0]` (scaled by the Y column), squared radius `max[1]`
  (scaled by the squared X column). Cap test, start-inside test, then side (quadratic) test; `volume` = cylinder volume.
- any other type: return 0. On a hit `out->part` is the object's named node (unknown_offsets[0] list, 10-byte entries)
  for that node, or NULL.

### Structs and prototypes (local to the file)
- `struct ObjCollShape` (0x1C: type, node, min[3] at 0x04, max[3] at 0x10), `struct ObjNamedNode` (0x0A: name[8],
  node at 0x09).
- `struct SegmentSphereHit`: `pos` is now a `struct Struct3f` (the hit copies `*p` as a 12-byte struct: lw/sw, not
  lwc1/swc1), `unk24` is now `struct ObjNamedNode *part`.
- All four C functions take `struct MeshInstance *` (the mesh instance, main/bss_80139020.h) instead of
  `u8 **`, and `struct Struct3f *p`; `findSegmentObjectSphereHit`, `getSegmentSphereEntryT` and
  `transformMeshPartIntoWorld` lost their byte offsets (`afloat_list[3]` = sphere at 0x48, `afloat_list[4]` at 0x4C,
  `header_end_offset` at 0x58) and still match. `main/192E0.h` is included for mat3x4Multiply /
  transformVec3ByMat34 (the local `void *` prototype is gone). intersectSegmentWithObjectSphere has a matching local
  prototype.

### What decided it
- **Variable reuse.** The target uses six float variables for everything: x ($f14), y ($f22), z ($f24), w ($f12),
  t ($f20), tmin/tmax ($f26/$f16). `z = 1/len; x = m0*z; y = m1*z; z = z*m2;` (hence `mul z, z, m2`), the dot
  products go back into `w` and `t`, the cylinder reuses y for the top height and later for the cap distance (an
  original quirk: a missed cap test leaves y overwritten for the side test). Writing it with one name per value: 416;
  with the reuse: 150.
- **Parent walk as an inline** `objNodeWorldMatrix(&obj->meshdef0[curNode], bufs)`: the inlined argument is what gives
  `(i * 0x4C + obj) + 0xC` (a plain `&obj->meshdef0[i]` gives `obj + (i * 0x4C + 0xC)`), and `&bufs` / `k = 0`
  computed before the branch. Inside it node and parent are one variable (s1), the result buffer a separate one (so
  it gets s0 like m). This was the last 5 points.
- Dot products: `a` (min corner) before `b` in both arms; `if (d[1] != 0) face = 1; else face = 2;`.
- Returns: `if (shape->type != 1) break;` (shares the loop's `return 0`), the named-node lookup `break`s to one
  `return 1`, and the cylinder side hit is `if (out != NULL) { ... goto found; } return 1;` (that return is the block
  the other `return 1`s cross-jump into).
- `col = &m[0][face]` pointer for the hit normal (gives `addu v0, m, idx`; `m[0][face]` gives the reverse order).
- Cylinder cap test: `x = ...; sq = x * x; y = ...; x = sq + y * y;` (sched1 order and the temp register), and
  `y = sqrt(...); y = a[1] + max[0] * y;`. Inside test: delta stores in the order [0], [2], [1].

### For the orchestrator
- hob.h: `meshdef0_inner.unknown_meshdef0_pointer0` etc. point at other `meshdef0_inner` entries of the instance
  (mesh_objects.c stores `(struct meshdef0 *)&n0[k]`); typed as `struct meshdef0 *`, every walker converts. Typing them
  `struct meshdef0_inner *` would remove those conversions (check every user). `object_entry.header_end_offset` and
  `offs.hdr.unknown_offsets[0]` are relocated pointers (collision shapes, named nodes) held in `u32`, so they need an
  integer-to-pointer cast here.
- Other files declare these functions with `u32` / `u8 *` parameters (main/effect_objects.c, npc_cues_emitters.c:
  `findSegmentObjectSphereHit(u32, f32 *, f32 *, void *)`, `transformMeshPartIntoWorld(u32, f32 *)`; main/craft_npc_spawning.c
  `transformMeshPartIntoWorld(u8 *, void *)`). Their definitions now take
  `(struct MeshInstance *, struct Struct3f *, f32 *, struct SegmentSphereHit *)` and
  `(struct MeshInstance *, f32 *)`; a shared header (e.g. include/main/object_collision.h) would need
  SegmentSphereHit / ObjNamedNode moved to a header too.
