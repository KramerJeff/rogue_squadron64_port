#include <pthread.h>
#include <stddef.h>
#include <string.h>

#include "art.h"
#include "snapshot.h"

#define FADES_PER_SECOND 2.0f

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64BottomState current;
static float clock_seen;
static float pause_seen;
static int hud_hidden;
static float hud_shown;
static float logo_shown = 1.0f;

static void fades_restart(void) {
    clock_seen = 0.0f;
    pause_seen = 0.0f;
    hud_hidden = 0;
    hud_shown = 0.0f;
    logo_shown = 1.0f;
}

static float toward(float from, float to, float step) {
    if (from < to) {
        return from + step < to ? from + step : to;
    }
    return from - step > to ? from - step : to;
}

static void fades_step(Rs64BottomState *next) {
    float target = next->hud_opacity;
    float step;

    if (next->mission_time < clock_seen) {
        fades_restart();
    }
    step = next->mission_time - clock_seen;
    clock_seen = next->mission_time;
    if (next->pause_time > pause_seen) {
        step += next->pause_time - pause_seen;
    }
    pause_seen = next->pause_time;
    step *= FADES_PER_SECOND;
    if (next->paused) {
        target = hud_hidden ? 0.0f : 1.0f;
    } else {
        hud_hidden = next->hud_hidden;
    }
    hud_shown = toward(hud_shown, target, step);
    logo_shown = toward(logo_shown, next->cutscene ? 1.0f : 0.0f, step);
    next->hud_opacity = hud_shown;
    next->logo = logo_shown;
}

void rs64_bottom_capture(void *hud, void *radar) {
    static Rs64BottomState next;

    if (hud == NULL) {
        return;
    }
    memset(&next, 0, sizeof(next));
    rs64_bottom_read_game(hud, radar, &next);
    fades_step(&next);
    rs64_bottom_art_prepare_on_game_thread(next.image_ids, RS64_IMAGE_COUNT);
    next.art_version = rs64_bottom_art_version();
    pthread_mutex_lock(&lock);
    if (next.paused && current.in_mission) {
        if (!current.paused || current.exit_fade != next.exit_fade || current.hud_opacity != next.hud_opacity ||
            current.logo != next.logo) {
            current.paused = 1;
            current.exit_fade = next.exit_fade;
            current.hud_opacity = next.hud_opacity;
            current.logo = next.logo;
            current.sequence++;
        }
    } else if (memcmp(&next, &current, offsetof(Rs64BottomState, sequence)) != 0) {
        next.sequence = current.sequence + 1;
        current = next;
    }
    pthread_mutex_unlock(&lock);
}

void rs64_bottom_mission_ended(void) {
    rs64_bottom_art_reset();
    fades_restart();
    pthread_mutex_lock(&lock);
    {
        u32 sequence = current.sequence + 1;
        memset(&current, 0, sizeof(current));
        current.sequence = sequence;
    }
    pthread_mutex_unlock(&lock);
}

int rs64_bottom_latest(Rs64BottomState *out) {
    int sequence;

    pthread_mutex_lock(&lock);
    *out = current;
    sequence = (int)current.sequence;
    pthread_mutex_unlock(&lock);
    return sequence;
}
