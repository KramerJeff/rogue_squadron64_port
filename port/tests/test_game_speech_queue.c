#include "main/speech_playback.c"

#include "rs64_test.h"

#define STOPPING_TICKS 3
#define FIRST_LINE 5
#define SECOND_LINE 6

struct GameSettings gGameSettings;
s32 gDataManifestSlot;
OSId gMainLoopWorkerId;

static int busy;
static int stopping;
static s32 playing;
static s32 next_handle;
static int started;
static u32 last_sample;
static u32 shown_handle;
static int shown;

u8 isSpeechStreamBusy(void) {
    return busy;
}

s32 allocAndConfigureNewVoice(u32 sample, u32 rate UNUSED, u8 prio UNUSED, u8 vol UNUSED, u8 pan UNUSED,
                              u8 span UNUSED, u8 fxVol UNUSED) {
    if (busy) {
        return -1;
    }
    busy = 1;
    started++;
    last_sample = sample;
    playing = ++next_handle;
    return playing;
}

u8 isVoiceHandleActive(s32 handle) {
    return busy && handle == playing;
}

s32 stopVoiceByHandle(s32 handle) {
    if (busy && handle == playing) {
        stopping = STOPPING_TICKS;
    }
    return 1;
}

void setActiveVoiceLine(u16 text UNUSED, u32 handle) {
    shown++;
    shown_handle = handle;
}

void sndPauseVolume(u8 volume UNUSED, u16 time UNUSED, u8 group UNUSED) {
}

static void tick(void) {
    tickSpeechSubsystem(1.0f / 30.0f);
    if (stopping > 0 && --stopping == 0) {
        busy = 0;
    }
}

static void silence(void) {
    clearSpeechHandlesInline();
    resetSpeechStateInline();
    gSpeechEffectiveVolume = 1.0f;
    gSpeechMusicDucked = 0;
    busy = stopping = started = shown = 0;
}

TEST(a_line_that_cuts_off_another_is_played) {
    int i;

    silence();
    playSpeechClip(FIRST_LINE, 0x7F, 0.0f, 1);
    tick();
    check(started == 1 && shown == 1, "the first line plays");
    playSpeechClip(SECOND_LINE, 0x7F, 0.0f, 0x11);
    tick();
    check(started == 1 && shown == 1, "the second line waits while the first one stops");
    for (i = 0; i < 10; i++) {
        tick();
    }
    checkf(started == 2, "%d lines started, want 2", started);
    check(last_sample == voiceIdtoTextIdMap[SECOND_LINE], "the second line is the one played");
    check(shown == 2 && shown_handle == (u32)playing, "its subtitle follows its own voice");
}

TEST(a_line_that_cannot_play_does_not_hold_up_the_queue) {
    silence();
    playSpeechClip(0x2F4 - 1, 0x7F, 0.0f, 1);
    gSpeechClipQueue[0].clip = 0x2F4;
    tick();
    check(started == 0 && shown == 0, "no voice and no subtitle");
    check(gSpeechClipQueueFree == 16, "the line leaves the queue");
}
