
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `musicZoneNpcHandler` (109): matched. Needed `s32 msg` followed by `msg &= 0xFFFF;` (gives the
  in-place `andi a1`; a `u16` parameter or a separate local puts it in v1), and a local prototype
  `u8 tickMusicZone(void *, f32)` (without it dt is promoted to double).
- tickMusicZone is tier B and was not ported; check the u8 return type when it is.
- Local types CmSrc, CmRef, CmData, CmNpc, CmTable. dat_npc_setup.c declares the handler as `void ...()`.

## Depth pass

- `tickMusicZone` (334): **matched** on the first compile from the build-check fork's version
  (`tcmaeV`). Changes from the fork: the `__asm__` alias became the real definition `u8
  tickMusicZone(TcData *, f32)`; the iterator out-param is this tree's
  `struct findActiveNpcInSlotChain_arg1` (6 bytes, same frame as the fork's `s32 out[2]`); the fork's `TcCue` became
  a local definition of `struct SongRequest` (same layout as in song_slots_cues.c, which the song_slots_cues.h prototype of
  `applyMusicZoneRequest` takes); the handler's call casts `p` to `TcData *` and the old local prototype is gone.
- The `INCLUDE_RODATA` for `D_mission_overlay_800A8920` is deleted (the function's eight float literals now come
  from the compiler). The three garbage words after the last literal (`0x1043000B, 0, 0x0802A3CF`) are a `.word`
  `__asm__` block at the end of the file, as in grid_cell_mesh/font_and_player_anim/guided_effect_npcs.
- `np[]` (target stores 0x28..0x30 on the stack but never reads them) and the unused `mn[1]` are kept: they set the
  frame. No original-game bug, no uninitialised read.
- Local types: TcSrc, TcData, struct SongRequest. Nothing needed outside the file.
