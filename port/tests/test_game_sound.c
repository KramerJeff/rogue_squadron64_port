#include "main/song_sequencer.c"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "main/streamed_voices_3d_audio.h"
#include "factor5_list.h"
#include "dat.h"

#include "rs64_test.h"

static s32 ctrlCalls;
static u8 ctrlSeq[4];
static u8 ctrlValue[4];
static u8 ctrlId[4];

void inpSetMidiCtrl(u8 ctrl, u8 midi, u8 seq, u8 value) {
    if (ctrlCalls < 4) {
        ctrlId[ctrlCalls] = ctrl;
        ctrlSeq[ctrlCalls] = seq;
        ctrlValue[ctrlCalls] = value;
    }
    ctrlCalls++;
}

u8 enqueueSpeechClip(u32 clip, u8 vol);

extern s16 gSpeechRingIndex;
extern s32 gSpeechVoiceHandles[8];
void stopNewestSpeechSlot(void);
static s32 stopped[4];
static int stopCount;
u8 gMusyXActiveFlag;

void hwDisableIrq(void) {
}

void hwEnableIrq(void) {
}

u8 isVoiceHandleActive(s32 handle) {
    return handle >= 100;
}

s32 stopVoiceByHandle(s32 handle) {
    if (stopCount < 4) {
        stopped[stopCount] = handle;
    }
    stopCount++;
    return 0;
}

s32 allocAndConfigureNewVoice(u32 sample, u32 rate, u8 prio, u8 vol, u8 pan, u8 span, u8 fxVol) {
    return 7;
}

void rs64t_music_zone_fields(const u8 *item, u32 *out);

int rs64t_music_zone_box(u32 *item, u32 *list, u32 *file, f32 *box, void **frame);

void rs64t_song_cues_view(size_t *o);

static u32 sampleWords[7];
static int ramVoice = -1;
s32 synthInfoMixFrq = 22050;

s32 voiceBlock(u8 prio) {
    return 5;
}

void musyxInitVoiceFromSample(s32 voice, void *sample, u8 flags) {
    __builtin_memcpy(sampleWords, sample, sizeof(sampleWords));
}

void musyxSetVoicePitchBend(s32 voice, u16 bend) {
}

void setVoiceModulationParams(s32 voice, s32 vol, s32 pan, s32 span, s32 fxVol) {
}

void musyxTriggerVoiceAttack(s32 voice) {
}

void rs64_musyx_voice_in_ram(s32 voice) {
    ramVoice = voice;
}

static u8 streamUpdate(u16 *a, u32 na, u16 *b, u32 nb, s32 user) {
    return 0;
}

static u8 fxVolume;
static u8 fxPan;
static u8 fxSurround;
static u16 fxDoppler;

s32 synthFXVolume(u32 vid, u8 value) {
    fxVolume = value;
    return 0;
}

s32 synthFXPanning(s32 vid, u8 value) {
    fxPan = value;
    return 0;
}

s32 synthFXSurroundPanning(s32 vid, u8 value) {
    fxSurround = value;
    return 0;
}

s32 synthFXDoppler(u32 vid, u16 value) {
    fxDoppler = value;
    return 0;
}

void SetFXParameters(struct SndEmitter *em, f32 vol, f32 xPan, f32 yPan, f32 zPan, f32 doppler);

struct FxCase {
    f32 vol, xPan, zPan, doppler;
    u8 wantVolume, wantPan, wantSurround;
    u16 wantDoppler;
};

TEST(fx_parameters_convert_like_trunc_w_s) {
    static const struct FxCase cases[] = {
        {0.5f, 0.0f, 0.0f, 1.0f, 63, 64, 64, 8192},
        {1.0f, 1.0f, -1.0f, 2.0f, 127, 127, 127, 0x3FFF},
        {-0.004f, -1.0f, 1.0f, -0.00001f, 0, 0, 0, 0},
        {-1.0f, -1.5f, 2.5f, -0.5f, 127, 127, 127, 0x3FFF},
        {-2.0f, -5.0f, 5.0f, 1.5f, 2, 0, 0, 12288},
        {3.0f, 3.0f, -3.0f, 300000.0f, 125, 0, 0, 0x3FFF},
        {25165824.0f, 0.0f, 0.0f, 1e6f, 0, 64, 64, 0x3FFF},
        {__builtin_nanf(""), __builtin_nanf(""), __builtin_nanf(""), __builtin_nanf(""), 127, 127, 127, 0x3FFF},
        {__builtin_inff(), -__builtin_inff(), __builtin_inff(), -__builtin_inff(), 127, 127, 127, 0x3FFF},
        {1e30f, -1e30f, 1e30f, -1e30f, 127, 127, 127, 0x3FFF},
    };
    struct SndEmitter em;
    unsigned i;
    __builtin_memset(&em, 0, sizeof(em));
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SetFXParameters(&em, cases[i].vol, cases[i].xPan, 0.0f, cases[i].zPan, cases[i].doppler);
        if (fxVolume != cases[i].wantVolume || fxPan != cases[i].wantPan || fxSurround != cases[i].wantSurround
            || fxDoppler != cases[i].wantDoppler) {
            fprintf(stderr, "case %u: got %u %u %u %u\n", i, fxVolume, fxPan, fxSurround, fxDoppler);
        }
        check(fxVolume == cases[i].wantVolume, "fx volume converts like trunc.w.s");
        check(fxPan == cases[i].wantPan, "fx panning converts like trunc.w.s");
        check(fxSurround == cases[i].wantSurround, "fx surround panning converts like trunc.w.s");
        check(fxDoppler == cases[i].wantDoppler, "fx doppler converts like trunc.w.s");
    }
    em.flags = 0x100000;
    em.fade = 0.5f;
    SetFXParameters(&em, -4.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    check(fxVolume == 2, "faded fx volume converts like trunc.w.s");
}

TEST(music_zone_reads_its_song_words) {
    static u32 item[0x30];
    static const u32 want[8] = {2, 3, 4, 5, 6, 7, 8, 9};
    u32 got[8];
    int i;
    item[0x3C / 4] = 2;
    item[0x40 / 4] = 3;
    item[0x44 / 4] = 4;
    item[0x48 / 4] = 5;
    item[0x74 / 4] = 6;
    item[0x94 / 4] = 7;
    item[0x98 / 4] = 8;
    item[0x9C / 4] = 9;
    rs64t_music_zone_fields((const u8 *)item, got);
    for (i = 0; i < 8; i++) {
        check(got[i] == want[i], "music zone field from its converted word");
    }
}

TEST(music_zone_box_is_its_listed_reference) {
    static u32 item[0x30];
    static u32 ref[0x10];
    static u32 other[0x10];
    static u32 file[0x20];
    static u32 list[2];
    f32 box[4];
    f32 v;
    void *frame;
    int framed;
    v = 1.0f; __builtin_memcpy(&ref[0x10 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&ref[0x18 / 4], &v, 4);
    v = 3.0f; __builtin_memcpy(&ref[0x28 / 4], &v, 4);
    v = 4.0f; __builtin_memcpy(&ref[0x30 / 4], &v, 4);
    list[0] = (u32)(uintptr_t)other;
    list[1] = (u32)(uintptr_t)ref;
    item[0xA4 / 4] = 1;
    item[0xA8 / 4] = 8;
    item[0xAC / 4] = 0x00060001;
    framed = rs64t_music_zone_box(item, list, file, box, &frame);
    check(box[0] == 1.0f && box[1] == 2.0f, "music zone box corner is the referenced item's");
    check(box[2] == 4.0f && box[3] == 6.0f, "music zone box far corner adds the referenced size");
    check(framed, "music zone frame is its position");
}

TEST(scene_songs_read_the_dat_header_by_name) {
    size_t o[3];
    rs64t_song_cues_view(o);
    check(o[0] == offsetof(struct dat_file_header, type6_count), "scene song item count is the type-6 count");
    check(o[1] == offsetof(struct dat_file_header, type6_ptrs) && o[2] == 4, "scene song items are the type-6 list word");
}

TEST(modulation_lane_sends_the_sequence_and_low_bits) {
    static u8 lane[] = {0x05, 0x03, 0x80, 0x00};
    gCurrentSong = calloc(1, sizeof(*gCurrentSong));
    gCurrentSong->pattern[0].modulationAddr = lane;
    gCurrentSong->pattern[0].modulationTime = 0;
    gCurrentSong->pattern[0].timeHigh = 100;
    gCurrentSong->pattern[0].modulationValue = 0x100;
    gCurrentSong->pattern[0].midi = 4;
    curSeqId = 2;
    ctrlCalls = 0;
    stepSongModulationLanes();
    check(ctrlCalls == 2, "two controller messages");
    check(ctrlId[0] == 0x01 && ctrlValue[0] == 2, "modulation high bits");
    check(ctrlId[1] == 0x21 && ctrlValue[1] == 3, "modulation low bits are the value's low byte");
    check(ctrlSeq[0] == 2 && ctrlSeq[1] == 2, "messages name the current sequence");
}

TEST(speech_clip_handle_is_the_ring_slot) {
    gSpeechRingIndex = 2;
    check(enqueueSpeechClip(0, 0x40) == 4, "speech handle is ring slot + 1");
}

TEST(speech_stops_the_voice_in_its_ring_slot) {
    int i;
    for (i = 0; i < 8; i++) {
        gSpeechVoiceHandles[i] = 100 + i;
    }
    gSpeechRingIndex = 3;
    stopCount = 0;
    stopNewestSpeechSlot();
    check(stopCount == 1 && stopped[0] == 103, "the newest slot stops its own voice");
    gSpeechRingIndex = 4;
    stopCount = 0;
    enqueueSpeechClip(0, 0x40);
    check(stopCount == 1 && stopped[0] == 105, "a new clip stops the voice in the next ring slot");
}

TEST(emitter_voice_id_reads_the_emitter) {
    struct SndEmitter em;
    __builtin_memset(&em, 0, sizeof(em));
    em.flags = 0x10000;
    em.vid = 0x1234;
    gMusyXActiveFlag = 1;
    check(sndEmitterVoiceID((struct SndEmitterVoiceView *)&em) == 0x1234, "emitter voice id");
}

TEST(stream_sample_is_a_ram_word_address) {
    static u16 buffer[64];
    gMusyXActiveFlag = 1;
    check(sndStreamAlloc(0x40, buffer, 64, 16000, 0x7F, 0x40, 0, 0, streamUpdate, 0) == 5, "stream voice");
    check(sampleWords[0] == (16000 | 0x400000), "stream sample info word");
    check(sampleWords[1] == (u32)(uintptr_t)buffer, "stream sample address is the buffer's 32-bit address");
    check(sampleWords[2] == 0 && sampleWords[3] == 64 && sampleWords[5] == 64, "stream sample offset and lengths");
    check(ramVoice == 5, "the stream voice reads its samples from RAM");
}
