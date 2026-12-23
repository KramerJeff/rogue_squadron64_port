# main/voice_subtitles

## Port from build-check

Matched `linkHudNodeAndComputeScreenPos` (73) and `tickVoiceSubtitleDisplay` (319). The old `#if 0` attempt at the second one is deleted.

- `linkHudNodeAndComputeScreenPos` uses `struct ui_element` and a local `struct subtitle_owner`. The parameter has to be typed directly: a `void *` parameter copied to a local adds two instructions.
- `struct active_subtitle.unk0C` is read signed (`(s16)` cast); it could be `s16`.
- `tickVoiceSubtitleDisplay`: their `SETV` macro became `static inline forceSubtitleText`. The short-lived local copies of `gActiveSubtitle` (`sub`, `info`, `info2`) and their store order are needed for the match.
- The target passes the text id to `getVoiceTxtStringPtr`, which is declared and defined with no arguments (`main/text_files`). It is called through a function-pointer cast; without the argument the score is 3.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.
