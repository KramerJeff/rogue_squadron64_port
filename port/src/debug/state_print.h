#ifndef RS64_STATE_PRINT_H
#define RS64_STATE_PRINT_H

struct MeshInstance;

struct Rs64DebrisView {
    float frame[4][3];
    struct MeshInstance *mesh;
    unsigned char *item;
};

struct Rs64MissionState {
    unsigned button;
    int stick_x;
    int stick_y;
    unsigned seed;
    int objects;
    unsigned state;
    unsigned mesh;
    unsigned parts;
    unsigned mission;
    unsigned waiting;
};

struct Rs64MissionState rs64_mission_state_read(void);
void rs64_mission_state_install(void);

#endif
