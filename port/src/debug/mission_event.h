#ifndef RS64_MISSION_EVENT_H
#define RS64_MISSION_EVENT_H

struct Rs64MissionEvent {
    int frame;
    int index;
    unsigned value;
    char camera[64];
};

int rs64_mission_event_parse(struct Rs64MissionEvent *event, const char *text);
float rs64_aim_error(const float *from, const float *forward, const float *at);
void rs64_mission_event_install(void);

#endif
