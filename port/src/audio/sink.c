#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../os/os_internal.h"
#include "sink.h"
#include "wav.h"

#ifdef RS64_HAVE_SDL2
#include <SDL.h>
#endif

static pthread_mutex_t sink_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *wav_path;
static Rs64Wav *wav;
static unsigned wav_rate;
static unsigned long written;
static int use_sdl;
static int sink_paused;

#ifdef RS64_HAVE_SDL2
static SDL_AudioDeviceID device;
static unsigned device_rate;
static u8 pending[0x4000];
static u32 pending_size;
static u32 pending_rate;

static void hold(const u8 *bytes, u32 size, u32 rate) {
    u32 cap = rate * 4 / 5;
    if (cap > sizeof(pending)) {
        cap = sizeof(pending);
    }
    if (rate != pending_rate) {
        pending_size = 0;
        pending_rate = rate;
    }
    if (size > cap - pending_size) {
        size = cap - pending_size;
    }
    memcpy(pending + pending_size, bytes, size);
    pending_size += size;
}

static void sdl_play(const u8 *bytes, u32 size, u32 rate) {
    static unsigned char host[0x4000];
    u32 i;
    if (sink_paused) {
        hold(bytes, size, rate);
        return;
    }
    if (device == 0 || device_rate != rate) {
        SDL_AudioSpec want;
        SDL_AudioSpec got;
        if (device != 0) {
            SDL_CloseAudioDevice(device);
            device = 0;
        }
        SDL_zero(want);
        want.freq = (int)rate;
        want.format = AUDIO_S16LSB;
        want.channels = 2;
        want.samples = 512;
        device = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
        if (device == 0) {
            fprintf(stderr, "rs64: no audio device: %s\n", SDL_GetError());
            use_sdl = 0;
            return;
        }
        device_rate = rate;
        SDL_PauseAudioDevice(device, sink_paused);
    }
    if (size > sizeof(host)) {
        size = sizeof(host);
    }
    for (i = 0; i + 1 < size; i += 2) {
        host[i] = bytes[i + 1];
        host[i + 1] = bytes[i];
    }
    if (SDL_GetQueuedAudioSize(device) < rate * 4 / 5) {
        SDL_QueueAudio(device, host, size & ~1u);
    }
}
#endif

static void hear(const u8 *bytes, u32 size, u32 rate) {
    pthread_mutex_lock(&sink_lock);
    if (wav_path != NULL && (wav == NULL || wav_rate != rate)) {
        if (wav != NULL) {
            rs64_wav_close(wav);
        }
        wav = rs64_wav_open(wav_path, rate);
        wav_rate = rate;
        if (wav == NULL) {
            fprintf(stderr, "rs64: cannot write %s\n", wav_path);
            wav_path = NULL;
        }
    }
    if (wav != NULL) {
        rs64_wav_append_n64(wav, bytes, size);
        written += size;
    }
#ifdef RS64_HAVE_SDL2
    if (use_sdl) {
        sdl_play(bytes, size, rate);
    }
#endif
    pthread_mutex_unlock(&sink_lock);
}

void rs64_audio_sink_pause(int paused) {
    pthread_mutex_lock(&sink_lock);
    paused = paused != 0;
    if (paused == sink_paused) {
        pthread_mutex_unlock(&sink_lock);
        return;
    }
    sink_paused = paused;
#ifdef RS64_HAVE_SDL2
    if (device != 0) {
        SDL_PauseAudioDevice(device, sink_paused);
    }
    if (!paused && pending_size != 0) {
        u32 size = pending_size;
        pending_size = 0;
        if (use_sdl) {
            sdl_play(pending, size, pending_rate);
        }
    }
#endif
    pthread_mutex_unlock(&sink_lock);
}

int rs64_audio_sink_paused(void) {
    int paused;
    pthread_mutex_lock(&sink_lock);
    paused = sink_paused;
    pthread_mutex_unlock(&sink_lock);
    return paused;
}

unsigned long rs64_audio_sink_written(void) {
    unsigned long n;
    pthread_mutex_lock(&sink_lock);
    n = written;
    pthread_mutex_unlock(&sink_lock);
    return n;
}

int rs64_audio_sink_open(int kind, const char *dump_path) {
    pthread_mutex_lock(&sink_lock);
    wav_path = dump_path;
    use_sdl = 0;
#ifdef RS64_HAVE_SDL2
    if (kind == RS64_SINK_SDL) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
            use_sdl = 1;
        } else {
            fprintf(stderr, "rs64: no audio: %s\n", SDL_GetError());
        }
    }
#else
    if (kind == RS64_SINK_SDL) {
        fprintf(stderr, "rs64: built without SDL, audio is silent\n");
    }
#endif
    pthread_mutex_unlock(&sink_lock);
    rs64_ai_set_sink(hear);
    return 0;
}
