
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `tickMultiPartVoiceLine` (88; their file is intro_crawl.c): matched. `struct UnkVoiceLine` moved above it;
  unk04 and unk20 are f32 (mallocVoiceLineStruct still matches).
- The two gotos are needed: writing `rs_free(line); return 1;` and `return 0;` in place scores 22.
- hangar_scene.c and bridge_level_select.c declare it as returning u8; here it is s32.
