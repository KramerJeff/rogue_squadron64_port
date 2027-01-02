#ifndef MAIN_VOICE_POOL_H
#define MAIN_VOICE_POOL_H

#include "PR/ultratypes.h"
#include "common_types.h"

struct some_voice_playback_thing {
    u8  pad0000[0x1200 - 0x0000]; /* 0x0000 */
    u8  unk1200;                  /* 0x1200 */
    u8  unk1201;                  /* 0x1201 */
    u8  unk1202;                  /* 0x1202 */
    u8  unk1203;                  /* 0x1203 */
    u8  pad1204[0x1214 - 0x1204]; /* 0x1204 */
    u32 pad1214;                  /* 0x1214 */
    u32 pad1218[0x1228 - 0x1218]; /* 0x1218 */
}; // size 0x1228

f32 getVoicePlaybackProgressByKey(s32, f32*);

/* Definitions in main/voice_pool.c. */
struct SpeechStreamDecoder;
struct SpeechStream;
s32 assignSpeechSlotHandle(u32 slot);
s32 allocAndConfigureNewVoice(u32 sample, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 fxVol);
void stopVoiceSlotSynced(s32 slot);
s32 stopVoiceByHandle(s32 handle);
u8 isVoiceHandleActive(s32 handle);
u8 isSpeechStreamBusy(void);
s32 setVoiceMixByKey(s32 key, u8 vol, u8 pan, u8 span, u8 fxVol);
void serviceVoicePoolFrame(void);
s32 loadSpeechFile(s32 file, OSId id);
void initSpeechStreams(void);
void waitForSpeechSlotsIdle(void);
void shutdownSpeechStreams(void);
s32 updateSpeechStreamCallback(s32 buffer1, s32 samples1, s32 buffer2, s32 samples2, s32 slot);
void dmaVoiceSampleAndSignal(u8 *src, u8 *dst, s32 size, OSMesgQueue *queue);
void initSpeechStream(struct SpeechStreamDecoder *v, s32 srcAddr, s32 pcmRing, s32 pcmRingSamples, s32 dmaRead);
void serviceStreamingVoice(u8 *streamBytes);
u32 consumeVoiceSamples(struct SpeechStream *stream, u32 count);
void advanceVoiceStateToPlaying(u8 *stream);
void stopSpeechStreamDecode(u8 *stream);

#endif
