#include "main/voice_pool.c"
#include "main/voice_decode.c"

#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>

#define CLIP_FRAMES 40
#define CLIP_WORDS 0x400

#include "rs64_test.h"

unsigned int rs64_gsm_frames(void);
static u32 clip[CLIP_WORDS];
static u8 pool[0x8000] __attribute__((aligned(16)));
static u32 pool_used;
static u32 offsets[1];
static u16 *alloc_buffer;
static u32 alloc_size;
static u32 alloc_rate;
static int alloc_calls;
static int yields;
static int frees;

void *rs_malloc(u32 size, u16 flags) {
    void *p = pool + pool_used;
    (void)flags;
    pool_used += (size + 15) & ~15u;
    return p;
}

void rs_free(void *p) {
    (void)p;
}

void bzero(void *p, int n) {
    __builtin_memset(p, 0, (size_t)n);
}

void osCreateMesgQueue(OSMesgQueue *q, OSMesg *msg, s32 count) {
    q->mtqueue = NULL;
    q->fullqueue = NULL;
    q->validCount = 0;
    q->first = 0;
    q->msgCount = count;
    q->msg = msg;
}

s32 osSendMesg(OSMesgQueue *q, OSMesg m, s32 flag) {
    (void)flag;
    if (q->validCount >= q->msgCount) {
        return -1;
    }
    q->msg[(q->first + q->validCount) % q->msgCount] = m;
    q->validCount++;
    return 0;
}

s32 osRecvMesg(OSMesgQueue *q, OSMesg *m, s32 flag) {
    (void)flag;
    if (q->validCount == 0) {
        return -1;
    }
    if (m != NULL) {
        *m = q->msg[q->first];
    }
    q->first = (q->first + 1) % q->msgCount;
    q->validCount--;
    return 0;
}

OSTime osGetTime(void) {
    return 0;
}

s32 sndStreamAllocLength(s32 num) {
    return (num + 4) * 2;
}

s32 registerSiCallback(void (*fn)(void)) {
    (void)fn;
    return 0;
}

void synchronousDmaTransfer(u8 *src, u8 *dst, s32 size) {
    __builtin_memcpy(dst, (u8 *)(uintptr_t)(u32)(uintptr_t)src, (size_t)size);
}

s32 sndStreamAlloc(u8 prio, u16 *buffer, u32 size, u32 frq, u8 vol, u8 pan, u8 span, u8 fxVol,
                   u8 (*update)(u16 *, u32, u16 *, u32, s32), s32 user) {
    (void)prio, (void)vol, (void)pan, (void)span, (void)fxVol, (void)update, (void)user;
    alloc_buffer = buffer;
    alloc_size = size;
    alloc_rate = frq;
    alloc_calls++;
    return 3;
}

void sndStreamFree(s32 id) {
    (void)id;
    frees++;
}

void unregisterSiCallback(void (*fn)(void)) {
    (void)fn;
}

void osYieldThread(void) {
    yields++;
    serviceVoicePoolFrame();
}

static void spun(int sig) {
    static const char msg[] = "FAIL shutdownSpeechStreams spins without an OS call while a voice stops\n";
    (void)sig;
    if (write(2, msg, sizeof(msg) - 1) < 0) {
    }
    _exit(1);
}

static u32 rnd(void) {
    static u32 s = 0x12345678u;
    s = s * 1664525u + 1013904223u;
    return s;
}

static void make_clip(void) {
    u32 i;
    clip[0] = 0;
    clip[1] = (u32)CLIP_FRAMES << 16;
    clip[2] = CLIP_WORDS;
    for (i = 3; i < CLIP_WORDS; i++) {
        clip[i] = rnd();
    }
    clip[3] = (clip[3] & ~0xFFu) | (0x7Fu << 1);
    rs64_swap32(clip, CLIP_WORDS);
}

static void decode_reference(s16 *out) {
    static struct SpeechStream ref;
    struct SpeechStreamDecoderSvc *r = (struct SpeechStreamDecoderSvc *)&ref;
    __builtin_memset(&ref, 0, sizeof(ref));
    initSpeechStream((struct SpeechStreamDecoder *)&ref, 1, 1, 0x500, 1);
    __builtin_memcpy(r->bitRing, clip, sizeof(clip));
    rs64_swap32(r->bitRing, CLIP_WORDS);
    r->bitPos = 0x60;
    decodeAndFillVoiceBlock((struct VoiceDecodeState *)&ref, (u8 *)out);
}

TEST(check_layout) {
    check(offsetof(struct SpeechStream, framesLeft) == offsetof(struct SpeechStreamDecoderSvc, framesLeft),
          "SpeechStream.framesLeft lines up with the decoder");
    check(offsetof(struct SpeechStream, decodeState) == offsetof(struct SpeechStreamDecoderSvc, decodeState),
          "SpeechStream.decodeState lines up with the decoder");
    check(offsetof(struct SpeechStreamDecoder, decodeState) == offsetof(struct SpeechStreamDecoderSvc, decodeState),
          "both decoder views put decodeState in one place");
    check(offsetof(struct SpeechStreamDecoder, bitPos) == offsetof(struct SpeechStreamDecoderSvc, bitPos),
          "both decoder views put bitPos in one place");
    check(offsetof(VoiceDecodeState, pos) == offsetof(struct SpeechStreamDecoderSvc, bitPos),
          "the GSM bit reader reads the decoder's bitPos");
    check(offsetof(VoiceDecodeState, buf) == offsetof(struct SpeechStreamDecoderSvc, bitRing),
          "the GSM bit reader reads the decoder's bit ring");
    check(offsetof(struct SpeechStream, mesgQueue) >= sizeof(struct SpeechStreamDecoderSvc),
          "the slot fields start after the decoder");
}

TEST(check_playback) {
    struct SpeechStreamDecoderSvc *v = (struct SpeechStreamDecoderSvc *)&gSpeechStreams[0];
    static s16 want[160];
    s32 handle;
    int i;
    int nonzero = 0;
    int same = 1;

    make_clip();
    decode_reference(want);
    initSpeechStreams();
    speechFile = (void *)(uintptr_t)(u32)(uintptr_t)clip;
    offsets[0] = 1u << 24;
    speechSampleOffsets = offsets;
    numSpeechSamples = 1;
    handle = allocAndConfigureNewVoice(0, 0, 0x40, 0x7F, 0x40, 0, 0);
    check(handle != -1, "a speech voice is allocated");
    check(v->dmaRead == rs64_fn_handle(dmaVoiceSampleAndSignal), "the DMA routine is kept as a function handle");
    for (i = 0; i < 64 && alloc_calls == 0; i++) {
        serviceVoicePoolFrame();
    }
    check(alloc_calls == 1, "the primed speech stream starts a MusyX stream");
    check(alloc_rate == 0x3E80, "the stream plays at 16 kHz");
    check(gSpeechStreams[0].slotState == 2, "the speech slot is playing");
    check(gSpeechStreams[0].decodeState == 3, "the decoder is playing");
    if (alloc_buffer == NULL) {
        return;
    }
    for (i = 0; i < 160; i++) {
        u8 *b = (u8 *)&alloc_buffer[i];
        s16 be = (s16)((b[0] << 8) | b[1]);
        if (want[i] != 0) {
            nonzero++;
        }
        if (be != want[i]) {
            same = 0;
        }
    }
    check(nonzero > 0, "the reference frame is not silent");
    check(rs64_gsm_frames() >= 26, "the GSM decoder counts the frames it decoded");
    check(same, "the stream buffer holds the decoded frame in N64 byte order");
}

TEST(check_shutdown_lets_the_retrace_stop_the_voice) {
    check(gSpeechStreams[0].slotState == 2, "a voice plays before the shutdown");
    signal(SIGALRM, spun);
    alarm(5);
    shutdownSpeechStreams();
    alarm(0);
    check(gSpeechStreams[0].slotState == 0, "the shutdown waits until the voice stops");
    check(yields >= 4, "the shutdown yields while the voice counts down");
    check(frees == 1, "the voice's stream is freed once");
}
