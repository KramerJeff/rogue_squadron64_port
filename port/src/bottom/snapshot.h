#ifndef RS64_BOTTOM_SNAPSHOT_H
#define RS64_BOTTOM_SNAPSHOT_H

#include "PR/ultratypes.h"
#include "medal_state.h"

#define RS64_RGBA(r, g, b, a) ((u32)(u8)(r) | ((u32)(u8)(g) << 8) | ((u32)(u8)(b) << 16) | ((u32)(u8)(a) << 24))

enum { RS64_IMAGE_CRAFT, RS64_IMAGE_WEAPON, RS64_IMAGE_RING, RS64_IMAGE_DIGIT0, RS64_IMAGE_COUNT = RS64_IMAGE_DIGIT0 + 10 };

typedef struct {
    int in_mission, paused;
    int has_radar;
    u8 map[2048];
    u32 palette[16];
    float cone_dir_x, cone_dir_z, cone_alpha;
    int objective_count;
    struct { u8 text_id; u8 done; u8 hidden; } objectives[4];
    char objective_text[4][128];
    u32 shield_upper, shield_lower;
    int lives;
    int has_weapon, weapon_id, weapon_level, weapon_ammo;
    u32 weapon_ring;
    float heading_x, heading_z;
    float map_u, map_v;
    float hud_opacity;
    float exit_fade;
    float logo;
    int page;
    float page_dark;
    int page_drops;
    int can_turn, has_medals;
    Rs64Medals medals;
    u16 image_ids[RS64_IMAGE_COUNT];
    u32 art_version;
    u32 sequence;
    float mission_time;
    float pause_time;
    int cutscene;
    int hud_hidden;
} Rs64BottomState;

void rs64_bottom_tick(float seconds);
void rs64_bottom_capture(void *hud, void *radar);
void rs64_bottom_mission_ended(void);
int rs64_bottom_latest(Rs64BottomState *out);

void rs64_bottom_read_game(void *hud, void *radar, Rs64BottomState *out);

#endif
