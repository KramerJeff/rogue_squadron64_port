#ifndef RS64_FAR_PROPS_H
#define RS64_FAR_PROPS_H

void rs64_far_props(void *view, const float *eye);
void rs64_far_lights(void *draw, float dt);
void rs64_far_props_end(void);
int rs64_far_props_shown(void);
int rs64_far_props_place(const char *name, float place[4][3]);
void rs64_far_turn(void *mesh, void *part, const float *pivot, float pitch, float yaw, int yaw_at_pivot);
void rs64_far_pose(void *mesh, unsigned int slot);
void rs64_swap_far_turns(void);

#endif
