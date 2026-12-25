#ifndef RS64_PERF_SCENE_H
#define RS64_PERF_SCENE_H

enum Rs64Activity {
    RS64_ACTIVITY_OTHER,
    RS64_ACTIVITY_FLYING,
    RS64_ACTIVITY_PAUSED,
    RS64_ACTIVITY_CUTSCENE,
    RS64_ACTIVITY_MENU,
    RS64_ACTIVITIES
};

typedef struct {
    int level;
    int activity;
} Rs64PerfScene;

void rs64_perf_scene_read(Rs64PerfScene *out);

#endif
