# Subtitles

Speech clips wait in a 16-entry queue, `gSpeechClipQueue` (`src/main/speech_playback.c`). Each entry is a 12 byte
struct. The array is a ring: `head` and `tail` are indices rather than pointers. `tickSpeechSubsystem` starts the
head entry in one of 8 voice slots once its delay has run out; the entry gets a subtitle only when `flags & 1`
(`setActiveVoiceLine`, `src/main/voice_subtitles.c`).

```cpp
struct SpeechQueueEntry {
    /* 0x00 */ f32 delay;   // seconds to wait before this clip starts
    /* 0x04 */ u16 clip;    // voice id, mapped to its text id by voiceIdtoTextIdMap
    /* 0x06 */ u16 flags;   // 1 subtitle, 6 duck the music, 8 only into an empty queue, 0x10 cut the current clip,
                            // 0x20 lock the queue, 0x40 accepted while locked, 0x80 may start while the queue is held
    /* 0x08 */ u8  volume;
    // 3 bytes of padding here
}; // size = 0x0C

s32 gSpeechVoiceHandles[8];   // 0x80139B80, voice handle per slot 1..8, -1 = free
u8  gSpeechSlotVolumes[8];    // 0x80139BA0
// RAM addresses 0x80139C70 - 0x80139C73
u8  gSpeechClipQueueHead;
u8  gSpeechClipQueueTail;
u8  gSpeechClipQueueFree;     // 16 = empty
u8  gCurrentSpeechSlot;       // 1..8, 0 = none
// RAM address 0x80139BB0
struct SpeechQueueEntry gSpeechClipQueue[16];

// RAM address 0x80154670
u32   numSpeechSamples;
// RAM address 0x8015467C
u32  *speechSampleOffsets;
// RAM address 0x80154684
void *speechFile;

// RAM address 0x8009FFE0
u16 voiceIdtoTextIdMap[0x2F4];
// RAM address 0x800A5120
u8 speechSampleOffsetsAllocated;
// RAM address 0x800A5121
u8 gSpeechActive;
```

## Speech File

I have some understanding of the speech file (`data_blob/data/speech.raw`) found in the [Data Blob](../data_blob/data_blob.md).

The first word in the file is the number of speech samples(?) found in the file.
In the game's code this is saved to `numSpeechSamples`.

The next `numSpeechSamples` words are the file relative offsets to each of the samples.
In the game's code these offsets are saved to `speechSampleOffsets`.
There's a bit of nuance to these numbers: the top byte of the word isn't part of the offset.
Instead its something like a flag/type entry.
I can't find anything that reads those bytes, so I don't know what they really are.

```cpp
struct speech_offset {
    u32   type :  8;
    u32 offset : 24;
}; // size = 0x8
```

Each sample starts with around 12 bytes worth of a header (of sorts).

```cpp
struct mort_header {
    /* 0x00 */ char file_magic[5]; // Always "MORT\0"
    /* 0x05 */ u8  unk05; // No idea what this byte is
    /* 0x06 */ u16 unk06; // Seemingly 8000 or 16000 for every samle, unclear what this is meant to be. Might be a frequency setting?
    /* 0x08 */ u32 word_count; // Size of the MORT sample in 4-byte words, including the header
}
```

After this header the next `(word_count * 4) - 12` bytes are raw data.
I have no idea how to interpret any of it.
