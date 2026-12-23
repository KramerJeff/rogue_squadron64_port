# main/debug_text

## Legitimacy fixes

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass

`flushDebugTextOverlay` (247 insns): **matched**. The old `#if 0` / `#else INCLUDE_ASM` block (decomp.me draft) was
replaced by a clean version shaped like the build-check fork's, with none of its `register asm` pins:

- The six setup commands are the standard gbi macros (RenderMode NOOP, CycleType COPY, TextureFilter POINT,
  TexturePersp NONE, AlphaCompare THRESHOLD, BlendColor), each preceded by a local `DBG_DL_CHECK` macro
  (`if (dl >= gDLChunkEnd) { gSPLine3D(dl,0,0,0); dl = allocateDisplayListBuffer(); }`). The in-loop check
  tests `dl + 1`. The 8012BF2A/2C cursor resets sit after the `if`, shared with the early-out path, as in the target.
- The glyph rectangle is plain `gDPTextureRectangle(dl, x*4, y*4, (x+7)*4, (y+6)*4, G_TX_RENDERTILE, (col*8)<<5,
  t<<5, 0x1000, 0x400)`; hand-written words also match.
- First compile scored 11: the target copies the `strchr` result to v1 and computes the difference into a1
  (the fork pins both with `register asm`). Fix: store the difference back into the `u8 c` variable that held the
  `strchr` argument (`c = s - gDebugFontCharset;`) and divide `c` directly. Reusing that variable is the whole match.
