# src/main/voice_pool.c (speech / MusyX streamed voice pool) - worker report

Final state: 15 matched in C, 5 still asm (4 of them with drafts, plus fake_func_8009C2C8 padding), `OBJECT MATCH` (gcc 2.7.2 -O2, as pinned).

## Matched this pass (6)
stopVoiceSlotSynced (53), initSpeechStreams (58), setVoiceMixByKey (81), loadSpeechFile (90),
allocAndConfigureNewVoice (136), serviceStreamingVoice (203).

## Drafts (#if 0 under INCLUDE_ASM; all compile when enabled)
- getVoicePlaybackProgressByKey: score 4. Rodata-blocked, .text identical. The u32->f32 2^32 correction constants
  must come from D_main_8003DF10 / D_main_8003DF18 (compiler emits its own .rodata $LC).
- serviceVoicePoolFrame: score 4. Rodata-blocked, .text identical. Needs D_main_8003DF08 (u32->f32 constant;
  D_main_8003DF00 already works as `extern const f32`). Second reloc diff: the strength-reduced loop base is
  `gSpeechStreams+0x1218` in mine vs `gSpeechSlotStopCountdown` in the target (same address). The original clearly
  used one struct array (givs s5/s4/s3 derived from s2 by -0xC/-0x3B/-0x10), so it needs the stream array as one
  struct; if the reloc comparison resolved symbol+addend to an address this would be .text-identical already.
- consumeVoiceSamples: score 3. Only diff: target computes `unk11D8 - unk11D4` into v0 and then `move v1,v0`;
  mine computes straight into v1. Tried: separate temp, ternary/MIN forms, inline helpers (value / param-modifying),
  s32 vs u32, u8* offset style, ret variable. None produce the extra move.
- isVoiceHandleActive: score 16. Same shape as getVoicePlaybackProgressByKey (`handle = find(handle)` via the inline),
  but target copies handle a0->a1 at entry and uses a0 for loop index and result; mine keeps handle in a0. Tried goto
  forms, separate slot var, u32 param, u8 return (callers declare `u8 isVoiceHandleActive(s32)`), volatile read.

## Key findings / reusable tricks (this file)
- The slot table gSpeechSlots (stride 0x1228) is really gSpeechStreams + 0x1200: each element of
  gSpeechStreams is a 0x1228-byte voice stream whose bytes 0x1200.. are the "slot" fields
  (0x00 state, 0x01-0x03 mix, 0x04, 0x08 rate, 0x0C voice id, 0x10, 0x14, 0x18 sub-state, 0x19, 0x1C, 0x20 f32 progress,
  0x24 handle). Because relocs are by symbol name, each field the asm reaches through its own symbol
  (gSpeechSlotVol/22/23/24/28/2C/30/34/38/39/3C/40/44, gSpeechStreamFramesLeft) has a "view" extern with a
  0x1228-stride struct.
- Slot state byte is effectively volatile: `switch` on it gives `lbu; andi 0xFF`, and volatile stores block the
  delay-slot fill before osSendMesg. Declared `extern volatile struct UnkSpeechVoiceSlot D_speechSlotsVol[]
  __asm__("gSpeechSlots")` (alias keeps the reloc name and the `lui/addu at` addressing; casting the pointer
  to volatile does NOT, it materialises the base in a register). `volatile u8 unk1200` in the alloc struct likewise.
- Queue lock/unlock (osRecvMesg / osSendMesg / osCreateMesgQueue on gSpeechMutexQueue) were static inline helpers
  in the original: written inline, gcc CSEs the queue address into an s-register; via inline helpers it is
  rematerialised per call as in the target.
- loadSpeechFile: two `return 1` paths with the target's register choice matched with `goto ok; ... return 0; ok: return 1;`.
- allocAndConfigureNewVoice: `(offs & 0xFFFFFF) + speechFile` needed speechFile as an integer (u32 alias) - pointer +
  int puts the operands in the other order.
- serviceStreamingVoice: `u16 count = v->unk11A0 - 1; v->unk11A0 = count; ... if (count == 0)` gives the target's
  `andi 0xFFFF` test; `if (x > 0x100) x -= 0x100; else x = 0;` gives the bnezl layout.
- serviceVoicePoolFrame end: `OSTime now = osGetTime();` (u64, keeps v0 live) fixed regalloc of the time diff.

## Local declarations added (no headers touched)
View structs UnkSpeechVoiceSlotView/ByteView/U32View/F32View/U16View; struct UnkVoiceStreamAlloc,
UnkVoicePoolStream, UnkVoicePoolStreamFull, UnkVoiceStreamSvc; asm-aliases D_main_80153420_alloc/_pool/_full,
speechSampleOffsetsU32, numSpeechSamplesU32, speechFileU32, D_speechSlotsVol, D_speechSlot18Vol;
prototypes for sndStreamMixParameter, setupAssetDma, getAssetRomAddress, sndStreamAlloc,
sndStreamFree, decodeAndFillVoiceBlock, serviceStreamingVoice(u8 *), advanceVoiceStateToPlaying,
updateSpeechStreamCallback. Externs speechFile (void *), numSpeechSamples (s32), gSpeechServiceStartTime/78/80 (u32),
D_main_8003DF00 (const f32).

## Header notes
- include/main/voice_pool.h `struct some_voice_playback_thing` matches the 0x1200.. slot layout (unk1200 state etc.).
- src/main/speech_playback.c declares `u8 isVoiceHandleActive(s32)`; the asm returns 0/1 so u8 or s32 both fit.

## Unblocking
- Migrating main rodata so D_main_8003DF08/DF10/DF18 come from this file would let getVoicePlaybackProgressByKey
  match as drafted, and serviceVoicePoolFrame too once the gSpeechSlotStopCountdown vs gSpeechStreams+0x1218 naming is
  resolved (e.g. drop the bss sub-symbols inside gSpeechStreams's range, or have the comparison resolve addresses).

## Depth pass

Final state: `18 matched in C, 2 still asm, 0 not matching` / `OBJECT MATCH` (gcc 2.7.2 -O2, as pinned).

- consumeVoiceSamples, still score 3. The `-dc` / `-dt` RTL dumps show what has to happen: the target needs the
  subtraction in its own pseudo, copied into the result pseudo, and the copy kept. In every form tried here, one of
  three things removes it: cse's "previous insn sets the source" swap (when the copy directly follows the
  subtraction), combine folding the subtraction into the copy (when the temporary dies at the copy), or cse
  replacing the temporary by the result in the compare. Tried: separate `d` temporaries (used and unused in the compare),
  an unrelated copy (`lim = n`) between the subtraction and the copy, reusing the 11A8 scratch variable for the
  difference, MIN inlines in four shapes (local result, modified parameter, ternary both ways), a statement
  expression, and a volatile counter. One 15-minute permuter run (base 105) found nothing.
  The pattern (a value computed into one register, then `move`d into the one that is conditionally overwritten)
  is what an inline function produces when its parameter is assigned inside it: integrate.c copies such an
  argument into a fresh pseudo. That copy survives only if something separates it from the computation (see
  "Inline parameter copies" in song_sequencer.md). A two-parameter min inline whose *other* argument also needs a copy
  is the next thing to try.
- Needs nothing outside the file.

## Port from build-check, then rewrite

consumeVoiceSamples now matches (`19 matched in C, 1 still asm` / `OBJECT MATCH`). It was first ported from the
`build-check` branch of MikeSemicolonD/rogue_squadron64, whose version only matched with a trailing
`if (w || avail)` that read unset locals. That has been replaced.

The current form reads no unset locals. A permuter run seeded from the old score-3 draft (about 50,000 iterations)
found it. It copies `avail` into a second variable, `queued`, compares and returns through `queued`, and still
clamps and adds through `avail`. Without the final `queued = avail; return queued;` it scores 3 again.

## Phase 4 trick cleanup, 2026-12-06

`check_func.py`: 19 matched in C, 1 still asm, 0 not matching, OBJECT MATCH. All 8 `__asm__` aliases are gone.

- `speechSampleOffsets`, `numSpeechSamples`, `speechFile`: one declaration each (`void *`, `s32`, `void *`) at the top
  and casts at the use (`(u32)numSpeechSamples`, `((u32 *)speechSampleOffsets)[sample]`, `(u32)speechFile`).
- `gSpeechStreams` (declared four ways: alloc / pool / full views and `data[0x1228]`): one `struct
  UnkSpeechVoiceStream` covering 0x11DD..0x1228, which is the type the header already forward-declares. The bytes from
  0x1200 are the same as `gSpeechSlots..80154644` (and `gSpeechStreamFramesLeft` = +0x11A0); splat named them
  separately and the code uses whichever name the target's relocations use.
- `D_speechSlotsVol` / `D_speechSlot18Vol` (volatile aliases of `gSpeechSlots` / `gSpeechSlotStopCountdown`):
  `struct UnkSpeechVoiceSlot.unk0` (the slot state) is now declared `volatile` in the one declaration, and
  `gSpeechSlotStopCountdown` (the stop countdown) is declared `volatile`. Both are really shared with
  `serviceVoicePoolFrame`, which runs from the SI callback, and `waitForSpeechSlotsIdle` busy-waits on the state. The
  functions that used the non-volatile view (`assignSpeechSlotHandle`, `waitForSpeechSlotsIdle`...) still match with a
  volatile field (gcc 2.7.2).
- `isVoiceHandleActive`'s identical-arm `if` now carries `TODO(revisit)`.

## Data and bss

Defined `speechSampleOffsetsAllocated`, `gSpeechActive` and the pad bytes at `junk_800A5122` as seven u16 globals (`junk_800A5122`, `D_main_800A5124..512E`): a u8[14] or a struct of it was aligned to 4 and moved the symbol. OBJECT MATCH.

## Data and bss

Defined (80153420 0x0-0x1270): one `struct SpeechStream gSpeechStreams[1]` of 0x1228 bytes holding everything the old views named (framesLeft at +0x11A0, slotState +0x1200, vol/pan/span/prio, sampleRate, streamId, pcmBuffer, pcmBufferSamples, stopCountdown, fxVol, samplesPlayed +0x121C, duration +0x1220, handle +0x1224), then `gSpeechNextHandle`, `gSpeechMutexQueue`, `gSpeechMutexMsg[1]`, `gSpeechServiceStartTime`, `numSpeechSamples`, `gSpeechPcmBuffer`, `gSpeechServiceTime`, `speechSampleOffsets`, `gSpeechServiceEndTime`, `speechFile`. `struct SpeechSlot` and all view structs are gone. `stopCountdown` is no longer volatile: a volatile field changes `serviceVoicePoolFrame` (the target reads it through a hoisted pointer); the old volatile view was used only for one store in `stopVoiceSlotSynced`. The SI callback shares `stopCountdown`, so it is written from interrupt context while the field is no longer volatile: a future edit must not let the compiler cache it in a register across a call or a loop.

## Aliases

- `gSpeechSlots` = `gSpeechStreams[0].slotState`; `gSpeechSlotVol`/`Pan`/`Span`/`Prio`/`SampleRate`/`StreamId`/`PcmBuffer`/`PcmBufferSamples`/`StopCountdown`/`FxVol`/`SamplesPlayed`/`Duration`/`Handle` = the same-named fields of `gSpeechStreams[0]`; `gSpeechStreamFramesLeft` = `gSpeechStreams[0].framesLeft`

check_func: OBJECT MATCH.
