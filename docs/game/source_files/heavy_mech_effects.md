# main/heavy_mech_effects

## Port from build-check

Matched `setRandomPartLaunch` (77) and `heavyMechSubEffectNpcHandler` (464).

- `setRandomPartLaunch` inlines the body of `setRandomFacingDirection`, which is defined later in the file, so a `static inline setRandomFacingDirectionInline` copy is used.
- `heavyMechSubEffectNpcHandler`: their parameter type became `void *arg` (as in our forward declaration); copying it into a `u8 *` local costs score 47. The store to `npc+8` must go through a plain `u8 **` cast, not the `unk08` field, or the load of `D_main_bss_80139574` moves above it (score 8).
- The three message cases share one stack slot through a local union whose padded members place `q`, the message and the position vector. The effect state block is read by offset through the `HF(o)` macro; it has no struct type yet.
- Case 1 also open-codes what `concatChildTransformAlongChain` does (that function is defined later).
- Local types: `HmNode`, `HmV3`, `HmMsg`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.
