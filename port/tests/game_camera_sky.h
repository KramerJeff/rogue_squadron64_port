#ifndef RS64_GAME_CAMERA_SKY_H
#define RS64_GAME_CAMERA_SKY_H

struct SkyMisses {
    int views;
    int fill;
    int sector;
    int over_room;
};

struct SkyMisses rs64t_sky_misses(float view_aspect, float wide_scale);
int rs64t_sky_fill_leaves_the_n64_edge(void);

#endif
