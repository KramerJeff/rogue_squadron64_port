#ifndef RS64_WATER_H
#define RS64_WATER_H

#include <PR/ultratypes.h>

#include "settings.h"

#define RS64_WATER_MARK 0x00575403u
#define RS64_WATER_PICTURES 32

typedef struct {
    u16 number[RS64_WATER_PICTURES];
    u32 count;
    float at;
} Rs64WaterPictures;

typedef struct {
    int mode, shine;
    int marked;
    int level;
    float time;
    float origin_x, origin_z;
    float amplitude, phase_x, phase_z, base;
    s16 heights[4][25];
    const u8 *tiles;
    const u8 *shore;
    u32 *shore_waves;
    u32 shore_count, shore_cap;
    Rs64WaterPictures pictures[16];
} Rs64WaterView;

void rs64_water_set(int mode, int shine);
void rs64_water_mark_always(int on);
void rs64_water_reset(void);
int rs64_water_waves(int slot, const u8 *heights, s32 level, float amplitude, float phase_x, float phase_z, float dt);
void rs64_water_normals(int tile, const u16 *blocks, float (*normals)[3], float height_scale);
void rs64_water_shore(u32 index, const u8 *blend, const s8 *land, int tile);
void rs64_water_origin(float x, float z);
void rs64_water_picture_list(u32 list, const u16 *map, u32 count, float at);
u32 rs64_water_mark(int level);
s32 rs64_water_height(const s8 *heights, u32 point);
int rs64_water_tile_heights(const s8 *heights, s16 out[25]);
const Rs64WaterView *rs64_water_view(u32 mark);
int rs64_water_fade(const Rs64WaterView *v, int number, int *from, int *to, float *mix);

#endif
