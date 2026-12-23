#ifndef RS64_FRAME_RATE_H
#define RS64_FRAME_RATE_H

int rs64_frame_rate_min_retraces(int game_value, int in_flight);
void rs64_frame_rate_set_in_flight(int on);
int rs64_frame_rate_in_flight(void);
float rs64_frame_rate_fixed_step(void);
int rs64_frame_rate_fixed_retraces(void);
void rs64_frame_rate_mission_start(void);
int rs64_frame_rate_mission_step(float dt, int *whole);

#endif
