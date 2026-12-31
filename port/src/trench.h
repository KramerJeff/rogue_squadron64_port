#ifndef RS64_TRENCH_H
#define RS64_TRENCH_H

#include <PR/ultratypes.h>

#define RS64_TRENCH_PICTURE 1024
#define RS64_TRENCH_PICTURE_SPAN 4.0f
#define RS64_TRENCH_LIT_SCALE 1.6f
#define RS64_TRENCH_SINK 0.005f

typedef struct {
    float place[3];
    s8 normal[3];
    s8 shift;
    u8 tone[3];
    u8 open;
    s8 sink[4];
} Rs64TrenchCorner;

typedef struct {
    u32 first_index, index_count, large_count;
    float low[3], high[3];
} Rs64TrenchPart;

typedef struct {
    Rs64TrenchCorner *corners;
    u32 corner_count;
    u32 *indices;
    u32 index_count;
    Rs64TrenchPart *parts;
    u32 part_count;
    u32 generation;
} Rs64TrenchShell;

void rs64_trench_set(int on);
int rs64_trench_here(void);
int rs64_trench_sun(float out[3]);
int rs64_trench_shell(Rs64TrenchShell *out);
void rs64_trench_free(Rs64TrenchShell *shell);
u32 rs64_trench_block(const char *name);
int rs64_trench_picture(u8 *rgba, u8 *lamps);

#endif
