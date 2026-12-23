# input_and_demo_playback report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- updateControllerInputs (170): MATCH. The old `#if 0 ... #else INCLUDE_ASM` block differed only at the fabsf
  calls; fabsfAsm fixes that. Their dead `gPolledControllerPads[var_s3];` statement is not needed and was dropped.
- The target relocates two gGameSettings fields by their own symbols, so the function uses local externs
  gGameSettingsNoControllerAtBoot (gGameSettings+0x16, unk16) and gGameSettingsFlags1 (+0x10, the DEMO_ACTIVE word; pinned
  in reloc_addrs.txt).
- The INCLUDE_RODATA D_mission_overlay_800A6230 line is gone; rodata_0BF800_pad holds the padding words.
