#ifndef RS64_MISSION_EVENT_H
#define RS64_MISSION_EVENT_H

#define RS64_MISSION_EVENTS 8

enum { RS64_EVENT_COUNT, RS64_EVENT_FLAG, RS64_EVENT_CAMERA, RS64_EVENT_DAMAGE, RS64_EVENT_HIT, RS64_EVENT_NEAR };

struct Rs64MissionEvent {
    int kind;
    int frame;
    int index;
    unsigned value;
    char name[64];
    char part[64];
    float offset[3];
};

int rs64_mission_event_parse(struct Rs64MissionEvent *event, const char *text);
int rs64_mission_events_parse(struct Rs64MissionEvent *events, const char *text);
float rs64_aim_error(const float *from, const float *forward, const float *at);
void rs64_mission_event_install(void);

#endif
