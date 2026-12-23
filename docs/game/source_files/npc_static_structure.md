# npc_static_structure report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- npcStaticStructureUpdate (259): MATCH. Changed from theirs: parameter is struct D_80130BB8_type * (the
  `u8 *` plus cast version swapped s2/s3); their `goto l800` is gone (the duplicated arm is cross-jumped back);
  float parameters typed f32. Local struct NpcA; message and record fields are still raw offsets.
- Matching artifact: the `zf` / `t` locals in case 1. Writing the stores directly is score 6 (the load of +0x18
  moves).
- Trailing padding words are `const u32 D_mission_overlay_800A8288[2]`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## B11 fix, 2026-12-07

`StaticStructureNpc` has `union PlayerFrame frame;` at 0x04 (replaces posX/posY/posZ, axes[0x18], velX/Y/Z; the
`datRecord` member stays at 0x34). Callees get `frame.m`, `frame.f`, `frame.v.pos` or a cast of `frame.v.pos` /
`frame.v.vel` instead of `(u8 *)npc + 4`. OBJECT MATCH.
