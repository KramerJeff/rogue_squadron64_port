# Hand-written assembly in `main`

Seven blocks of `main` are built from assembly, not C. None of them is SN gcc output, so they stay assembly in the
matching build. They are not counted in the README's progress table. libultra's own `.s` files (`exceptasm`,
`bcopy`...) are built from `ultralib` and are not covered here.

| Segment | ROM | splat type | Functions | What it does |
|---|---|---|---|---|
| `main/080E0` | `0x080E0`-`0x08120` | `hasm` | `__udivdi3`, `floatToInt` | 64-bit unsigned divide (libgcc's name) and a float-to-int helper |
| `main/192E0` | `0x192E0`-`0x1A410` | `hasm` | `fetchVertexPositionPrimary`, `fetchIndexedVertexPosition`, `normalizeVec3InPlace`, `transformAndEmitFaceVertices`, `convertMat3x4ToN64Mtx`, `packMtxRowFloatToFixed`, `func_main_80018ED4`, `zmemcpy`, `evalCubicSplineAtTime`, `mat3x4Multiply`, `transformVec3ByMat34`, `rotateVec3ByMat3x3`, `vec3Cross`, `quaternionToMat3x4`, `projectPointToScreen` | the renderer's vertex fetch and transform, matrix and vector math, float-to-fixed matrix packing, spline evaluation, and the `memcpy` zlib uses |
| `main/25480` | `0x25480`-`0x25610` | `asm` | `swizzleTextureRowsToTmem` | copies texture rows in the word-swapped order TMEM wants, 8 bytes at a time |
| `main/6B8B0_hasm` | `0x6B8B0`-`0x6BC00` | `hasm` | `transformObjectColliderCenter`, `intersectSegmentWithObjectSphere`, `decrypt_ns_hmt` | collider centre transform, segment-sphere test, and the decryption of `ns_*` HMT texture files |
| `main/8F970` | `0x8F970`-`0x94A80` | `asm` | `runAiAudioStreamPlaybackLoop`, `musyxSynthFrame`, `musyxMixActiveVoices`, `musyxKeyOnVoice`, `initAudioSubsystem`, the sample stream block cache, the `factor5Queue*` and `hw*` helpers, and more (63 in all) | the core of the MusyX synth: per-frame voice mixing, the RSP command list, the audio thread, sample streaming |
| `main/94A80` | `0x94A80`-`0x94F50` | `hasm` | `musyxComputeNotePlaybackRate`, `divideByMixerBaseFrequency`, `scaleFixedPointByRatioA`/`B`, `scaleByPitchTableA`/`B`, `computeNoteRatePairFromTableA`/`B`, `computeVoiceVolumePanCoefficients` | MusyX note pitch to playback rate, and volume/pan coefficients |
| `main/9E3D0` | `0x9E3D0`-`0x9E9D0` | `asm` | `decodeGsmRpe`, `filterGsmLongTermSynthesis`, `filterGsmShortTermLattice`, `synthesizeGsmShortTermPhases`, `computeGsmReflectionCoefs`, `interpolateGsmLar*`, `convertGsmLarToReflection`, and two tables | the GSM 06.10 speech decoder's inner loops, called from `voice_decode.c` |

## Why each is assembly

The signs that rule out the compiler, counted in the split `asm/main/*.s`:

| Segment | Instructions splat marks `handwritten instruction` | Explicit `$at` uses | 64-bit `ld`/`sd` | Other sign |
|---|---:|---:|---:|---|
| `080E0` | 0 | 0 | 0 | found not to be SN gcc output on 2026-12-04 (the decomp repository's `docs/HISTORY.md`, phase 2) |
| `192E0` | 28 | 94 | 8 | data words at the top of the block; the yaml keeps it as one block because of their odd alignment |
| `25480` | 0 | 0 | 4 | `sd` stores; the C file form did not assemble them correctly (`roguesquadron.yaml` comment) |
| `6B8B0_hasm` | 0 | 10 | 0 | found not to be SN gcc output on 2026-12-04 |
| `8F970` | 26 | 191 | 32 | |
| `94A80` | 0 | 14 | 0 | found not to be SN gcc output on 2026-12-04 |
| `9E3D0` | 9 | 77 | 0 | `bltzal $zero, <table>` and `bal` used to load the program counter into `$ra` to find its tables |

gcc keeps `$at` for the assembler and never allocates it, and it emits no 64-bit loads or stores for this game's
32-bit code, so any of these is enough.

## How they are built

- `hasm` segments are assembled from `asm/main/<name>.s` as whole files; the functions in them have no
  `INCLUDE_ASM` line and no C file.
- `asm` segments (`25480`, `8F970`, `9E3D0`) are built the same way.
- Every symbol name comes from `symbol_files/main_overlay.txt`. Rename them there, then re-split; never edit
  `asm/` by hand (it is regenerated).

## Their data

The data only these blocks read stays splat assembly too (`tools/data_queue.py` excludes it):

| Object | Size | Read by |
|---|---|---|
| `main/A2360.data` | 0x20 | `8F970`, by `%hi`/`%lo` symbol (`D_main_800A1760` ... `D_main_800A1778`) |
| `main/A2380.data` | 0x10 | `8F970` (`D_main_800A1780`; the rest is junk padding) |
| `main/A2390.data` | 0x3670 | `8F970` (`0x800A1790`, `0x800A1990`) and `94A80` (`0x800A2FD0` ... `0x800A4DE8`), each address built with `lui`/`ori` |
| `main/8F970.bss` | 0x580 | `8F970` (excluded from `data_queue.py` in the bss wave, not in the orphan task) |

## What could still change

- `192E0`: splitting the leading data from the code (`0x192E0` data, `0x19314` code) is noted in the yaml but not
  done.
- `8F970` and `94A80`: the GameCube MusyX decompilation (the decomp repository's `docs/matching/WORKER_BRIEF.md`,
  MusyX section) is a guide to the structure of these functions, if they are ever written in C for a non-matching
  build.
