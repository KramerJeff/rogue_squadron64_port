#ifndef RS64_DRAW_DISTANCE_H
#define RS64_DRAW_DISTANCE_H

#define RS64_GROUND_REACH_CELLS 62.0f

int rs64_mission_cells(int n64_cells);
float rs64_draw_ratio(float ground_reach);
int rs64_long_view(void);
float rs64_long_far(float n64_far);
float rs64_n64_far(float far_plane);
int rs64_shore_tile(int x, int z, int width, int height);

#endif
