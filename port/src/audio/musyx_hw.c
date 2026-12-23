#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/os_thread.h>
#include <PR/os_message.h>
#include <PR/os_ai.h>
#include <PR/os_cache.h>
#include <PR/os_time.h>
#include <PR/sptask.h>
#include <PR/mbi.h>
#include "musyx_voice.h"
#include "musyx_frame.h"
#include "musyx_hw.h"
#include "mixer.h"
#include "gsm.h"
#include "../rdram.h"

void *rs_malloc(u32 size, u16 flags);
void rs_free(void *ptr);
void rs_memset(void *dest, u8 value, u32 size);
void submitAudioTask(s32 task);
s32 submitDmaRequestBatch(void *reqs, s32 count, OSMesgQueue *mq);
s32 registerSiCallback(void (*callback)());
void unregisterSiCallback(void (*callback)(void));
u8 *getAssetRomAddress(s32 handle);
void recordFrameTimestamp(void);
u32 getTimeSinceLastFrame(void);
void yieldFromSpThread(void);
void s3dHandle(void);
void seqHandle(void);
void synthHandle(void);
void streamCorrectLoops(void);
void streamHandle(void);

extern OSMesgQueue gAudioTaskDoneMesgQueue;

extern s32 synthInfoNumSamples;
extern u8 gMusyXActiveFlag;
extern u8 synthInfoPbInfo[];

static const char mixer_version[0x14] = "N64 RSP mixer V1.0";
static const u16 stream_blocks_per_voice[8] = {3, 4, 8, 12, 16, 0, 0, 0};

static OSThread ai_thread;
static void *ai_stack;
static OSMesgQueue ai_queue;
static OSMesg ai_msgs[4];
static u8 ai_event_byte;
static u8 *ai_buffers[16];
static volatile u8 ai_index;

static u16 slot_count;
static u16 decode_count;
static u32 decode_size;
static OSMesgQueue decode_queue;
static OSMesg decode_msgs[1];
static s16 *echo_buffer;
static u32 echo_size;
static OSTask *asp_task;

static f32 frame_time_sum;
static f32 frame_time_count;
static f32 frame_time_average;
static u32 frame_time_last;
static u32 synth_time;
static u32 tasks_submitted;
static u32 audible_buffers;

static OSMesgQueue f5_mutex;
static OSMesg f5_mutex_msg;
static s32 irq_depth;

static RS64DecodeBlock *ring_entries;
static u8 *ring_buffers;
static u32 ring_unk9B8;
static RS64StreamBlock *stream_entries;
static u8 *stream_buffers;
static u16 stream_count;

static void (*cb_submit_audio)(s32);
static s32 (*cb_dma_batch)(void *, s32, OSMesgQueue *);
static s32 (*cb_register)(void (*)());
static void (*cb_unregister)(void (*)(void));
static u8 *(*cb_trans_addr)(s32);

void (*rs64_audio_init_hook)(void);

static void print_audio_stats(void) {
    fprintf(stderr, "audio: musyx active %u, %u voices, %u Hz, %d samples per frame, %u tasks, %u audible buffers, %u speech frames\n",
            gMusyXActiveFlag, rs64_synth.voiceCount, rs64_synth.frequency, synthInfoNumSamples, tasks_submitted,
            audible_buffers, rs64_gsm_frames());
}

void initFactor5Mutex(void) {
    osCreateMesgQueue(&f5_mutex, &f5_mutex_msg, 1);
    osSendMesg(&f5_mutex, NULL, OS_MESG_NOBLOCK);
}

void hwDisableIrq(void) {
    if (irq_depth == 0) {
        osRecvMesg(&f5_mutex, NULL, OS_MESG_BLOCK);
    }
    irq_depth++;
}

void hwEnableIrq(void) {
    if (irq_depth > 0) {
        irq_depth--;
        if (irq_depth == 0) {
            osSendMesg(&f5_mutex, NULL, OS_MESG_NOBLOCK);
        }
    }
}

void factor5QueueBlock(void) {
    osRecvMesg(&f5_mutex, NULL, OS_MESG_BLOCK);
}

void factor5QueueSignal(void) {
    osSendMesg(&f5_mutex, NULL, OS_MESG_NOBLOCK);
}

static void render_blocks(u16 *slot, u16 end, u16 *offset, u16 *blocks) {
    while (*blocks < rs64_synth.frameBlocks) {
        u16 index = *slot;
        (*slot)++;
        if (gMusyXActiveFlag != 0) {
            if (--rs64_synth.framesLeft == 0) {
                rs64_synth.framesLeft = rs64_synth.framesPerTick;
                seqHandle();
                synthHandle();
            }
        }
        musyxMixActiveVoices(ai_buffers[index], *offset, 0xC0);
        *offset += 0xC0;
        (*blocks)++;
        if (!(*slot < end)) {
            break;
        }
    }
}

static void submit_task(void) {
    RS64TaskBlock *block = rs64_synth.block;
    u16 count = rs64_synth.blockIndex;
    if (count == 0) {
        return;
    }
    asp_task->t.type = M_AUDTASK;
    asp_task->t.flags = 0;
    asp_task->t.ucode_boot = NULL;
    asp_task->t.ucode_boot_size = 0;
    asp_task->t.ucode = NULL;
    asp_task->t.ucode_size = 0x1000;
    asp_task->t.ucode_data = NULL;
    asp_task->t.ucode_data_size = 0x800;
    asp_task->t.data_ptr = (u64 *)block;
    asp_task->t.data_size = count;
    osWritebackDCache(block, count * RS64_TASK_BLOCK_SIZE);
    cb_submit_audio((s32)(uintptr_t)asp_task);
    tasks_submitted++;
    rs64_synth.taskRunning = 1;
}

static void wait_for_task(void) {
    if (rs64_synth.taskRunning != 0) {
        osRecvMesg(&gAudioTaskDoneMesgQueue, NULL, OS_MESG_BLOCK);
        yieldFromSpThread();
        rs64_synth.taskRunning = 0;
    }
}

static void musyxSynthFrame(void) {
    u32 start;
    u16 now;
    u32 elapsed;
    factor5QueueBlock();
    recordFrameTimestamp();
    start = (u32)osGetTime();
    now = ai_index != 0 ? (u16)(ai_index - 1) : 15;
    if (gMusyXActiveFlag != 0) {
        s3dHandle();
    }
    if (rs64_synth.lastAiSlot == 0xFFFF) {
        rs64_synth.lastAiSlot = now;
    } else {
        RS64DecodeBlock *d;
        if (rs64_synth.dmaBusy != 0) {
            osRecvMesg(&decode_queue, NULL, OS_MESG_BLOCK);
            rs64_synth.dmaBusy = 0;
            osYieldThread();
        }
        musyxBuildVoiceCommandList(rs64_synth.slots[rs64_synth.bufferIndex ^ 1],
                                   rs64_synth.slotCounts[rs64_synth.bufferIndex ^ 1]);
        rs64_synth.dmaJobCount = 0;
        rs64_synth.slotCounts[rs64_synth.bufferIndex] = 0;
        for (d = rs64_synth.decodeUsed; d != NULL; d = RS64_PTR(RS64DecodeBlock, d->next)) {
            if (d->framesLeft != 0) {
                d->framesLeft--;
            }
        }
        if (rs64_synth.lastAiSlot != now) {
            u16 slot;
            u16 offset = 0;
            u16 blocks = 0;
            u16 i;
            for (i = 0; i < rs64_synth.voiceCount; i++) {
                RS64MusyxVoice *v = &rs64_synth.voices[i];
                if (v->active != 0) {
                    v->playPos = v->unk10;
                    v->unk10 = musyx_position_word(v->position);
                }
            }
            if (rs64_synth.lastAiSlot < now) {
                slot = rs64_synth.lastAiSlot;
                render_blocks(&slot, now, &offset, &blocks);
            } else {
                slot = rs64_synth.lastAiSlot;
                if (slot < 16) {
                    render_blocks(&slot, 16, &offset, &blocks);
                }
                slot = 0;
                if (now != 0) {
                    render_blocks(&slot, now, &offset, &blocks);
                }
            }
            if (rs64_synth.dmaJobCount != 0) {
                rs64_synth.dmaBusy = 1;
                cb_dma_batch(rs64_synth.dmaJobs, rs64_synth.dmaJobCount, &decode_queue);
            }
            rs64_synth.lastAiSlot = slot;
            rs64_synth.blocksOwed -= blocks;
        }
        streamCorrectLoops();
        wait_for_task();
        submit_task();
        rs64_synth.bufferIndex ^= 1;
        if (gMusyXActiveFlag != 0) {
            streamHandle();
        }
    }
    elapsed = getTimeSinceLastFrame();
    frame_time_last = elapsed;
    frame_time_sum += (f32)(f64)elapsed;
    frame_time_count += 1.0f;
    frame_time_average = frame_time_sum / frame_time_count;
    synth_time = (u32)osGetTime() - start;
    factor5QueueSignal();
}

static int all_zero(const u8 *p, u32 n) {
    u32 i;
    for (i = 0; i < n; i++) {
        if (p[i] != 0) {
            return 0;
        }
    }
    return 1;
}

static void runAiAudioStreamPlaybackLoop(void *arg) {
    u8 *buf = rs_malloc(0x3000, 0x80);
    u8 quit = 0;
    int i;
    for (i = 0; i < 16; i++) {
        ai_buffers[i] = buf + i * 0x300;
    }
    rs_memset(ai_buffers[0], 0, 0x3000);
    osWritebackDCache(ai_buffers[0], 0x3000);
    ai_index = 0;
    osAiSetNextBuffer(ai_buffers[0], 0x300);
    while (!quit) {
        OSMesg msg;
        osRecvMesg(&ai_queue, &msg, OS_MESG_BLOCK);
        switch (*(u8 *)msg) {
        case 1:
            ai_index = (u8)((ai_index + 1) & 0xF);
            if (!all_zero(ai_buffers[ai_index], 0x300)) {
                audible_buffers++;
            }
            osAiSetNextBuffer(ai_buffers[ai_index], 0x300);
            break;
        case 0xFF:
            quit = 1;
            break;
        }
    }
}

static void configureEchoDelayLine(u8 *config) {
    u16 *config16 = (u16 *)config;
    RS64Echo *echo;
    u32 size;
    u32 i;
    if (echo_buffer == NULL) {
        return;
    }
    size = (((config16[0] * rs64_synth.frequency) / 1000) / 192) * 192 + 0xC0;
    echo = rs_malloc(sizeof(RS64Echo), 0);
    echo->buf = RS64_ADDR(echo_buffer);
    rs_memset(echo_buffer, 0, size * 2);
    osWritebackDCache(echo_buffer, size * 2);
    echo->size = size;
    echo->feedback = (u16)(config[0x1B] << 8);
    echo->taps = config[0x1A];
    for (i = 0; i < config[0x1A]; i++) {
        echo->delay[i] = ((config16[1 + i] * rs64_synth.frequency) / 1000 + 3) & 0xFFFC;
        echo->gain[i] = (u16)(config[0x12 + i] << 8);
    }
    if (config[0x1C] == 1) {
        for (i = 0; i < 4; i++) {
            echo->filter[i] = config16[0xF + i];
        }
    } else {
        echo->filter[0] = 0;
        echo->filter[1] = 0;
        echo->filter[2] = 0;
        echo->filter[3] = 0x7FFF;
    }
    osWritebackDCache(echo, sizeof(RS64Echo));
    hwDisableIrq();
    rs64_synth.echoPos = 0;
    rs64_synth.echo = echo;
    hwEnableIrq();
}

static void allocateSongChannelArray(u16 voices, u32 mixFrq) {
    f32 f;
    u16 i;
    rs64_synth.voiceCount = voices;
    rs64_synth.voices = rs_malloc(voices * sizeof(RS64MusyxVoice), 0);
    rs64_musyx_voices = rs64_synth.voices;
    rs64_synth.bufferIndex = 0;
    rs64_synth.slotCounts[0] = 0;
    rs64_synth.slotCounts[1] = 0;
    for (i = 0; i < rs64_synth.voiceCount; i++) {
        rs64_synth.voices[i].active = 0;
        rs64_synth.voices[i].stopped = 0;
        rs64_synth.voices[i].unk84 = 0xFF;
    }
    f = (f32)(f64)mixFrq;
    f = f / 50.0f;
    f = f / 192.0f;
    f = f * 1.2f;
    rs64_synth.frameBlocks = (u16)((s32)f + 1);
    rs64_synth.blocks[0] = rs_malloc(rs64_synth.frameBlocks * RS64_TASK_BLOCK_SIZE, 0);
    rs64_synth.blocks[1] = rs_malloc(rs64_synth.frameBlocks * RS64_TASK_BLOCK_SIZE, 0);
    slot_count = (u16)(rs64_synth.frameBlocks * (voices + 1));
    rs64_synth.slots[0] = rs_malloc(slot_count * sizeof(RS64RenderSlot), 0);
    rs64_synth.slots[1] = rs_malloc(slot_count * sizeof(RS64RenderSlot), 0);
    rs64_synth.renderState = rs_malloc(0x298, 0);
    rs_memset(rs64_synth.renderState, 0, 0x298);
    osWritebackDCache(rs64_synth.renderState, 0x298);
}

static void buildSongDecodeBufferRing(s32 count) {
    s32 i;
    ring_entries = rs_malloc(count * sizeof(RS64DecodeBlock), 0);
    ring_buffers = rs_malloc(count << 8, 0);
    osInvalDCache(ring_buffers, count << 8);
    rs64_synth.decodeUsed = NULL;
    rs64_synth.decodeFree = ring_entries;
    ring_entries[0].buf = RS64_ADDR(ring_buffers);
    ring_entries[0].prev = 0;
    for (i = 1; i < count; i++) {
        ring_entries[i].buf = RS64_ADDR(ring_buffers + i * RS64_DECODE_BLOCK_BYTES);
        ring_entries[i].prev = RS64_ADDR(&ring_entries[i - 1]);
        ring_entries[i - 1].next = RS64_ADDR(&ring_entries[i]);
    }
    ring_unk9B8 = 0;
    ring_entries[(i > 1 ? i : 1) - 1].next = 0;
}

static void initSampleStreamBlockCache(u16 count) {
    s32 i;
    stream_count = count;
    stream_buffers = rs_malloc(count * RS64_STREAM_BLOCK_BYTES, 0);
    osInvalDCache(stream_buffers, count * RS64_STREAM_BLOCK_BYTES);
    stream_entries = rs_malloc(count * sizeof(RS64StreamBlock), 0);
    rs64_synth.streamBack = NULL;
    rs64_synth.streamFront = NULL;
    rs64_synth.streamFree = stream_entries;
    stream_entries[0].prev = 0;
    stream_entries[0].buf = RS64_ADDR(stream_buffers);
    for (i = 1; i < count; i++) {
        stream_entries[i].buf = RS64_ADDR(stream_buffers + i * RS64_STREAM_BLOCK_BYTES);
        stream_entries[i - 1].next = RS64_ADDR(&stream_entries[i]);
        stream_entries[i].prev = RS64_ADDR(&stream_entries[i - 1]);
    }
    stream_entries[(i > 1 ? i : 1) - 1].next = 0;
}

static void setupSongRenderBuffers(u16 voices, u32 mixFrq, u8 mode) {
    f32 f;
    u16 k;
    u32 bytes;
    f = (f32)(f64)mixFrq;
    f = f / 50.0f;
    f = f * 1.2f;
    f = f / 192.0f;
    k = (u16)(s32)f;
    decode_count = (u16)(voices * (k + 1));
    bytes = decode_count * 0x310;
    f = (f32)(f64)bytes;
    f = f * 0.9f;
    decode_size = (((((u32)(s32)f) + 0x3F) >> 6) * 40 + 0xF) & 0xFFF0;
    rs64_synth.dmaJobs = rs_malloc(decode_count * 2 * sizeof(RS64DmaJob), 0);
    osCreateMesgQueue(&decode_queue, decode_msgs, 1);
    rs64_synth.dmaBusy = 0;
    buildSongDecodeBufferRing(decode_count);
    initSampleStreamBlockCache((u16)(stream_blocks_per_voice[mode] * voices));
}

static void initN64RspMixer(s32 *mixFrq, u16 voices, u16 echoMs, u8 mode) {
    f32 f;
    u32 frames;
    if (voices > 0x20) {
        voices = 0x20;
    }
    cb_submit_audio = submitAudioTask;
    cb_dma_batch = submitDmaRequestBatch;
    cb_register = registerSiCallback;
    cb_unregister = unregisterSiCallback;
    cb_trans_addr = getAssetRomAddress;
    if (asp_task == NULL) {
        asp_task = rs64_low_alloc(sizeof(OSTask));
        memset(asp_task, 0, sizeof(OSTask));
    }
    rs64_synth.taskRunning = 0;
    allocateSongChannelArray(voices, (u32)*mixFrq);
    setupSongRenderBuffers(voices, (u32)*mixFrq, mode);
    if (echoMs != 0) {
        rs64_synth.echo = NULL;
        echo_size = ((((u32)*mixFrq * echoMs) / 1000) / 192) * 192 + 0xC0;
        echo_buffer = rs_malloc(echo_size * 2, 0);
    } else {
        echo_buffer = NULL;
    }
    rs64_synth.lastAiSlot = 0xFFFF;
    cb_register(musyxSynthFrame);
    f = (f32)(f64)(u32)*mixFrq;
    f = f / 60.0f;
    f = f / 192.0f;
    f = f + 0.5f;
    frames = (u32)(s32)f;
    rs64_synth.framesLeft = frames;
    rs64_synth.framesPerTick = frames;
    synthInfoNumSamples = (s32)((frames * 2 + frames) << 6);
    synthInfoPbInfo[5] = 0x10;
    synthInfoPbInfo[4] = 1;
    memcpy(synthInfoPbInfo, mixFrq, 4);
    memcpy(synthInfoPbInfo + 0x106, mixer_version, 0x13);
}

static u8 mixer_mode(s32 flags) {
    if (flags & 0x10000) {
        return 2;
    }
    if (flags & 0x20000) {
        return 3;
    }
    if (flags & 0x40000) {
        return 4;
    }
    return (flags & 0x80000) == 0;
}

s32 initAudioSubsystem(s32 *mixFrq, u8 voices, u16 mixerParam, s32 flags) {
    const char *stats = getenv("RS64_AUDIO_STATS");
    if (stats != NULL && stats[0] == '1') {
        atexit(print_audio_stats);
    }
    rs64_mixer_install();
    if (rs64_audio_init_hook != NULL) {
        rs64_audio_init_hook();
    }
    initFactor5Mutex();
    ai_event_byte = 1;
    osCreateMesgQueue(&ai_queue, ai_msgs, 4);
    osSetEventMesg(OS_EVENT_AI, &ai_queue, (OSMesg)&ai_event_byte);
    rs64_synth.frequency = (u32)osAiSetFrequency((u32)*mixFrq);
    *mixFrq = (s32)rs64_synth.frequency;
    ai_stack = rs_malloc(0x400, 0x80);
    osCreateThread(&ai_thread, 0, runAiAudioStreamPlaybackLoop, NULL, (u8 *)ai_stack + 0x400, 0x7A);
    osStartThread(&ai_thread);
    initN64RspMixer(mixFrq, voices, mixerParam, mixer_mode(flags));
    return 0;
}

s32 reapplyAudioConfig(s32 *mixFrq, u8 voices, u16 mixerParam, s32 flags) {
    initFactor5Mutex();
    rs64_synth.frequency = (u32)osAiSetFrequency((u32)*mixFrq);
    *mixFrq = (s32)rs64_synth.frequency;
    initN64RspMixer(mixFrq, voices, mixerParam, mixer_mode(flags));
    return 0;
}

static void finish_last_frame(void) {
    factor5QueueBlock();
    if (rs64_synth.dmaBusy != 0) {
        osRecvMesg(&decode_queue, NULL, OS_MESG_BLOCK);
        rs64_synth.dmaBusy = 0;
    }
    wait_for_task();
    factor5QueueSignal();
}

static void stop_synth(void) {
    rs64_synth.blocksOwed = 0x10;
    while (rs64_synth.blocksOwed > 0) {
        osYieldThread();
    }
    cb_unregister(musyxSynthFrame);
    finish_last_frame();
    if (rs64_synth.echo != NULL) {
        rs64_synth.echo = NULL;
        rs_free(NULL);
    }
    if (echo_buffer != NULL) {
        rs_free(echo_buffer);
    }
    rs_free(rs64_synth.dmaJobs);
    rs_free(ring_buffers);
    rs_free(ring_entries);
}

void shutdownAudioEngine(void) {
    static u8 quit = 0xFF;
    if (gMusyXActiveFlag == 0) {
        return;
    }
    stop_synth();
    rs_free(stream_entries);
    rs_free(stream_buffers);
    rs_free(rs64_synth.blocks[0]);
    rs_free(rs64_synth.blocks[1]);
    rs_free(rs64_synth.voices);
    rs_free(rs64_synth.renderState);
    osSendMesg(&ai_queue, (OSMesg)&quit, OS_MESG_BLOCK);
    rs_free(ai_buffers[0]);
    rs_free(ai_stack);
}

void waitForMusyXAudioTaskDone(void) {
    if (gMusyXActiveFlag == 0) {
        return;
    }
    stop_synth();
    rs_free(rs64_synth.blocks[0]);
    rs_free(rs64_synth.blocks[1]);
    rs_free(rs64_synth.voices);
    rs_free(rs64_synth.renderState);
}

void setEchoConfig(void *config) {
    configureEchoDelayLine(config);
}

void freeAudioScratchBuffer(void) {
    if (rs64_synth.echo != NULL) {
        rs64_synth.echo = NULL;
        rs_free(NULL);
    }
}

u8 *hwTransAddr(u8 *addr) {
    uintptr_t a = (uintptr_t)addr;
    u32 top = (u32)a & 0xFF000000u;
    if ((a >> 32) == 0 && top != 0x80000000u && top != 0xB0000000u) {
        return cb_trans_addr((s32)a);
    }
    return addr;
}

void rs64_musyx_buffers(RS64MusyxBuffers *out) {
    out->ring = ring_buffers;
    out->ring_count = decode_count;
    out->stream = stream_buffers;
    out->stream_count = stream_count;
    out->ai = ai_buffers;
}
