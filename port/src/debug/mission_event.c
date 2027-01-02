#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mission_event.h"

int rs64_mission_event_parse(struct Rs64MissionEvent *e, const char *text) {
    char kind[8];
    int at = 0;
    int end = 0;

    memset(e, 0, sizeof(*e));
    if (sscanf(text, "%d:%7[a-z]:%n", &e->frame, kind, &at) != 2 || at == 0 || e->frame <= 0) {
        return 0;
    }
    text += at;
    if (strcmp(kind, "count") == 0 || strcmp(kind, "flag") == 0) {
        e->kind = kind[0] == 'c' ? RS64_EVENT_COUNT : RS64_EVENT_FLAG;
        return sscanf(text, "%d:%u%n", &e->index, &e->value, &end) == 2 && text[end] == '\0' && e->index > 0 &&
               e->index <= 0x80 && (e->kind == RS64_EVENT_COUNT || e->value <= 1);
    }
    if (strcmp(kind, "camera") == 0) {
        e->kind = RS64_EVENT_CAMERA;
        return sscanf(text, "%63s%n", e->name, &end) == 1 && text[end] == '\0';
    }
    if (strcmp(kind, "damage") == 0) {
        e->kind = RS64_EVENT_DAMAGE;
        return sscanf(text, "%63[^: ]:%u%n", e->name, &e->value, &end) == 2 && text[end] == '\0';
    }
    if (strcmp(kind, "hit") == 0) {
        e->kind = RS64_EVENT_HIT;
        return sscanf(text, "%63[^: ]:%63[^: ]:%u%n", e->name, e->part, &e->value, &end) == 3 && text[end] == '\0';
    }
    if (strcmp(kind, "near") == 0) {
        e->kind = RS64_EVENT_NEAR;
        return sscanf(text, "%63[^: ]:%f:%f:%f%n", e->name, &e->offset[0], &e->offset[1], &e->offset[2], &end) == 4 &&
               text[end] == '\0';
    }
    return 0;
}

int rs64_mission_events_parse(struct Rs64MissionEvent *events, const char *text) {
    char one[256];
    int count = 0;

    for (;;) {
        size_t length = strcspn(text, ";");

        if (count == RS64_MISSION_EVENTS || length >= sizeof(one)) {
            return 0;
        }
        memcpy(one, text, length);
        one[length] = '\0';
        if (!rs64_mission_event_parse(&events[count++], one)) {
            return 0;
        }
        if (text[length] == '\0') {
            return count;
        }
        text += length + 1;
    }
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
