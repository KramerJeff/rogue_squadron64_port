#include <pthread.h>
#include <stddef.h>
#include <string.h>

#include "art.h"
#include "snapshot.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64BottomState current;

void rs64_bottom_capture(void *hud, void *radar) {
    static Rs64BottomState next;

    if (hud == NULL) {
        return;
    }
    memset(&next, 0, sizeof(next));
    rs64_bottom_read_game(hud, radar, &next);
    rs64_bottom_art_prepare_on_game_thread(next.image_ids, RS64_IMAGE_COUNT);
    next.art_version = rs64_bottom_art_version();
    pthread_mutex_lock(&lock);
    if (next.paused && current.in_mission) {
        if (!current.paused || current.exit_fade != next.exit_fade) {
            current.paused = 1;
            current.exit_fade = next.exit_fade;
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
