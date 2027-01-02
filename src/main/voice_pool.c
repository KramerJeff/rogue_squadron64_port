// Speech playback: one GSM-compressed speech stream (gSpeechStreams) fed from the speech file by DMA, decoded
// by voice_decode.c into a PCM ring and played through a MusyX stream (sndStreamAlloc). Each stream is a GSM
// decoder state plus DMA/decode bookkeeping (struct SpeechStreamDecoder) and a slot control block at +0x1200
// (struct SpeechSlot: state, handle, samples played). serviceVoicePoolFrame runs from the SI callback.
// Entry points (speech_playback.c): initSpeechStreams, loadSpeechFile, allocAndConfigureNewVoice,
// isVoiceHandleActive, setVoiceMixByKey, getVoicePlaybackProgressByKey, stopVoiceByHandle, shutdownSpeechStreams.
#include "common.h"
#include "PR/os.h"

#include "main/voice_pool.h"
#include "main/display_list_builder.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/voice_decode.h"
#include "main/asset_dma_manifest.h"

struct SpeechStream {
    u8 pad0000[0x190];
    u32 dmaRead;
    u32 srcAddr;
    u32 pcmRing;
    u32 pcmRingSamples;
    u8 bitRing[0x1000];
    u16 framesLeft;
    u16 unk11A2;
    u32 dmaWordsLeft;
    u32 tailSamplesLeft;
    OSMesgQueue dmaQueue;
    OSMesg dmaMsg[1];
    u32 bitPos;
    u32 decodeByteOffset;
    u32 fetchByteOffset;
    u32 samplesConsumed;
    u32 samplesDecoded;
    u8 dmaPending;
    u8 decodeState;
    u8 decodeBudget;
    OSMesgQueue mesgQueue;
    OSMesg mesgBuf[2];
    volatile u8 slotState;
    u8 vol;
    u8 pan;
    u8 span;
    u8 prio;
    u8 pad1205[3];
    u32 sampleRate;
    s32 streamId;
    void *pcmBuffer;
    s32 pcmBufferSamples;
    u8 stopCountdown;
    u8 fxVol;
    u8 pad121A[2];
    u32 samplesPlayed;
    f32 duration;
    s32 handle;
};

struct SpeechStream gSpeechStreams[1];
s32 gSpeechNextHandle;
OSMesgQueue gSpeechMutexQueue;
OSMesg gSpeechMutexMsg[1];
u32 gSpeechServiceStartTime;
s32 numSpeechSamples;
void *gSpeechPcmBuffer;
u32 gSpeechServiceTime;
void *speechSampleOffsets;
u32 gSpeechServiceEndTime;
void *speechFile;

u8 speechSampleOffsetsAllocated = 0;
u8 gSpeechActive = 0;
u16 junk_800A5122 = 0x1021;
u16 D_main_800A5124 = 0xA3C2;
u16 D_main_800A5126 = 0x0010;
u16 D_main_800A5128 = 0x0C02;
u16 D_main_800A512A = 0x942B;
u16 D_main_800A512C = 0;
u16 D_main_800A512E = 0;

s32 assignSpeechSlotHandle(u32 slot) {
    u32 i;

    for (;;) {
        for (i = 0; i < 1; i++) {
            if (gSpeechStreams[i].slotState != 0) {
                if (i != slot) {
                    if (gSpeechStreams[i].handle == gSpeechNextHandle) {
                        break;
                    }
                }
            }
        }
        if (i == 1) {
            break;
        }
        gSpeechNextHandle++;
        if (gSpeechNextHandle == -1) {
            gSpeechNextHandle = 0;
        }
    }
    gSpeechStreams[slot].handle = gSpeechNextHandle;
    gSpeechNextHandle++;
    if (gSpeechNextHandle == -1) {
        gSpeechNextHandle = 0;
    }
    return gSpeechStreams[slot].handle;
}

struct SpeechStreamDecoder;

static inline void lockSpeechQueue(void) {
    osRecvMesg(&gSpeechMutexQueue, NULL, 1);
}

static inline void unlockSpeechQueue(void) {
    osSendMesg(&gSpeechMutexQueue, NULL, 0);
}


s32 allocAndConfigureNewVoice(u32 sample, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 fxVol) {
    s32 i;
    struct SpeechStream *v;

    if (gSpeechActive && sample < (u32)numSpeechSamples) {
        for (i = 0; i < 1; i++) {
            if (gSpeechStreams[i].slotState == 0) {
                break;
            }
        }
        if (i != 1) {
            v = &gSpeechStreams[i];
            osCreateMesgQueue(&v->mesgQueue, v->mesgBuf, 2);
            if (rate == 0) {
                rate = 0x3E80;
                if (!(((u32 *)speechSampleOffsets)[sample] >> 24)) {
                    rate = 0x1F40;
                }
            }
            v->prio = prio;
            v->vol = vol;
            v->pan = pan;
            v->span = span;
            v->fxVol = fxVol;
            v->sampleRate = rate;
            v->pcmBuffer = gSpeechPcmBuffer;
            v->pcmBufferSamples = ((rate * 8 / 30 + 0x9F) / 160) * 160;
            lockSpeechQueue();
            initSpeechStream((struct SpeechStreamDecoder *)v,
                               (((u32 *)speechSampleOffsets)[sample] & 0xFFFFFF) + (u32)speechFile,
                               (s32)v->pcmBuffer, v->pcmBufferSamples, (s32)rs64_fn_handle(dmaVoiceSampleAndSignal));
            v->streamId = -1;
            v->slotState = 1;
            unlockSpeechQueue();
            return assignSpeechSlotHandle(i);
        }
    }
    return -1;
}

struct SpeechStreamDecoder;
s32 sndStreamAllocLength(s32);
void *rs_malloc(u32, u16);
void rs_free(void *);

static inline u8 getSpeechSlotState(s32 slot) {
    return gSpeechStreams[slot].slotState;
}

void stopVoiceSlotSynced(s32 slot) {
    switch (getSpeechSlotState(slot)) {
        case 1:
            gSpeechStreams[slot].slotState = 0;
            break;
        case 2:
            lockSpeechQueue();
            stopSpeechStreamDecode((u8 *)&gSpeechStreams[slot]);
            gSpeechStreams[slot].slotState = 3;
            gSpeechStreams[slot].stopCountdown = 4;
            unlockSpeechQueue();
            break;
    }
}


static inline s32 findSpeechVoiceSlotByHandle(s32 handle) {
    u32 i;

    for (i = 0; i < 1; i++) {
        if (gSpeechStreams[i].slotState != 0 && gSpeechStreams[i].handle == handle) {
            return i;
        }
    }
    return -1;
}

s32 stopVoiceByHandle(s32 handle) {
    s32 slot;

    if (handle == -1 || !gSpeechActive) {
        return 0;
    }
    slot = findSpeechVoiceSlotByHandle(handle);
    if (slot == -1) {
        return 0;
    }
    stopVoiceSlotSynced(slot);
    return 1;
}

static inline s32 findSpeechVoiceSlotByHandleView(s32 handle) {
    u32 i;

    for (i = 0; i < 1; i++) {
        if (gSpeechStreams[i].slotState != 0 && gSpeechStreams[i].handle == handle) {
            return i;
        }
    }
    return -1;
}

u8 isVoiceHandleActive(s32 handle) {
    if (gSpeechActive) {
        /* TODO(revisit): compound branch with identical arms; needed to match: both arms make the same call, which
           moves handle out of a0 (the inner test is always true here) */
        if (gSpeechActive) {
            handle = findSpeechVoiceSlotByHandleView(handle);
        } else {
            handle = findSpeechVoiceSlotByHandleView(handle);
        }
        if (handle != -1) {
            return gSpeechStreams[handle].slotState != 0;
        }
    }
    return 0;
}

u8 isSpeechStreamBusy(void) {
    return gSpeechActive && gSpeechStreams[0].slotState != 0;
}

void sndStreamMixParameter(s32, u8, u8, u8, u8);

s32 setVoiceMixByKey(s32 key, u8 vol, u8 pan, u8 span, u8 fxVol) {
    s32 slot;
    s32 streamId;

    if (gSpeechActive) {
        slot = findSpeechVoiceSlotByHandleView(key);
        if (slot != -1) {
            lockSpeechQueue();
            streamId = gSpeechStreams[slot].streamId;
            if (streamId != -1) {
                sndStreamMixParameter(streamId, vol, pan, span, fxVol);
            }
            gSpeechStreams[slot].pan = pan;
            gSpeechStreams[slot].span = span;
            gSpeechStreams[slot].vol = vol;
            unlockSpeechQueue();
            return 1;
        }
    }
    return 0;
}

void sndStreamFree(s32);

void serviceVoicePoolFrame(void) {
    s32 i;
    struct SpeechStream *v;
    OSTime now;
    f32 duration;

    if (!gSpeechActive) {
        return;
    }
    lockSpeechQueue();
    gSpeechServiceStartTime = osGetTime();
    for (i = 0; i < 1; i++) {
        if (gSpeechStreams[i].slotState == 0) {
            continue;
        }
        v = &gSpeechStreams[i];
        serviceStreamingVoice((u8 *)v);
        switch (gSpeechStreams[i].slotState) {
            case 1:
                if (gSpeechStreams[i].decodeState == 2) {
                    duration = ((f32)gSpeechStreams[i].framesLeft * 160.0f) / (f32)gSpeechStreams[i].sampleRate;
                    gSpeechStreams[i].samplesPlayed = 0;
                    gSpeechStreams[i].slotState = 2;
                    gSpeechStreams[i].duration = duration;
                    advanceVoiceStateToPlaying((u8 *)v);
                    v->streamId = sndStreamAlloc(gSpeechStreams[i].prio, (u16 *)gSpeechStreams[i].pcmBuffer,
                                                          gSpeechStreams[i].pcmBufferSamples, gSpeechStreams[i].sampleRate,
                                                          gSpeechStreams[i].vol, gSpeechStreams[i].pan,
                                                          gSpeechStreams[i].span, gSpeechStreams[i].fxVol,
                                                          (u8 (*)(u16 *, u32, u16 *, u32, s32))updateSpeechStreamCallback, i);
                    if (v->streamId == -1) {
                        stopSpeechStreamDecode((u8 *)v);
                        gSpeechStreams[i].slotState = 0;
                    }
                }
                break;
            case 2:
                if (gSpeechStreams[i].decodeState == 4) {
                    gSpeechStreams[i].slotState = 3;
                    gSpeechStreams[i].stopCountdown = 4;
                }
                break;
            case 3:
                if (gSpeechStreams[i].stopCountdown == 0) {
                    gSpeechStreams[i].slotState = 0;
                } else {
                    if (gSpeechStreams[i].stopCountdown == 2) {
                        sndStreamFree(gSpeechStreams[i].streamId);
                        gSpeechStreams[i].streamId = -1;
                    }
                    v->stopCountdown = gSpeechStreams[i].stopCountdown - 1;
                }
                break;
        }
    }
    now = osGetTime();
    gSpeechServiceEndTime = now;
    gSpeechServiceTime = now - gSpeechServiceStartTime;
    unlockSpeechQueue();
}

f32 getVoicePlaybackProgressByKey(s32 key, f32 *outDuration) {
    f32 progress;

    if (key != -1 && gSpeechActive) {
        key = findSpeechVoiceSlotByHandleView(key);
        if (key != -1) {
            lockSpeechQueue();
            if (gSpeechStreams[key].slotState == 2) {
                progress = (f32)gSpeechStreams[key].samplesPlayed / (f32)gSpeechStreams[key].sampleRate;
            } else {
                progress = 0.0f;
            }
            *outDuration = gSpeechStreams[key].duration;
            unlockSpeechQueue();
            return progress;
        }
    }
    return 0.0f;
}

u8 *getAssetRomAddress(s32);

s32 loadSpeechFile(s32 file, OSId id) {
    s32 *header;

    if (gSpeechActive) {
        if (speechSampleOffsets != NULL && speechSampleOffsetsAllocated) {
            rs_free(speechSampleOffsets);
        }
        if ((file & 0xF0000000) != 0x80000000) {
            speechFile = getAssetRomAddress(file);
            header = rs_malloc(4, 8);
            if (header != NULL) {
                setupAssetDma(id, NULL, (void *)file, 0, 4, header);
                rs64_swap32(header, 1);
                numSpeechSamples = *header;
                rs_free(header);
                speechSampleOffsets = rs_malloc(numSpeechSamples * 4, 0);
                if (speechSampleOffsets != NULL) {
                    setupAssetDma(id, NULL, (void *)file, 4, numSpeechSamples * 4, speechSampleOffsets);
                    rs64_swap32(speechSampleOffsets, numSpeechSamples);
                    speechSampleOffsetsAllocated = 1;
                    goto ok;
                }
            }
        } else {
            speechFile = (void *)file;
            speechSampleOffsets = (void *)(file + 4);
            numSpeechSamples = *(s32 *)file;
            speechSampleOffsetsAllocated = 0;
            goto ok;
        }
    }
    return 0;
ok:
    return 1;
}

static inline void createSpeechQueue(void) {
    osCreateMesgQueue(&gSpeechMutexQueue, gSpeechMutexMsg, 1);
}

void initSpeechStreams(void) {
    s32 i;

    speechSampleOffsets = NULL;
    for (i = 0; i < 1; i++) {
        initSpeechStream((struct SpeechStreamDecoder *)&gSpeechStreams[i], 0, 0, 0, 0);
        gSpeechStreams[i].slotState = 0;
    }
    createSpeechQueue();
    unlockSpeechQueue();
    gSpeechPcmBuffer = rs_malloc(sndStreamAllocLength(0x10E0), 0);
    registerSiCallback(serviceVoicePoolFrame);
    gSpeechActive = 1;
    gSpeechNextHandle = 0;
}

void waitForSpeechSlotsIdle(void) {
    s32 i;

    do {
        for (i = 0; i < 1; i++) {
            if (gSpeechStreams[i].slotState != 0) {
                break;
            }
        }
        if (i != 1) {
            osYieldThread();
        }
    } while (i != 1);
}

void shutdownSpeechStreams(void) {
    s32 i;
    s32 j;

    for (i = 0; i < 1; i++) {
        stopVoiceSlotSynced(i);
    }
    do {
        for (j = 0; j < 1; j++) {
            if (gSpeechStreams[j].slotState != 0) {
                break;
            }
        }
        if (j != 1) {
            osYieldThread();
        }
    } while (j != 1);
    gSpeechActive = 0;
    unregisterSiCallback(serviceVoicePoolFrame);
    if (speechSampleOffsets != NULL && speechSampleOffsetsAllocated) {
        rs_free(speechSampleOffsets);
    }
    rs_free(gSpeechPcmBuffer);
}


s32 updateSpeechStreamCallback(s32 buffer1 UNUSED, s32 samples1, s32 buffer2 UNUSED, s32 samples2, s32 slot) {
    s32 total;
    struct SpeechStream *stream;

    if (gSpeechActive) {
        stream = &gSpeechStreams[slot];
        total = samples1 + samples2;
        consumeVoiceSamples(stream, total);
        gSpeechStreams[slot].samplesPlayed += total;
    }
    return 0;
}

void synchronousDmaTransfer(u8 *, u8 *, s32);

void dmaVoiceSampleAndSignal(u8 *src, u8 *dst, s32 size, OSMesgQueue *queue) {
    synchronousDmaTransfer(src, dst, size);
    rs64_swap32(dst, (unsigned long)size >> 2);
    osSendMesg(queue, NULL, 1);
}

/*
 * The decoder half of a speech stream. 0x000-0x190 is the GSM decoder state (voice_decode.c; gsmNrp is libgsm's
 * nrp, reset to 40). bitRing (+0x1A0, 4 KB) receives the clip by DMA, 0x400 bytes at a time; the clip header
 * gives framesLeft and dmaWordsLeft. Offsets in bitRing are in bytes, the PCM ring counters in samples.
 * decodeState: 0 idle, 1 priming the PCM ring, 2 primed, 3 playing, 4 finished.
 */
struct SpeechStreamDecoder {
    u8 pad0000[0x166];
    u16 gsmNrp;
    u8 pad0168[0x28];
    s32 dmaRead;
    s32 srcAddr;
    s32 pcmRing;
    s32 pcmRingSamples;
    u8 pad01A0[0x1000];
    u16 framesLeft;
    u16 unk11A2;
    s32 dmaWordsLeft;
    s32 tailSamplesLeft;
    OSMesgQueue dmaQueue;
    OSMesg dmaMsg[1];
    s32 bitPos;
    s32 decodeByteOffset;
    s32 fetchByteOffset;
    s32 samplesConsumed;
    s32 samplesDecoded;
    u8 dmaPending;
    u8 decodeState;
    u8 decodeBudget;
};

void initSpeechStream(struct SpeechStreamDecoder *v, s32 srcAddr, s32 pcmRing, s32 pcmRingSamples, s32 dmaRead) {
    bzero(v, 0x190);
    v->dmaRead = dmaRead;
    v->gsmNrp = 0x28;
    v->srcAddr = srcAddr;
    v->pcmRing = pcmRing;
    v->pcmRingSamples = pcmRingSamples;
    v->tailSamplesLeft = 0;
    osCreateMesgQueue(&v->dmaQueue, v->dmaMsg, 1);
    if (srcAddr == 0 || dmaRead == 0) {
        v->decodeState = 0;
    } else {
        v->decodeState = 1;
    }
    v->dmaPending = 0;
    v->unk11A2 = 0;
    v->dmaWordsLeft = 0;
    v->framesLeft = 0;
    v->bitPos = 0;
    v->fetchByteOffset = 0;
    v->decodeByteOffset = 0;
    v->samplesDecoded = 0;
    v->samplesConsumed = 0;
    v->decodeBudget = 2;
}

struct SpeechStreamDecoderSvc {
    u8 pad0000[0x190];
    u32 dmaRead;
    u32 srcAddr;
    u32 pcmRing;
    u32 pcmRingSamples;
    u8 bitRing[0x1000];
    u16 framesLeft;
    u16 unk11A2;
    u32 dmaWordsLeft;
    u32 tailSamplesLeft;
    OSMesgQueue dmaQueue;
    OSMesg dmaMsg[1];
    u32 bitPos;
    u32 decodeByteOffset;
    u32 fetchByteOffset;
    u32 samplesConsumed;
    u32 samplesDecoded;
    u8 dmaPending;
    u8 decodeState;
    u8 decodeBudget;
};


void serviceStreamingVoice(u8 *streamBytes) {
    struct SpeechStreamDecoderSvc *v = (struct SpeechStreamDecoderSvc *)streamBytes;
    s32 budget = v->decodeBudget;
    s32 size;
    u16 count;

    if (v->dmaPending != 0) {
        if (osRecvMesg(&v->dmaQueue, NULL, OS_MESG_NOBLOCK) >= 0) {
            if (v->fetchByteOffset == 0) {
                v->bitPos = 0x60;
                v->framesLeft = (u16)(*(u32 *)&v->bitRing[4] >> 16);
                v->unk11A2 = *(u32 *)&v->bitRing[4];
                v->dmaWordsLeft = *(u32 *)&v->bitRing[8] & 0xFFFFFF;
            }
            v->fetchByteOffset += 0x400;
            if (v->dmaWordsLeft > 0x100) {
                v->dmaWordsLeft -= 0x100;
            } else {
                v->dmaWordsLeft = 0;
            }
            v->dmaPending = 0;
        }
        if (v->dmaPending != 0) {
            goto fill;
        }
    }
    if (v->decodeState == 1 || v->decodeState == 2 || v->decodeState == 3) {
        if (v->fetchByteOffset - v->decodeByteOffset <= 0xC00) {
            if (v->fetchByteOffset == 0) {
                size = 0x400;
            } else {
                size = 0x400;
                if (v->dmaWordsLeft <= 0x100) {
                    size = v->dmaWordsLeft * 4;
                }
            }
            if (size > 0) {
                v->dmaPending = 1;
                ((void (*)(u8 *, u8 *, s32, OSMesgQueue *))rs64_fn_ptr(v->dmaRead))(
                    (u8 *)(uintptr_t)(v->srcAddr + v->fetchByteOffset), &v->bitRing[v->fetchByteOffset & 0xFF8], size,
                    &v->dmaQueue);
            }
        }
    }
fill:
    while (v->samplesDecoded - v->samplesConsumed < v->pcmRingSamples - 0xA0) {
        if (v->decodeState != 1 && v->framesLeft == 0) {
            break;
        }
        if (!(v->fetchByteOffset != 0 && v->dmaWordsLeft == 0) && v->fetchByteOffset - v->decodeByteOffset <= 0x24) {
            break;
        }
        if (budget <= 0) {
            break;
        }
        decodeAndFillVoiceBlock((struct VoiceDecodeState *)v,
                                (u8 *)(uintptr_t)v->pcmRing + ((v->samplesDecoded % v->pcmRingSamples) >> 2) * 8);
        rs64_swap16((u8 *)(uintptr_t)v->pcmRing + ((v->samplesDecoded % v->pcmRingSamples) >> 2) * 8, 0xA0);
        count = v->framesLeft - 1;
        v->framesLeft = count;
        v->decodeByteOffset = (v->bitPos >> 3) & ~3;
        v->samplesDecoded += 0xA0;
        if (count == 0) {
            v->tailSamplesLeft = v->pcmRingSamples;
        }
        budget--;
    }
    if ((v->decodeState == 3 || v->decodeState == 4) && v->framesLeft == 0) {
        while (v->samplesDecoded - v->samplesConsumed < v->pcmRingSamples - 0xA0 && budget > 0) {
            bzero((u8 *)(uintptr_t)v->pcmRing + ((v->samplesDecoded % v->pcmRingSamples) >> 2) * 8, 0x140);
            budget--;
            v->samplesDecoded += 0xA0;
        }
    }
    if (v->decodeState == 1 && v->samplesDecoded - v->samplesConsumed >= v->pcmRingSamples - 0x140) {
        v->decodeState = 2;
    }
}

// The two copies through `queued` are needed for the match: they give the target's extra `move` instructions.
u32 consumeVoiceSamples(struct SpeechStream *stream, u32 count) {
    struct SpeechStreamDecoder *v = (struct SpeechStreamDecoder *)stream;
    u32 avail;
    u32 queued;

    if (v->decodeState != 3) {
        return 0;
    }
    if (v->tailSamplesLeft > 0) {
        v->tailSamplesLeft -= count;
        if (v->tailSamplesLeft <= 0) {
            v->decodeState = 4;
            v->tailSamplesLeft = 0;
        }
    }
    avail = v->samplesDecoded - v->samplesConsumed;
    queued = avail;
    if (count < queued) {
        avail = count;
    }
    v->samplesConsumed += avail;
    queued = avail;
    return queued;
}

void advanceVoiceStateToPlaying(u8 *stream) {
    if (((struct SpeechStreamDecoderSvc *)stream)->decodeState == 2) {
        ((struct SpeechStreamDecoderSvc *)stream)->decodeState = 3;
    }
}

void stopSpeechStreamDecode(u8 *stream) {
    ((struct SpeechStreamDecoderSvc *)stream)->decodeState = 4;
}

INCLUDE_ASM("asm/nonmatchings/main/voice_pool", fake_func_8009C2C8);
