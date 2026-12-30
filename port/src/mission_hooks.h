#ifndef RS64_MISSION_HOOKS_H
#define RS64_MISSION_HOOKS_H

#include "screen_boot.h"

int rs64_complete_mission_parse(const char *arg);
int rs64_complete_mission_due(int frame);
extern void (*rs64_mission_frame_hook)(int frame);
extern void (*rs64_mission_step_hook)(int frame);
extern void (*rs64_milestone_hook)(const char *name);
extern void (*rs64_scene_hook)(int stage);
void rs64_scene(int stage);
void rs64_hide(int what);
int rs64_hidden(int what);
void rs64_volumes(unsigned char *music, unsigned char *speech);
void rs64_fixed_step_set(int on);
int rs64_fixed_step(void);
int rs64_mission_parse(const char *arg);
int rs64_mission_level(void);
int rs64_craft_parse(const char *arg);
int rs64_mission_craft(int default_craft);
void rs64_cutscene_set(int on);
int rs64_cutscene(void);
int rs64_cheat_add(const char *code);
int rs64_cheat_count(void);
const char *rs64_cheat_code(int i);
int rs64_mission_craft_ready(int craft, unsigned int naboo_key);
int rs64_cheat_note(const char *code, int accepted);

#endif
