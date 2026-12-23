#ifndef RS64_MISSION_STATE_H
#define RS64_MISSION_STATE_H

struct Rs64MissionState {
    unsigned seed;
    int objects;
    unsigned state;
    unsigned mesh;
};

struct Rs64MissionState rs64_mission_state_read(void);
void rs64_mission_state_install(void);

#endif
