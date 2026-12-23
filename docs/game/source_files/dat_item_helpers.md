# dat_item_helpers

## Port from build-check

`calculateDatItemDistanceToPlayer` (43) matches with `sqrtfAsm` (volatile form) returned directly and a local
`f32 d[3]`. The compiler now emits the `1e7f` literal; the existing trailing `const u32` padding word stays as is.
Their file-level asm was not needed. No header changes (the existing prototype takes `u8 *`, so the name is cast).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.
