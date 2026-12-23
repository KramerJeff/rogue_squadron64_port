## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. gcc 2.7.2 -O2 (unchanged).

Matched (all four tier A): `sndPushGroup`, `sndPopGroup`, `seqPlaySong`, `sndSeqPlay`.

- `sndPushGroup` matched first time once the existing functions `InsertSamples`, `InsertCurves`,
  `InsertKeymaps`, `InsertLayers` and `InsertFXTab` were marked non-static `inline`
  (their out-of-line copies still match). Only the first table walk needs a new `static inline`. Their duplicate
  helper copies were not needed.
- `sndPopGroup`: `RemoveFXTab` is also `inline`; the five other walks are `static inline`.
- `gSndGroupStackDepth` is now `s16` (the target loads it with `lh`).
- `sndSeqPlay` is just `seqPlaySong(..., 0)`, with the latter marked `inline`. This replaces their
  duplicated body.
- `gSndGroupStack` is declared as an array of a one-member struct `SndGroupSlot`. This gives the target's
  `lui at; addu at,at,off` indexing; a plain `u8 *[]` is strength-reduced to a pointer. Their `o = i * 4` byte
  arithmetic was not needed.
- `seqPlaySong`: the local `u32 wanted = id` inside the loop is needed to hoist the `andi` of `id`.
  Defined behaviour.

Local prototypes: `seqStartPlay`, `hwDisableIrq`/`Release`, the `factor5*InsertEntry`/`Remove*` calls.
`gMusyXActiveFlag` comes from `main/musyx_synth.h`.

## Data and bss

Defined (801499F0 0x8FE0-0x9030): `struct SndGroupSlot gSndGroupStack[16]` (the one-member struct moved above the definitions) and `s16 gSndGroupStackDepth`. check_func: OBJECT MATCH.
