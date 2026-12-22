#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mission_event.h"

int rs64_mission_event_parse(struct Rs64MissionEvent *event, const char *text) {
    int end = 0;

    memset(event, 0, sizeof(*event));
    if (sscanf(text, "%d:count:%d:%u%n", &event->frame, &event->index, &event->value, &end) == 3 && text[end] == '\0') {
        return event->frame > 0 && event->index > 0 && event->index <= 0x80;
    }
    event->index = 0;
    end = 0;
    if (sscanf(text, "%d:camera:%63s%n", &event->frame, event->camera, &end) == 2 && text[end] == '\0') {
        return event->frame > 0;
    }
    return 0;
}

float rs64_aim_error(const float *from, const float *forward, const float *at) {
    float to[3];
    float cosine;
    int i;

    for (i = 0; i < 3; i++) {
        to[i] = at[i] - from[i];
    }
    cosine = (to[0] * forward[0] + to[1] * forward[1] + to[2] * forward[2]) /
             (sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) *
              sqrtf(forward[0] * forward[0] + forward[1] * forward[1] + forward[2] * forward[2]));
    return acosf(fminf(fmaxf(cosine, -1.0f), 1.0f)) * 57.29578f;
}
