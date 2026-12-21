#include <SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "PR/ultratypes.h"

#include "../src/audio/sink.h"

#define RATE 8000
#define SIZE 0x1800
#define DEVICE 2

static void (*sink)(const u8 *bytes, u32 size, u32 rate);
static u8 samples[SIZE];
static int done;

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

void rs64_ai_set_sink(void (*s)(const u8 *bytes, u32 size, u32 rate)) {
    sink = s;
}

static void sleep_ms(int ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

static void *ai_while_android_holds_the_mixer(void *unused) {
    sink(samples, SIZE, RATE);
    rs64_audio_sink_pause(1);
    __atomic_store_n(&done, 1, __ATOMIC_SEQ_CST);
    return NULL;
}

TEST(pause_queues_sound_without_waiting_for_the_mixer) {
    pthread_t t;
    Uint32 before;
    Uint32 after;
    int i;

    memset(samples, 0x11, sizeof(samples));
    sink(samples, SIZE, RATE);
    check(SDL_GetAudioDeviceStatus(DEVICE) == SDL_AUDIO_PLAYING, "the sink opened and started a device");
    rs64_audio_sink_pause(1);
    check(SDL_GetAudioDeviceStatus(DEVICE) == SDL_AUDIO_PAUSED, "a pause pauses the device");
    SDL_LockAudioDevice(DEVICE);
    pthread_create(&t, NULL, ai_while_android_holds_the_mixer, NULL);
    pthread_detach(t);
    for (i = 0; i < 100 && !__atomic_load_n(&done, __ATOMIC_SEQ_CST); i++) {
        sleep_ms(10);
    }
    check(__atomic_load_n(&done, __ATOMIC_SEQ_CST),
          "sound from the game and a second pause do not wait for the mixer SDL holds while the app is paused");
    SDL_UnlockAudioDevice(DEVICE);
    if (failures != 0) {
        fflush(stderr);
        _exit(1);
    }
    before = SDL_GetQueuedAudioSize(DEVICE);
    rs64_audio_sink_pause(0);
    SDL_PauseAudioDevice(DEVICE, 1);
    after = SDL_GetQueuedAudioSize(DEVICE);
    check(after > before, "the sound heard while paused is queued at the resume");
}

int main(void) {
    setenv("SDL_AUDIODRIVER", "dummy", 1);
    rs64_audio_sink_open(RS64_SINK_SDL, NULL);
    if (sink == NULL || SDL_WasInit(SDL_INIT_AUDIO) == 0) {
        printf("SKIP: no SDL audio\n");
        return 77;
    }
    return rs64_test_run();
}
