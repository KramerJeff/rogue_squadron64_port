# The original game

This folder describes how the original N64 game works: its file formats, its systems, and notes on each source
file. It comes from reverse engineering the game in the
[decompilation](https://github.com/KramerJeff/rogue_squadron64). Nothing here is about the port; the port's
documentation is in [`../port/`](../port/README.md), and bugs in the original game code are listed with every other
bug in [`../ISSUES.md`](../ISSUES.md).

Read these notes before guessing at a struct layout.

- [`architecture.md`](architecture.md): the ROM and memory map, the systems in `main`, the three overlays, the
  assets, and notes on the game's zlib.
- [`source_files/`](source_files/README.md): one report per game source file, with its structs and behaviour.
- The topic folders below.

## Topic folders

### File formats

| Folder | What it covers |
|---|---|
| [`data_blob`](data_blob/data_blob.md) | The asset blob, its segment and block headers, the manifest, asset extraction |
| [`dat_files`](dat_files/dat_file.md) | Level DAT files: spawn points, props, item names |
| [`hmp_files`](hmp_files/hmp.md) | HMP terrain height maps, with a PNG converter |
| [`hmt_files`](hmt_files/hmt_files.md) | HMT texture files |
| [`hob_files`](hob_files/hob_files.md) | HOB model files, with annotated X-wing, radar dish and destroyed-building examples |
| [`image_files`](image_files/image_files.md) | Images with full and partial headers |
| [`model_animations`](model_animations/model_animations.md) | Model animation data |
| [`snd_files`](snd_files/snd_files.md) | The `pool`, `proj`, `sdir` and `samp` sound banks |
| [`text_files`](text_files/text_files.md) | Text files and their masking, with an unmasking script |
| [`cutscenses`](cutscenses/cutscenes.md) | Cutscene files, with an annotated level 0 intro |

### Game systems

| Folder | What it covers |
|---|---|
| [`npc_stuff`](npc_stuff/npc_stuff.md) | NPC contexts, the slot system and the NPC update functions |
| [`hud_stuff`](hud_stuff/hud_stuff.md) | HUD element structs |
| [`menus`](menus/menus.md) | Menu screens and their structs |
| [`mission_objectives`](mission_objectives/mission_objectives.md) | Objective handles and the per-level objective tables |
| [`controller_stuff`](controller_stuff/controller_stuff.md) | Controller input, the Rumble Pak and controller settings |
| [`save_data`](save_data/save_data.md) | Save data and medal info |
| [`cheat_codes`](cheat_codes/cheat_codes.md) | Cheat codes, their CRC32 check, and the Naboo Starfighter unlock |
| [`subtitles`](subtitles/subtitles.md) | The speech clip queue and voice subtitles |

### Engine and boot

| Folder | What it covers |
|---|---|
| [`architecture.md`](architecture.md) | ROM and memory map, overlays, the systems in each segment, zlib |
| [`dma_slots`](dma_slots/dma_slots.md) | The eight DMA slots that stream data from ROM in chunks |
| [`dma_linked_list`](dma_linked_list/dma_linked_list.md) | The service workers: game threads that each own a message queue |
| [`hand_written_asm`](hand_written_asm/hand_written_asm.md) | The seven hand-written assembly blocks in `main` |

### Notes

| Folder | What it covers |
|---|---|
| [`unsorted_thoughts`](unsorted_thoughts/unsorted_thoughts.md) | Everything else: short notes on topics without a folder of their own |

## Files beside the write-ups

Many folders hold `.c`, `.py`, `.txt`, `.yaml` and data files next to the Markdown write-up. They are reference
snippets and samples: small utilities that extract or parse the format, old m2c output of the functions involved
(the `func_<address>.c` files), and annotated sample data. None of them is built or run by this repository.

## Old names and old paths

- Some of the older notes use address names such as `func_800653B4`. Search `symbol_files/` for the address
  (`0x800653B4`) to find the current name (`setupNpcUpdateFunctions`).
- Comments in `src/` and `symbol_files/` still cite these documents by their old paths. `docs/<topic>/...` now means
  `docs/game/<topic>/...`, and `docs/matching/reports/<name>.md` now means `docs/game/source_files/<name>.md`. Those
  files are not edited for this, to keep merges from the decomp clean.
- A few notes name files that are only in the decomp repository (`docs/HISTORY.md`, `docs/matching/WORKER_BRIEF.md`,
  `docs/code_audit/phase4/...`). They say so where they do.
