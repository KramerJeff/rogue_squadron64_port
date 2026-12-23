# matrix_frame_math

## Port from build-check

`orthonormalizeFrameAndSnapToZero` (64) matches. Our old draft only needed `fabsf` replaced by `fabsfAsm`; their
`val` / `eps` locals are not needed. Removing the `INCLUDE_ASM` also removes the rodata the `.s` carried, so the padding
word `0xAFB00014` after the `1e-7f` literal is now a `const u32` (their file used file-level asm). No header changes.
Other differences in their file (`isPointWithinBoundingBox`) were not ported; ours already matches.
